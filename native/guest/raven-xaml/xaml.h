/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The parts of the Raven XAML component that its files share. Its objects are built as raven-twinapi builds its own (object.h, whose
 * object.c this component is compiled with), and it reaches the app model of raven-twinapi only through the classes that component
 * serves, as Windows.UI.Xaml.dll reaches Windows' own. */
#ifndef RAVEN_XAML_H
#define RAVEN_XAML_H

#include "../raven-twinapi/object.h"

/* Ordinal comparisons of text in the guest: the string functions of the system are served by the runtime, which is far too slow for
 * markup's many lookups. A length of -1 is the text's own, to its terminating null; nocase folds ASCII letters only. */
static inline BOOL same_text(const WCHAR *left, int left_length, const WCHAR *right, int right_length, BOOL nocase)
{
	if (left_length < 0)
		for (left_length = 0; left[left_length]; ++left_length)
			;
	if (right_length < 0)
		for (right_length = 0; right[right_length]; ++right_length)
			;
	if (left_length != right_length)
		return FALSE;
	for (int at = 0; at < left_length; ++at) {
		WCHAR a = left[at], b = right[at];
		if (nocase) {
			a = a >= L'A' && a <= L'Z' ? a + 32 : a;
			b = b >= L'A' && b <= L'Z' ? b + 32 : b;
		}
		if (a != b)
			return FALSE;
	}
	return TRUE;
}

/* The values of the Windows Runtime enumerations this component reads or answers. */
#define ACTIVATION_LAUNCH 0
#define THEME_DARK 1
#define PROCESS_ONE_AND_ALL_PENDING 0
#define PROCESS_UNTIL_QUIT 2
#define PROCESS_ALL_IF_PRESENT 3

/* The interfaces of raven-twinapi's classes that this component calls, with the identifiers the Windows metadata gives them. */
extern const IID iid_core_application, iid_core_application_exit, iid_core_window, iid_activated_arguments, iid_launch_arguments;

/* The activation factory of a class this library serves, which lives as long as the library, or CLASS_E_CLASSNOTAVAILABLE (xaml.c). */
HRESULT own_factory(HSTRING name, IActivationFactory **out);

/* A class of raven-twinapi by name, through the interface asked for, with a reference. */
HRESULT system_class(const WCHAR *name, REFIID iid, void **out);

/* window.c: Windows.UI.Xaml.Window. window_open makes the window of the view's core window, which becomes the current one of the
 * thread that runs the app; window_close lets it go when the view ends. window_dispatcher gives the core dispatcher of the calling
 * thread's window, with a reference, or fails with RPC_E_WRONG_THREAD on a thread without one. */
extern struct object window_class;
HRESULT window_open(IUnknown *core_window);
void window_close(void);
HRESULT window_dispatcher(IUnknown **out);
/* The desktop window behind the calling thread's core window, or NULL. */
HWND window_handle(void);
/* CompositionTarget: whether Rendering has handlers, and a frame that raises it, at a time in 100 ns since the frames began. */
extern struct object composition_target_class;
BOOL frame_wanted(void);
void frame_render(INT64 time);

/* composable.c: objects an app's class may derive from. The struct starts each such object, and its face 0 is the inner object. */
struct composable {
	struct object base;
	/* The app's object when the object is composed, which is not held: it holds this one. */
	IUnknown *outer;
};

IUnknown *composable_whole(struct composable *self);
HRESULT WINAPI composable_query(void *iface, REFIID iid, void **out);
ULONG WINAPI composable_reference(void *iface);
ULONG WINAPI composable_release(void *iface);
HRESULT WINAPI composable_iids(void *iface, ULONG *count, IID **iids);
HRESULT WINAPI composable_name(void *iface, HSTRING *name);
HRESULT WINAPI composable_trust(void *iface, TrustLevel *level);
HRESULT WINAPI composable_inner_query(void *iface, REFIID iid, void **out);
/* Completes a factory's CreateInstance for an object make has just made: the inner object goes to the app, which holds it, and the
 * instance is the face asked for, counted on the outer object; alone, the instance holds the object. */
HRESULT composable_hand_out(struct composable *self, IInspectable *outer, IInspectable **inner, void **instance, size_t face);

