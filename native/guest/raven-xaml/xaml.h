/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The parts of the Raven XAML component that its files share. Its objects are built as raven-twinapi builds its own (object.h, whose
 * object.c this component is compiled with), and it reaches the app model of raven-twinapi only through the classes that component
 * serves, as Windows.UI.Xaml.dll reaches Windows' own. */
#ifndef RAVEN_XAML_H
#define RAVEN_XAML_H

#include "../raven-twinapi/object.h"

/* The values of the Windows Runtime enumerations this component reads or answers. */
#define ACTIVATION_LAUNCH 0
#define THEME_DARK 1
#define PROCESS_UNTIL_QUIT 2

/* The interfaces of raven-twinapi's classes that this component calls, with the identifiers the Windows metadata gives them. */
extern const IID iid_core_application, iid_core_application_exit, iid_core_window, iid_activated_arguments, iid_launch_arguments;

/* A class of raven-twinapi by name, through the interface asked for, with a reference. */
HRESULT system_class(const WCHAR *name, REFIID iid, void **out);

/* window.c: Windows.UI.Xaml.Window. window_open makes the window of the view's core window, which becomes the current one of the
 * thread that runs the app; window_close lets it go when the view ends. window_dispatcher gives the core dispatcher of the calling
 * thread's window, with a reference, or fails with RPC_E_WRONG_THREAD on a thread without one. */
extern struct object window_class;
HRESULT window_open(IUnknown *core_window);
void window_close(void);
HRESULT window_dispatcher(IUnknown **out);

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
};

HRESULT dependency_open(struct dependency_object *self);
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
HRESULT box_string(HSTRING value, IInspectable **out);
HRESULT box_struct(const IID *reference, const void *value, size_t size, IInspectable **out);
HRESULT unbox_double(IInspectable *value, DOUBLE *out);
HRESULT unbox_boolean(IInspectable *value, boolean *out);
HRESULT unbox_string(IInspectable *value, HSTRING *out);
HRESULT unbox_enum(IInspectable *value, INT32 *out);
HRESULT unbox_struct(IInspectable *value, const IID *reference, void *out);

/* The IInspectable methods of composable objects, as the six first entries table_make takes. */
extern const void *const composed_inspectable[6];

/* element.c: UIElement and FrameworkElement, which every element derives from, and their places in each element's faces. An element
 * starts with struct element; a panel's children are its children collection. */
enum { FACE_DEPENDENCY = 1, FACE_UI, FACE_UI_OVERRIDES, FACE_FRAMEWORK, FACE_FRAMEWORK_OVERRIDES, FACE_ELEMENT_FIRST_OWN };

struct element {
	struct dependency_object base;
	/* The element whose child this one is, which is not held: a parent lets its children go before it goes. */
	struct element *parent;
	IUnknown *children;
	/* The handlers of FrameworkElement's events, made when the first is added. */
	struct element_events *events;
};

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

/* panel.c: Panel, its children, and Grid. */
BOOL panels_start(void);
extern struct object panel_class, grid_class;

/* application.c: Windows.UI.Xaml.Application. */
extern struct object application_class;

#endif