/* The IInspectable part of the tables of a composable object: COMPOSED for its interfaces, COMPOSED_INNER for its face 0. */
#define COMPOSED (const void *)composable_query, (const void *)composable_reference, (const void *)composable_release, \
	(const void *)composable_iids, (const void *)composable_name, (const void *)composable_trust
#define COMPOSED_INNER (const void *)composable_inner_query, (const void *)object_reference, (const void *)object_release, \
	(const void *)object_iids, (const void *)object_name, (const void *)object_trust

/* dependency.c: the dependency property system, which every XAML object derives from.
 *
 * A struct dependency_object starts every DependencyObject; the IDependencyObject face of any of them is DEPENDENCY_OBJECT's methods.
 * dependency_open must succeed on a new one before it is handed out, and dependency_close goes in its kind's destroy. */
struct property;
struct slot;

struct dependency_object {
	struct composable base;
	DWORD thread;
	IUnknown *dispatcher;
	struct slot *slots;
	UINT32 count, capacity;
	/* The object an inherited value comes from: an element's parent, or NULL for an object that inherits nothing. */
	struct dependency_object *(*up)(struct dependency_object *self);
};

/* The inherited properties, in groups: an object with no value of its own of a property of a group takes the value an ancestor of it gives
 * any property of that group, as Control.FontSize and TextBlock.FontSize share theirs in WinUI's metadata. */
enum inherited {
	INHERIT_NONE,
	INHERIT_FONT_SIZE,
	INHERIT_FONT_FAMILY,
	INHERIT_FONT_WEIGHT,
	INHERIT_FONT_STYLE,
	INHERIT_FONT_STRETCH,
	INHERIT_CHARACTER_SPACING,
	INHERIT_FOREGROUND,
	INHERIT_DATA_CONTEXT,
	INHERIT_FLOW_DIRECTION,
	INHERIT_LANGUAGE,
};

void property_inherit(IUnknown *property, enum inherited group);

HRESULT dependency_open(struct dependency_object *self);
/* The local value in the object's slot of that index, or NULL when the slot holds none: what an object holds, for its class to let go. */
IInspectable *dependency_local(struct dependency_object *self, UINT32 index);
void dependency_close(struct dependency_object *self);
HRESULT WINAPI dependency_get(void *iface, IUnknown *property, IInspectable **out);
HRESULT WINAPI dependency_set(void *iface, IUnknown *property, IInspectable *value);
HRESULT WINAPI dependency_clear(void *iface, IUnknown *property);
HRESULT WINAPI dependency_read_local(void *iface, IUnknown *property, IInspectable **out);
HRESULT WINAPI dependency_animation_base(void *iface, IUnknown *property, IInspectable **out);
HRESULT WINAPI dependency_get_dispatcher(void *iface, IUnknown **out);

#define DEPENDENCY_OBJECT COMPOSED, (const void *)dependency_get, (const void *)dependency_set, (const void *)dependency_clear, \
	(const void *)dependency_read_local, (const void *)dependency_animation_base, (const void *)dependency_get_dispatcher

extern const IID iid_dependency_object;
extern struct object dependency_object_class, dependency_property_class, property_metadata_class;

/* What one of XAML's own classes does with the values of a property of its own: accept may refuse a value before it is set, and changed
 * hears of every change of the effective value, before the property's changed callback. */
struct property_hooks {
	HRESULT (*accept)(struct dependency_object *self, IInspectable *value);
	void (*changed)(struct dependency_object *self, IUnknown *property, IInspectable *old_value, IInspectable *new_value);
};

void property_hook(IUnknown *property, const struct property_hooks *hooks);
/* The name of the type a property holds, as its TypeName gives it, or NULL for what is not a property of this component. */
const WCHAR *property_type_name(IUnknown *property);
/* The arguments of a property's change, as a DependencyPropertyChangedEventArgs, with a reference. */
HRESULT changed_arguments_make(IUnknown *property, IInspectable *old_value, IInspectable *new_value, IInspectable **out);
/* A property of XAML's own classes, registered once and held for the life of the library: its IDependencyProperty, or NULL when it could
 * not be made. type_kind is that of its TypeName (0 a primitive, 1 a type of the metadata); the default, which may be NULL, is taken. */
IUnknown *property_builtin(const WCHAR *name, const WCHAR *type, INT32 type_kind, const WCHAR *owner, IInspectable *default_value,
	BOOL attached);

/* values.c: the tables made from xaml_tables.h, and boxed values. */
const void **table_make(size_t face, const void *const *stubs, size_t count, const void *const *inspectable);
/* The largest structure a box holds: Matrix, of six doubles. */
#define BOX_LIMIT 48
HRESULT box_double(DOUBLE value, IInspectable **out);
HRESULT box_int32(INT32 value, IInspectable **out);
HRESULT box_uint32(UINT32 value, IInspectable **out);
HRESULT box_boolean(boolean value, IInspectable **out);
HRESULT box_char16(WCHAR value, IInspectable **out);
HRESULT unbox_char16(IInspectable *value, WCHAR *out);
HRESULT box_string(HSTRING value, IInspectable **out);
HRESULT box_struct(const IID *reference, const void *value, size_t size, IInspectable **out);
/* A Windows.UI.Xaml.Interop.TypeName in its IReference<TypeName> (reference), which holds a copy of the name. */
HRESULT box_type_name(HSTRING name, INT32 kind, const IID *reference, IInspectable **out);
HRESULT unbox_double(IInspectable *value, DOUBLE *out);
HRESULT unbox_boolean(IInspectable *value, boolean *out);
HRESULT unbox_string(IInspectable *value, HSTRING *out);
HRESULT unbox_enum(IInspectable *value, INT32 *out);
HRESULT unbox_struct(IInspectable *value, const IID *reference, void *out);

/* Typed access to the properties of a dependency object, through any of its faces. */
HRESULT value_get_double(void *iface, IUnknown *property, DOUBLE *out);
HRESULT value_set_double(void *iface, IUnknown *property, DOUBLE number);
HRESULT value_get_enum(void *iface, IUnknown *property, INT32 *out);
HRESULT value_set_enum(void *iface, IUnknown *property, INT32 number);
HRESULT value_get_flag(void *iface, IUnknown *property, boolean *out);
HRESULT value_set_flag(void *iface, IUnknown *property, boolean flag);
HRESULT value_get_text(void *iface, IUnknown *property, HSTRING *out);
HRESULT value_set_text(void *iface, IUnknown *property, HSTRING text);
HRESULT value_get_object(void *iface, IUnknown *property, IInspectable **out);
HRESULT value_set_object(void *iface, IUnknown *property, IInspectable *value);
HRESULT value_get_char(void *iface, IUnknown *property, WCHAR *out);
HRESULT value_set_char(void *iface, IUnknown *property, WCHAR character);
/* A structure, in the IReference<T> reference boxes it as, of the size given. */
HRESULT value_get_struct(void *iface, IUnknown *property, const IID *reference, void *out);
HRESULT value_set_struct(void *iface, IUnknown *property, const IID *reference, const void *structure, size_t size);

/* Methods of a class's interface that get and set one of its properties, and that give a property's identifier. */
#define DOUBLE_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, DOUBLE *out) { return value_get_double(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, DOUBLE value) { return value_set_double(iface, property, value); }
#define ENUM_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, INT32 *out) { return value_get_enum(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, INT32 value) { return value_set_enum(iface, property, value); }
#define FLAG_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, boolean *out) { return value_get_flag(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, boolean value) { return value_set_flag(iface, property, value); }
#define TEXT_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, HSTRING *out) { return value_get_text(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, HSTRING value) { return value_set_text(iface, property, value); }
#define OBJECT_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, IInspectable **out) { return value_get_object(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, IInspectable *value) { return value_set_object(iface, property, value); }
#define IDENTIFIER(name, property) \
	static HRESULT WINAPI name(void *iface, IUnknown **out) \
	{ \
		if (!out) \
			return E_POINTER; \
		reference(*out = property); \
		return S_OK; \
	}

/* The IInspectable methods of composable objects, as the six first entries table_make takes. */
extern const void *const composed_inspectable[6];

/* element.c: UIElement and FrameworkElement, which every element derives from, and their places in each element's faces. An element
 * starts with struct element; a panel's children are its children collection. */
enum { FACE_DEPENDENCY = 1, FACE_UI, FACE_UI_OVERRIDES, FACE_FRAMEWORK, FACE_FRAMEWORK_OVERRIDES, FACE_ELEMENT_FIRST_OWN };

struct element {
	struct dependency_object base;
	/* The element whose child this one is, which is not held: a parent lets its children go before it goes. */
	struct element *parent, *first_child, *next_sibling;
	/* Name used for scope lookups, kept in step with NameProperty. A LoadComponent root bounds a document scope. */
	HSTRING scope_name;
	const WCHAR *scope_raw;
	UINT32 scope_length;
	BOOL document_root;
	IUnknown *children;
	/* The handlers of FrameworkElement's events, made when the first is added. */
	struct element_events *events;
	/* Its Resources, made when first asked for. */
	IUnknown *resources;
	/* In the live tree (tree.c); waiting for its Loaded event; and loaded, so that leaving the tree raises Unloaded. */
	BOOL live, loading, loaded;
};

/* FrameworkElement's events, then UIElement's routed events in the order of their places in IUIElement. */
enum {
	ELEMENT_LOADED,
	ELEMENT_UNLOADED,
	ELEMENT_SIZE_CHANGED,
	ELEMENT_LAYOUT_UPDATED,
	ELEMENT_KEY_UP,
	ELEMENT_KEY_DOWN,
	ELEMENT_GOT_FOCUS,
	ELEMENT_LOST_FOCUS,
	ELEMENT_DRAG_ENTER,
	ELEMENT_DRAG_LEAVE,
	ELEMENT_DRAG_OVER,
	ELEMENT_DROP,
	ELEMENT_POINTER_PRESSED,
	ELEMENT_POINTER_MOVED,
	ELEMENT_POINTER_RELEASED,
	ELEMENT_POINTER_ENTERED,
	ELEMENT_POINTER_EXITED,
	ELEMENT_POINTER_CAPTURE_LOST,
	ELEMENT_POINTER_CANCELED,
	ELEMENT_POINTER_WHEEL_CHANGED,
	ELEMENT_TAPPED,
	ELEMENT_DOUBLE_TAPPED,
	ELEMENT_HOLDING,
	ELEMENT_RIGHT_TAPPED,
	ELEMENT_MANIPULATION_STARTING,
	ELEMENT_MANIPULATION_INERTIA_STARTING,
	ELEMENT_MANIPULATION_STARTED,
	ELEMENT_MANIPULATION_DELTA,
	ELEMENT_MANIPULATION_COMPLETED,
	ELEMENT_EVENTS
};
/* Calls the element's handlers of one of its events, with the whole as sender. */
void element_raise(struct element *self, size_t event, IInspectable *arguments);

/* tree.c: the live tree. An element becomes a parent's child, or stops being one, only through these, which raise Loaded and Unloaded
 * when the child enters or leaves the live tree; element_root changes the window's content. */
HRESULT names_can_attach(struct element *parent, struct element *child, struct element *replaced);
HRESULT names_can_rename(struct element *self, HSTRING name);
HRESULT WINAPI element_find_name(void *iface, HSTRING name, IInspectable **out);
void element_adopt(struct element *parent, struct element *child);
void element_orphan(struct element *parent, struct element *child);
void element_root(struct element *old_root, struct element *new_root);

/* Makes the tables and properties of the element classes; FALSE when they could not be made. */
BOOL elements_start(void);
/* The tables of every element's faces from FACE_DEPENDENCY to FACE_FRAMEWORK_OVERRIDES, in place order. */
extern const void *const *element_tables[FACE_ELEMENT_FIRST_OWN];
/* Completes a new element of a kind make made with the element tables first: its dependency object, then CreateInstance's hand-out. */
HRESULT element_open(struct element *self, IInspectable *outer, IInspectable **inner, void **instance, size_t face);
void element_close(struct element *self);
/* The element behind any of its interfaces, through IUIElement: NULL for anything that is not an element of this component. */
struct element *element_from(IUnknown *any);
/* The element's IUIElement, through the whole, with a reference. */
IUnknown *element_face(struct element *self, REFIID iid);
extern struct object ui_element_class, framework_element_class;

/* controls.c: Control, ContentControl, UserControl and Page. A control has the element faces, Control's after them, then those of its
 * classes at fixed places; classes that do not derive from one another share places (text.c, buttons.c). control_make makes one of a
 * kind with those faces, its own tables (by place, NULL for Control's) and a structure of the size given, which starts with struct
 * control; destroy_control goes in its kind's destroy. */
enum {
	FACE_CONTROL = FACE_ELEMENT_FIRST_OWN,
	FACE_CONTROL_OVERRIDES,
	FACE_CONTROL_PROTECTED,
	FACE_CONTENT,
	FACE_CONTENT_OVERRIDES,
	FACE_USER,
	FACE_PAGE,
	FACE_PAGE_OVERRIDES,
	CONTROL_FACES
};
/* The places of the controls that derive from Control alone (TextBox, PasswordBox), and of ButtonBase and Button after ContentControl's. */
#define FACE_TEXT FACE_CONTENT
#define FACE_BUTTON_BASE FACE_USER
#define FACE_BUTTON FACE_PAGE
struct control {
	struct element base;
	struct handlers enabled_changed;
};
/* text.c: TextBox and PasswordBox; buttons.c: ButtonBase and Button. */
BOOL text_start(void);
BOOL buttons_start(void);
extern struct object text_box_class, password_box_class, button_base_class, button_class;
HRESULT control_make(const struct kind *kind, size_t size, size_t faces, size_t face, const void *const *const *own, IInspectable *outer,
	IInspectable **inner, void **out);
void destroy_control(struct object *base);
BOOL controls_start(void);
extern struct object control_class, content_control_class, user_control_class, page_class;

/* collection.c: IVector<T> with IIterable<T> of an interface type T, whose owner may refuse an item and hears of each item that comes
 * and goes. The kind's iids put IVector<T> at place 0 and IIterable<T> at place 1, and its destroy is collection_destroy. */
struct winrt_items_kind;
struct collection_kind {
	struct kind kind;
	const struct winrt_items_kind *items;
	HRESULT (*accept)(void *owner, IUnknown *item, IUnknown *replaced);
	void (*added)(void *owner, IUnknown *item);
	void (*removed)(void *owner, IUnknown *item);
	/* The table of a third interface the collection has, at place 2 of its iids, or NULL; its methods find the owner with collection_owner. */
	const void *const *extra;
};
void *collection_owner(void *iface);
BOOL collections_start(void);
HRESULT collection_make(const struct collection_kind *type, void *owner, DWORD thread, IUnknown **out);
void collection_destroy(struct object *base);
/* The owner goes: it hears of every item as taken out, and the collection serves no one from then on. */
void collection_detach(IUnknown *collection);
void collection_each(IUnknown *collection, void (*visit)(IUnknown *item, void *context), void *context);

/* resources.c: ResourceDictionary. dictionary_make makes an empty one, dictionary_from finds ours behind any of its interfaces, and
 * dictionary_find looks a key up as Lookup does, with a reference. */
struct dictionary;
BOOL resources_start(void);
HRESULT dictionary_make(IUnknown **out);
struct dictionary *dictionary_from(IUnknown *any);
HRESULT dictionary_find(struct dictionary *self, IInspectable *key, IInspectable **out);
extern struct object resource_dictionary_class;
/* The Resources an element or the application holds: made when first asked for, and set only to one of our resource dictionaries, or
 * to null, when it is made again on the next read. */
HRESULT resources_get(IUnknown **held, IUnknown **out);
HRESULT resources_put(IUnknown **held, IUnknown *value);

/* panel.c: Panel, its children, and Grid. */
void panel_each_child(IUnknown *children, void (*visit)(struct element *child, void *context), void *context);
BOOL panels_start(void);
extern struct object panel_class, grid_class, swap_chain_panel_class;

/* types.c: the types markup knows, from the metadata scripts/generate-xaml-types.py writes into xaml_types.h.
 *
 * A member is a dependency property, reached through the XxxProperty getter at place identifier of its class's statics interface statics
 * (attached when the statics also set it on other objects), or else a property of one of the class's own interfaces, face, with the
 * places of its getter and setter (0 for none). type is the type of its value as the metadata names it (see the script). A class that is a
 * collection, like a member whose value is one, has the interface it holds its items through. */
struct xaml_member {
	const WCHAR *name, *type;
	const IID *statics;
	UINT16 identifier;
	UINT8 attached;
	const IID *face;
	UINT16 getter, setter;
	/* For a value that is a collection: the IVector<T> or IMap<K, V> it holds its items through, whether it is a map, and the type of its
	 * items (NULL for objects of any type). */
	const IID *items;
	UINT8 map;
	const WCHAR *item_type;
};
struct xaml_class {
	const WCHAR *name;
	INT16 base;
	const WCHAR *content;
	UINT8 creatable;
	UINT16 first, count;
	const IID *items;
	UINT8 map;
	const WCHAR *item_type;
	/* Its default interface. */
	const IID *face;
};
struct xaml_enum_value {
	const WCHAR *name;
	INT32 value;
};
struct xaml_enum {
	const WCHAR *name;
	UINT8 flags;
	UINT16 first, count;
};
/* A class by its full name, or by the name markup gives it in the XAML presentation namespace. */
const struct xaml_class *type_named(const WCHAR *full_name, UINT32 length);
const struct xaml_class *type_of_markup(const WCHAR *local_name);
const struct xaml_class *type_base(const struct xaml_class *type);
/* Whether type is the class named or derives from it. */
BOOL type_is(const struct xaml_class *type, const WCHAR *full_name);
/* The member of that name of the type or of a class it derives from, and the class that declares it. */
const struct xaml_member *type_member(const struct xaml_class *type, const WCHAR *name, const struct xaml_class **owner);
/* The content property of the type or of the nearest class it derives from that has one, or NULL. */
const WCHAR *type_content(const struct xaml_class *type);
/* The DependencyProperty of a member that has one, from the statics of the class that declares it, held for the life of the library. */
HRESULT member_property(const struct xaml_class *owner, const struct xaml_member *member, IUnknown **out);
const struct xaml_enum *enum_named(const WCHAR *full_name);
const struct xaml_enum_value *enum_values(const struct xaml_enum *type);

/* convert.c: a member's value of the type given (see types.c) from the text of a XAML attribute. */
HRESULT convert_text(const WCHAR *type, const WCHAR *text, IInspectable **out);

/* style.c: Style, Setter and SetterBaseCollection. */
BOOL styles_start(void);
extern struct object style_class, setter_class;

/* media.c: Brush, SolidColorBrush and FontFamily. brush_of_color makes a SolidColorBrush of a color given as 0xAARRGGBB, as its IBrush;
 * font_family_named a FontFamily. */
BOOL media_start(void);
HRESULT brush_of_color(UINT32 argb, IInspectable **out);
HRESULT font_family_named(const WCHAR *name, IInspectable **out);
extern struct object brush_class, solid_color_brush_class, font_family_class;

/* served.c: the dependency properties of the classes served.txt lists, which xaml_served.h declares: registered with their types and the
 * defaults their documentation states, as their accessors find them. */
struct served_property {
	const WCHAR *name, *type;
	INT32 kind;
	const WCHAR *value;
	BOOL attached;
};
BOOL served_register(const WCHAR *owner, const struct served_property *info, size_t count, IUnknown **out);
HRESULT served_identifier(IUnknown *property, IUnknown **out);
void *served_target(IUnknown *target);

/* markup.c: markup_load fills the given component from loose packaged markup; markup_read_text makes the objects of markup held as text,
 * with the address of the document it came from, and gives its root. */
HRESULT markup_load(IInspectable *component, IInspectable *locator);
HRESULT markup_read_text(const WCHAR *content, HSTRING document, IInspectable **out);
/* Fills root from markup held as UTF-8 or UTF-16 bytes, with the address of the document it stands for. */
HRESULT markup_read_bytes(const BYTE *bytes, UINT32 size, const WCHAR *document, IUnknown *root);

/* theme.c: the system's theme resources, a ResourceDictionary made when first asked for, without a reference; NULL if it could not be. */
IUnknown *system_theme(void);

/* template.c: FrameworkTemplate, ControlTemplate and DataTemplate. template_keep gives a template the markup of its content, which
 * template_load makes a new tree of, giving its root (null for a template with no content). */
BOOL templates_start(void);
struct template;
struct template *template_from(IUnknown *any);
HRESULT template_keep(IUnknown *any, const WCHAR *content, HSTRING document);
HRESULT template_load(IUnknown *any, IInspectable **out);
extern struct object control_template_class, data_template_class;

/* application.c: Windows.UI.Xaml.Application. application_requested_theme is the app's ApplicationTheme, Dark before it has an
 * application. */
extern struct object application_class;
INT32 application_requested_theme(void);
/* The Resources of the app's application, without a reference, or NULL when it has none yet. */
IUnknown *application_held_resources(void);

#endif
