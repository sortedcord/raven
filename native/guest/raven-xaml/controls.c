/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Controls.Control, ContentControl, UserControl and Page, as their documentation describes them.
 *
 * - Control's properties are dependency properties with the documented defaults: FontSize 11, FontWeight Normal, FontStyle Normal,
 *   FontStretch Normal, CharacterSpacing 0, IsTabStop and IsEnabled true, TabIndex the largest Int32, TabNavigation Local, the content
 *   alignments Center, Padding and BorderThickness 0, and no font family, brushes, template or default style key, which themes and styles
 *   give controls on Windows. The font properties and Foreground are inherited from the control's ancestors, as WinUI's metadata marks
 *   them. IsEnabledChanged is raised when IsEnabled changes, with the arguments of the change. FocusState is
 *   Unfocused.
 * - There are no templates yet: ApplyTemplate builds no tree and answers false, and GetTemplateChild finds nothing. Focus refuses
 *   Unfocused and answers false for a control that is not a tab stop, as documented; moving the focus itself comes with input.
 * - ContentControl.Content and UserControl.Content (a page's content) make an element they are given the control's child, as Parent is
 *   the inverse of a Content property, and refuse an element that is another element's child. A ContentControl tells OnContentChanged of
 *   each change, through the whole, so a class of the app that overrides it hears of it.
 * - Page's Frame is null until navigation exists; its NavigationCacheMode is Disabled and its app bars are unset.
 * - The overrides of these classes, which the app's classes reach when they do not replace one, do nothing.
 *
 * Every control has the element faces, then Control's at the places after them; ContentControl, UserControl and Page add theirs at
 * fixed places, leaving the places of a class they do not derive from empty. */
#include "xaml.h"
#include "xaml_tables.h"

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

/* Windows.UI.Text.FontStyle, FontStretch; Windows.UI.Xaml.Input.KeyboardNavigationMode; HorizontalAlignment and VerticalAlignment;
 * FocusState; Windows.UI.Xaml.Navigation.NavigationCacheMode. */
#define FONT_STYLE_NORMAL 0
#define FONT_STRETCH_NORMAL 5
#define NAVIGATION_LOCAL 0
#define ALIGNMENT_CENTER 1
#define FOCUS_UNFOCUSED 0
#define CACHE_DISABLED 0
#define FONT_WEIGHT_NORMAL 400

struct thickness {
	DOUBLE left, top, right, bottom;
};

struct font_weight {
	UINT16 weight;
};

static IUnknown *font_size_property, *font_family_property, *font_weight_property, *font_style_property, *font_stretch_property;
static IUnknown *character_spacing_property, *foreground_property, *tab_stop_property, *enabled_property, *tab_index_property;
static IUnknown *tab_navigation_property, *template_property, *padding_property, *horizontal_content_property;
static IUnknown *vertical_content_property, *background_property, *border_thickness_property, *border_brush_property;
static IUnknown *default_style_key_property, *focus_state_property;
static IUnknown *content_property, *content_template_property, *content_template_selector_property, *content_transitions_property;
static IUnknown *user_content_property, *frame_property, *cache_mode_property, *top_app_bar_property, *bottom_app_bar_property;

struct control {
	struct element base;
	struct handlers enabled_changed;
};

static struct control *control_of(void *iface) { return (struct control *)owner(iface); }

/* Control */
DOUBLE_PROPERTY(font_size, font_size_property)
OBJECT_PROPERTY(font_family, font_family_property)
ENUM_PROPERTY(font_style, font_style_property)
ENUM_PROPERTY(font_stretch, font_stretch_property)
ENUM_PROPERTY(character_spacing, character_spacing_property)
OBJECT_PROPERTY(foreground, foreground_property)
FLAG_PROPERTY(tab_stop, tab_stop_property)
FLAG_PROPERTY(enabled, enabled_property)
ENUM_PROPERTY(tab_index, tab_index_property)
ENUM_PROPERTY(tab_navigation, tab_navigation_property)
OBJECT_PROPERTY(template, template_property)
ENUM_PROPERTY(horizontal_content, horizontal_content_property)
ENUM_PROPERTY(vertical_content, vertical_content_property)
OBJECT_PROPERTY(background, background_property)
OBJECT_PROPERTY(border_brush, border_brush_property)
OBJECT_PROPERTY(default_style_key, default_style_key_property)
OBJECT_PROPERTY(content_template, content_template_property)
OBJECT_PROPERTY(content_template_selector, content_template_selector_property)
OBJECT_PROPERTY(content_transitions, content_transitions_property)
OBJECT_PROPERTY(top_app_bar, top_app_bar_property)
OBJECT_PROPERTY(bottom_app_bar, bottom_app_bar_property)
ENUM_PROPERTY(cache_mode, cache_mode_property)

static HRESULT get_thickness(void *iface, IUnknown *property, struct thickness *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_struct(value, &iid_IReference_Thickness, out);
	release(value);
	return result;
}

static HRESULT set_thickness(void *iface, IUnknown *property, struct thickness thickness)
{
	IInspectable *value = NULL;
	HRESULT result = box_struct(&iid_IReference_Thickness, &thickness, sizeof thickness, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

static HRESULT WINAPI get_padding(void *iface, struct thickness *out) { return get_thickness(iface, padding_property, out); }
static HRESULT WINAPI put_padding(void *iface, struct thickness value) { return set_thickness(iface, padding_property, value); }
static HRESULT WINAPI get_border_thickness(void *iface, struct thickness *out) { return get_thickness(iface, border_thickness_property, out); }
static HRESULT WINAPI put_border_thickness(void *iface, struct thickness value) { return set_thickness(iface, border_thickness_property, value); }

static HRESULT WINAPI get_font_weight(void *iface, struct font_weight *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, font_weight_property, &value);
	if (SUCCEEDED(result))
		result = unbox_struct(value, &iid_IReference_FontWeight, out);
	release(value);
	return result;
}

static HRESULT WINAPI put_font_weight(void *iface, struct font_weight weight)
{
	IInspectable *value = NULL;
	HRESULT result = box_struct(&iid_IReference_FontWeight, &weight, sizeof weight, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, font_weight_property, value);
	release(value);
	return result;
}

static HRESULT WINAPI get_focus_state(void *iface, INT32 *out) { return value_get_enum(iface, focus_state_property, out); }

static HRESULT WINAPI add_enabled_changed(void *iface, void *handler, INT64 *token)
{
	struct control *self = control_of(iface);
	if (GetCurrentThreadId() != self->base.base.thread)
		return RPC_E_WRONG_THREAD;
	return handlers_add(&self->enabled_changed, handler, token);
}

static HRESULT WINAPI remove_enabled_changed(void *iface, INT64 token)
{
	struct control *self = control_of(iface);
	if (GetCurrentThreadId() != self->base.base.thread)
		return RPC_E_WRONG_THREAD;
	return handlers_remove(&self->enabled_changed, token);
}

/* No template is applied yet: the visual tree is not rebuilt. */
static HRESULT WINAPI apply_template(void *iface, boolean *out) { return answer_flag(out, FALSE); }

static HRESULT WINAPI control_focus(void *iface, INT32 state, boolean *out)
{
	boolean tab_stop = FALSE;
	if (!out)
		return E_POINTER;
	*out = FALSE;
	if (state == FOCUS_UNFOCUSED)
		return E_INVALIDARG;
	HRESULT result = value_get_flag(iface, tab_stop_property, &tab_stop);
	if (FAILED(result) || !tab_stop)
		return result;
	return missing("Control.Focus");
}

/* ControlOverrides: OnPointerEntered and the 24 others, each given the event's arguments. */
static HRESULT WINAPI control_override(void *iface, IInspectable *arguments) { return S_OK; }

/* ControlProtected.GetTemplateChild: there is no template to find a part in. */
static HRESULT WINAPI template_child(void *iface, HSTRING name, IInspectable **out) { return answer_null((void **)out); }

/* IsEnabledChanged, raised with the whole as sender. */
static void enabled_changed(struct dependency_object *base, IUnknown *property, IInspectable *old_value, IInspectable *new_value)
{
	struct control *self = (struct control *)base;
	IInspectable *arguments = NULL;
	if (!self->enabled_changed.count || FAILED(changed_arguments_make(property, old_value, new_value, &arguments)))
		return;
	IUnknown *whole = composable_whole(&self->base.base.base);
	handlers_raise(&self->enabled_changed, whole, arguments);
	release(arguments);
}

/* Content: the element a control holds is its child. */
static HRESULT accept_content(struct dependency_object *base, IInspectable *value)
{
	struct element *self = (struct element *)base, *child;
	if (!value || !(child = element_from((IUnknown *)value)))
		return S_OK;
	if (child->parent) return child->parent == self ? S_OK : E_INVALIDARG;
	return names_can_attach(self, child, self->first_child);
}

static HRESULT accept_user_content(struct dependency_object *base, IInspectable *value)
{
	if (value && !element_from((IUnknown *)value))
		return E_INVALIDARG;
	return accept_content(base, value);
}

static void adopt(struct element *self, IInspectable *old_value, IInspectable *new_value)
{
	struct element *old_child = old_value ? element_from((IUnknown *)old_value) : NULL;
	struct element *new_child = new_value ? element_from((IUnknown *)new_value) : NULL;
	if (old_child == new_child)
		return;
	if (old_child)
		element_orphan(self, old_child);
	if (new_child)
		element_adopt(self, new_child);
}

static void content_changed(struct dependency_object *base, IUnknown *property, IInspectable *old_value, IInspectable *new_value)
{
	struct element *self = (struct element *)base;
	adopt(self, old_value, new_value);
	IUnknown *overrides = element_face(self, &iid_IContentControlOverrides);
	if (overrides) {
		((HRESULT (WINAPI *)(void *, IInspectable *, IInspectable *))method(overrides, IContentControlOverrides_OnContentChanged))(overrides,
			old_value, new_value);
		release(overrides);
	}
}

static void user_content_changed(struct dependency_object *base, IUnknown *property, IInspectable *old_value, IInspectable *new_value)
{
	adopt((struct element *)base, old_value, new_value);
}

static const struct property_hooks enabled_hooks = {NULL, enabled_changed};
static const struct property_hooks content_hooks = {accept_content, content_changed};
static const struct property_hooks user_content_hooks = {accept_user_content, user_content_changed};

static HRESULT WINAPI get_content(void *iface, IInspectable **out) { return value_get_object(iface, content_property, out); }
static HRESULT WINAPI put_content(void *iface, IInspectable *value) { return value_set_object(iface, content_property, value); }
static HRESULT WINAPI get_user_content(void *iface, IInspectable **out) { return value_get_object(iface, user_content_property, out); }
static HRESULT WINAPI put_user_content(void *iface, IInspectable *value) { return value_set_object(iface, user_content_property, value); }

/* ContentControlOverrides: each is told the old and the new value. */
static HRESULT WINAPI content_override(void *iface, IInspectable *old_value, IInspectable *new_value) { return S_OK; }

/* Page */
static HRESULT WINAPI get_frame(void *iface, IInspectable **out) { return value_get_object(iface, frame_property, out); }
static HRESULT WINAPI page_override(void *iface, IInspectable *arguments) { return S_OK; }

/* The identifiers of the properties. */
IDENTIFIER(font_size_identifier, font_size_property)
IDENTIFIER(font_family_identifier, font_family_property)
IDENTIFIER(font_weight_identifier, font_weight_property)
IDENTIFIER(font_style_identifier, font_style_property)
IDENTIFIER(font_stretch_identifier, font_stretch_property)
IDENTIFIER(character_spacing_identifier, character_spacing_property)
IDENTIFIER(foreground_identifier, foreground_property)
IDENTIFIER(tab_stop_identifier, tab_stop_property)
IDENTIFIER(enabled_identifier, enabled_property)
IDENTIFIER(tab_index_identifier, tab_index_property)
IDENTIFIER(tab_navigation_identifier, tab_navigation_property)
IDENTIFIER(template_identifier, template_property)
IDENTIFIER(padding_identifier, padding_property)
IDENTIFIER(horizontal_content_identifier, horizontal_content_property)
IDENTIFIER(vertical_content_identifier, vertical_content_property)
IDENTIFIER(background_identifier, background_property)
IDENTIFIER(border_thickness_identifier, border_thickness_property)
IDENTIFIER(border_brush_identifier, border_brush_property)
IDENTIFIER(default_style_key_identifier, default_style_key_property)
IDENTIFIER(focus_state_identifier, focus_state_property)
IDENTIFIER(content_identifier, content_property)
IDENTIFIER(content_template_identifier, content_template_property)
IDENTIFIER(content_template_selector_identifier, content_template_selector_property)
IDENTIFIER(content_transitions_identifier, content_transitions_property)
IDENTIFIER(user_content_identifier, user_content_property)
IDENTIFIER(frame_identifier, frame_property)
IDENTIFIER(top_app_bar_identifier, top_app_bar_property)
IDENTIFIER(bottom_app_bar_identifier, bottom_app_bar_property)

static void destroy_control(struct object *base)
{
	struct control *self = (struct control *)base;
	/* The element a control holds is no one's child once the control goes. */
	for (UINT32 index = 0; index < self->base.base.count; ++index) {
		struct element *child = element_from((IUnknown *)dependency_local(&self->base.base, index));
		if (child)
			element_orphan(&self->base, child);
	}
	handlers_clear(&self->enabled_changed);
	element_close(&self->base);
}

#define ELEMENT_IIDS {&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI}, {&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, \
	{&iid_IFrameworkElement, FACE_FRAMEWORK}, {&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {&iid_IControl, FACE_CONTROL}, \
	{&iid_IControlOverrides, FACE_CONTROL_OVERRIDES}, {&iid_IControlProtected, FACE_CONTROL_PROTECTED}
static const struct face_iid control_iids[] = {ELEMENT_IIDS, {NULL, 0}};
static const struct face_iid content_iids[] = {ELEMENT_IIDS, {&iid_IContentControl, FACE_CONTENT},
	{&iid_IContentControlOverrides, FACE_CONTENT_OVERRIDES}, {NULL, 0}};
static const struct face_iid user_iids[] = {ELEMENT_IIDS, {&iid_IUserControl, FACE_USER}, {NULL, 0}};
static const struct face_iid page_iids[] = {ELEMENT_IIDS, {&iid_IUserControl, FACE_USER}, {&iid_IPage, FACE_PAGE},
	{&iid_IPageOverrides, FACE_PAGE_OVERRIDES}, {NULL, 0}};
static const struct kind control_kind = {"Control", L"Windows.UI.Xaml.Controls.Control", control_iids, destroy_control};
static const struct kind content_kind = {"ContentControl", L"Windows.UI.Xaml.Controls.ContentControl", content_iids, destroy_control};
static const struct kind user_kind = {"UserControl", L"Windows.UI.Xaml.Controls.UserControl", user_iids, destroy_control};
static const struct kind page_kind = {"Page", L"Windows.UI.Xaml.Controls.Page", page_iids, destroy_control};

static const void *const *control_tables[CONTROL_FACES];

/* A new control of a kind: the tables of the faces it has, the others left empty. */
static HRESULT make_control(const struct kind *kind, size_t faces, size_t face, IInspectable *outer, IInspectable **inner, void **out)
{
	const void *const *tables[CONTROL_FACES] = {0};
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	for (const struct face_iid *entry = kind->iids; entry->iid; ++entry)
		tables[entry->face] = control_tables[entry->face];
	tables[0] = control_tables[0];
	struct control *self = make(sizeof *self, kind, tables, faces);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = element_open(&self->base, outer, inner, out, face);
	if (FAILED(result))
		release(face_of(&self->base.base.base.base, 0));
	return result;
}

static HRESULT WINAPI control_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_control(&control_kind, FACE_CONTROL_PROTECTED + 1, FACE_CONTROL, outer, inner, out);
}

static HRESULT WINAPI content_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_control(&content_kind, FACE_CONTENT_OVERRIDES + 1, FACE_CONTENT, outer, inner, out);
}

static HRESULT WINAPI user_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_control(&user_kind, FACE_USER + 1, FACE_USER, outer, inner, out);
}

static HRESULT WINAPI page_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_control(&page_kind, FACE_PAGE_OVERRIDES + 1, FACE_PAGE, outer, inner, out);
}

static HRESULT WINAPI content_activate(void *iface, IInspectable **out) { return content_create(iface, NULL, NULL, (void **)out); }
static HRESULT WINAPI user_activate(void *iface, IInspectable **out) { return user_create(iface, NULL, NULL, (void **)out); }
static HRESULT WINAPI page_activate(void *iface, IInspectable **out) { return page_create(iface, NULL, NULL, (void **)out); }

struct object control_class, content_control_class, user_control_class, page_class;
static const struct face_iid control_class_iids[] = {{&iid_factory, 0}, {&iid_IControlFactory, 1}, {&iid_IControlStatics, 2}, {NULL, 0}};
static const struct face_iid content_class_iids[] = {{&iid_factory, 0}, {&iid_IContentControlFactory, 1}, {&iid_IContentControlStatics, 2},
	{NULL, 0}};
static const struct face_iid user_class_iids[] = {{&iid_factory, 0}, {&iid_IUserControlFactory, 1}, {&iid_IUserControlStatics, 2}, {NULL, 0}};
static const struct face_iid page_class_iids[] = {{&iid_factory, 0}, {&iid_IPageFactory, 1}, {&iid_IPageStatics, 2}, {NULL, 0}};
static const struct kind control_class_kind = {"Control", L"Windows.UI.Xaml.Controls.Control", control_class_iids, NULL};
static const struct kind content_class_kind = {"ContentControl", L"Windows.UI.Xaml.Controls.ContentControl", content_class_iids, NULL};
static const struct kind user_class_kind = {"UserControl", L"Windows.UI.Xaml.Controls.UserControl", user_class_iids, NULL};
static const struct kind page_class_kind = {"Page", L"Windows.UI.Xaml.Controls.Page", page_class_iids, NULL};
TABLE(control_activation_table, 0, FACTORY);
TABLE(content_activation_table, 0, INSPECTABLE, (const void *)content_activate);
TABLE(user_activation_table, 0, INSPECTABLE, (const void *)user_activate);
TABLE(page_activation_table, 0, INSPECTABLE, (const void *)page_activate);

static IInspectable *boxed_double(DOUBLE number)
{
	IInspectable *value = NULL;
	box_double(number, &value);
	return value;
}

static IInspectable *boxed_enum(INT32 number)
{
	IInspectable *value = NULL;
	box_int32(number, &value);
	return value;
}

static IInspectable *boxed_flag(boolean flag)
{
	IInspectable *value = NULL;
	box_boolean(flag, &value);
	return value;
}

static IInspectable *boxed_thickness(void)
{
	const struct thickness zero = {0};
	IInspectable *value = NULL;
	box_struct(&iid_IReference_Thickness, &zero, sizeof zero, &value);
	return value;
}

static BOOL register_properties(void)
{
	static const WCHAR control[] = L"Windows.UI.Xaml.Controls.Control", content[] = L"Windows.UI.Xaml.Controls.ContentControl";
	static const WCHAR user[] = L"Windows.UI.Xaml.Controls.UserControl", page[] = L"Windows.UI.Xaml.Controls.Page";
	const struct font_weight normal = {FONT_WEIGHT_NORMAL};
	IInspectable *weight = NULL;
	box_struct(&iid_IReference_FontWeight, &normal, sizeof normal, &weight);
	font_size_property = property_builtin(L"FontSize", L"Double", 0, control, boxed_double(11), FALSE);
	font_family_property = property_builtin(L"FontFamily", L"Windows.UI.Xaml.Media.FontFamily", 1, control, NULL, FALSE);
	font_weight_property = property_builtin(L"FontWeight", L"Windows.UI.Text.FontWeight", 1, control, weight, FALSE);
	font_style_property = property_builtin(L"FontStyle", L"Windows.UI.Text.FontStyle", 1, control, boxed_enum(FONT_STYLE_NORMAL), FALSE);
	font_stretch_property = property_builtin(L"FontStretch", L"Windows.UI.Text.FontStretch", 1, control, boxed_enum(FONT_STRETCH_NORMAL),
		FALSE);
	character_spacing_property = property_builtin(L"CharacterSpacing", L"Int32", 0, control, boxed_enum(0), FALSE);
	foreground_property = property_builtin(L"Foreground", L"Windows.UI.Xaml.Media.Brush", 1, control, NULL, FALSE);
	tab_stop_property = property_builtin(L"IsTabStop", L"Boolean", 0, control, boxed_flag(TRUE), FALSE);
	enabled_property = property_builtin(L"IsEnabled", L"Boolean", 0, control, boxed_flag(TRUE), FALSE);
	tab_index_property = property_builtin(L"TabIndex", L"Int32", 0, control, boxed_enum(0x7fffffff), FALSE);
	tab_navigation_property = property_builtin(L"TabNavigation", L"Windows.UI.Xaml.Input.KeyboardNavigationMode", 1, control,
		boxed_enum(NAVIGATION_LOCAL), FALSE);
	template_property = property_builtin(L"Template", L"Windows.UI.Xaml.Controls.ControlTemplate", 1, control, NULL, FALSE);
	padding_property = property_builtin(L"Padding", L"Windows.UI.Xaml.Thickness", 1, control, boxed_thickness(), FALSE);
	horizontal_content_property = property_builtin(L"HorizontalContentAlignment", L"Windows.UI.Xaml.HorizontalAlignment", 1, control,
		boxed_enum(ALIGNMENT_CENTER), FALSE);
	vertical_content_property = property_builtin(L"VerticalContentAlignment", L"Windows.UI.Xaml.VerticalAlignment", 1, control,
		boxed_enum(ALIGNMENT_CENTER), FALSE);
	background_property = property_builtin(L"Background", L"Windows.UI.Xaml.Media.Brush", 1, control, NULL, FALSE);
	border_thickness_property = property_builtin(L"BorderThickness", L"Windows.UI.Xaml.Thickness", 1, control, boxed_thickness(), FALSE);
	border_brush_property = property_builtin(L"BorderBrush", L"Windows.UI.Xaml.Media.Brush", 1, control, NULL, FALSE);
	default_style_key_property = property_builtin(L"DefaultStyleKey", L"Object", 0, control, NULL, FALSE);
	focus_state_property = property_builtin(L"FocusState", L"Windows.UI.Xaml.FocusState", 1, control, boxed_enum(FOCUS_UNFOCUSED), FALSE);
	content_property = property_builtin(L"Content", L"Object", 0, content, NULL, FALSE);
	content_template_property = property_builtin(L"ContentTemplate", L"Windows.UI.Xaml.DataTemplate", 1, content, NULL, FALSE);
	content_template_selector_property = property_builtin(L"ContentTemplateSelector", L"Windows.UI.Xaml.Controls.DataTemplateSelector", 1,
		content, NULL, FALSE);
	content_transitions_property = property_builtin(L"ContentTransitions", L"Windows.UI.Xaml.Media.Animation.TransitionCollection", 1,
		content, NULL, FALSE);
	user_content_property = property_builtin(L"Content", L"Windows.UI.Xaml.UIElement", 1, user, NULL, FALSE);
	frame_property = property_builtin(L"Frame", L"Windows.UI.Xaml.Controls.Frame", 1, page, NULL, FALSE);
	cache_mode_property = property_builtin(L"NavigationCacheMode", L"Windows.UI.Xaml.Navigation.NavigationCacheMode", 1, page,
		boxed_enum(CACHE_DISABLED), FALSE);
	top_app_bar_property = property_builtin(L"TopAppBar", L"Windows.UI.Xaml.Controls.AppBar", 1, page, NULL, FALSE);
	bottom_app_bar_property = property_builtin(L"BottomAppBar", L"Windows.UI.Xaml.Controls.AppBar", 1, page, NULL, FALSE);
	IUnknown *all[] = {font_size_property, font_family_property, font_weight_property, font_style_property, font_stretch_property,
		character_spacing_property, foreground_property, tab_stop_property, enabled_property, tab_index_property, tab_navigation_property,
		template_property, padding_property, horizontal_content_property, vertical_content_property, background_property,
		border_thickness_property, border_brush_property, default_style_key_property, focus_state_property, content_property,
		content_template_property, content_template_selector_property, content_transitions_property, user_content_property, frame_property,
		cache_mode_property, top_app_bar_property, bottom_app_bar_property};
	for (size_t index = 0; index < ARRAYSIZE(all); ++index)
		if (!all[index])
			return FALSE;
	property_inherit(font_size_property, INHERIT_FONT_SIZE);
	property_inherit(font_family_property, INHERIT_FONT_FAMILY);
	property_inherit(font_weight_property, INHERIT_FONT_WEIGHT);
	property_inherit(font_style_property, INHERIT_FONT_STYLE);
	property_inherit(font_stretch_property, INHERIT_FONT_STRETCH);
	property_inherit(character_spacing_property, INHERIT_CHARACTER_SPACING);
	property_inherit(foreground_property, INHERIT_FOREGROUND);
	property_hook(enabled_property, &enabled_hooks);
	property_hook(content_property, &content_hooks);
	property_hook(user_content_property, &user_content_hooks);
	return TRUE;
}

#define SET(table, slot, function) (table)[slot] = (const void *)(function)

BOOL controls_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	if (!register_properties())
		return FALSE;
	const void **control = table_make(FACE_CONTROL, IControl_stubs, IControl_methods, composed_inspectable);
	const void **overrides = table_make(FACE_CONTROL_OVERRIDES, IControlOverrides_stubs, IControlOverrides_methods, composed_inspectable);
	const void **protected = table_make(FACE_CONTROL_PROTECTED, IControlProtected_stubs, IControlProtected_methods, composed_inspectable);
	const void **content = table_make(FACE_CONTENT, IContentControl_stubs, IContentControl_methods, composed_inspectable);
	const void **content_overrides = table_make(FACE_CONTENT_OVERRIDES, IContentControlOverrides_stubs, IContentControlOverrides_methods,
		composed_inspectable);
	const void **user = table_make(FACE_USER, IUserControl_stubs, IUserControl_methods, composed_inspectable);
	const void **page = table_make(FACE_PAGE, IPage_stubs, IPage_methods, composed_inspectable);
	const void **page_overrides = table_make(FACE_PAGE_OVERRIDES, IPageOverrides_stubs, IPageOverrides_methods, composed_inspectable);
	const void **control_factory = table_make(1, IControlFactory_stubs, IControlFactory_methods, inspectable_methods);
	const void **control_statics = table_make(2, IControlStatics_stubs, IControlStatics_methods, inspectable_methods);
	const void **content_factory = table_make(1, IContentControlFactory_stubs, IContentControlFactory_methods, inspectable_methods);
	const void **content_statics = table_make(2, IContentControlStatics_stubs, IContentControlStatics_methods, inspectable_methods);
	const void **user_factory = table_make(1, IUserControlFactory_stubs, IUserControlFactory_methods, inspectable_methods);
	const void **user_statics = table_make(2, IUserControlStatics_stubs, IUserControlStatics_methods, inspectable_methods);
	const void **page_factory = table_make(1, IPageFactory_stubs, IPageFactory_methods, inspectable_methods);
	const void **page_statics = table_make(2, IPageStatics_stubs, IPageStatics_methods, inspectable_methods);
	const void **made[] = {control, overrides, protected, content, content_overrides, user, page, page_overrides, control_factory,
		control_statics, content_factory, content_statics, user_factory, user_statics, page_factory, page_statics};
	for (size_t index = 0; index < ARRAYSIZE(made); ++index)
		if (!made[index])
			return FALSE;

	SET(control, IControl_get_FontSize, get_font_size);
	SET(control, IControl_put_FontSize, put_font_size);
	SET(control, IControl_get_FontFamily, get_font_family);
	SET(control, IControl_put_FontFamily, put_font_family);
	SET(control, IControl_get_FontWeight, get_font_weight);
	SET(control, IControl_put_FontWeight, put_font_weight);
	SET(control, IControl_get_FontStyle, get_font_style);
	SET(control, IControl_put_FontStyle, put_font_style);
	SET(control, IControl_get_FontStretch, get_font_stretch);
	SET(control, IControl_put_FontStretch, put_font_stretch);
	SET(control, IControl_get_CharacterSpacing, get_character_spacing);
	SET(control, IControl_put_CharacterSpacing, put_character_spacing);
	SET(control, IControl_get_Foreground, get_foreground);
	SET(control, IControl_put_Foreground, put_foreground);
	SET(control, IControl_get_IsTabStop, get_tab_stop);
	SET(control, IControl_put_IsTabStop, put_tab_stop);
	SET(control, IControl_get_IsEnabled, get_enabled);
	SET(control, IControl_put_IsEnabled, put_enabled);
	SET(control, IControl_get_TabIndex, get_tab_index);
	SET(control, IControl_put_TabIndex, put_tab_index);
	SET(control, IControl_get_TabNavigation, get_tab_navigation);
	SET(control, IControl_put_TabNavigation, put_tab_navigation);
	SET(control, IControl_get_Template, get_template);
	SET(control, IControl_put_Template, put_template);
	SET(control, IControl_get_Padding, get_padding);
	SET(control, IControl_put_Padding, put_padding);
	SET(control, IControl_get_HorizontalContentAlignment, get_horizontal_content);
	SET(control, IControl_put_HorizontalContentAlignment, put_horizontal_content);
	SET(control, IControl_get_VerticalContentAlignment, get_vertical_content);
	SET(control, IControl_put_VerticalContentAlignment, put_vertical_content);
	SET(control, IControl_get_Background, get_background);
	SET(control, IControl_put_Background, put_background);
	SET(control, IControl_get_BorderThickness, get_border_thickness);
	SET(control, IControl_put_BorderThickness, put_border_thickness);
	SET(control, IControl_get_BorderBrush, get_border_brush);
	SET(control, IControl_put_BorderBrush, put_border_brush);
	SET(control, IControl_get_FocusState, get_focus_state);
	SET(control, IControl_add_IsEnabledChanged, add_enabled_changed);
	SET(control, IControl_remove_IsEnabledChanged, remove_enabled_changed);
	SET(control, IControl_ApplyTemplate, apply_template);
	SET(control, IControl_Focus, control_focus);
	for (size_t slot = 6; slot < IControlOverrides_methods; ++slot)
		SET(overrides, slot, control_override);
	SET(protected, IControlProtected_get_DefaultStyleKey, get_default_style_key);
	SET(protected, IControlProtected_put_DefaultStyleKey, put_default_style_key);
	SET(protected, IControlProtected_GetTemplateChild, template_child);
	SET(content, IContentControl_get_Content, get_content);
	SET(content, IContentControl_put_Content, put_content);
	SET(content, IContentControl_get_ContentTemplate, get_content_template);
	SET(content, IContentControl_put_ContentTemplate, put_content_template);
	SET(content, IContentControl_get_ContentTemplateSelector, get_content_template_selector);
	SET(content, IContentControl_put_ContentTemplateSelector, put_content_template_selector);
	SET(content, IContentControl_get_ContentTransitions, get_content_transitions);
	SET(content, IContentControl_put_ContentTransitions, put_content_transitions);
	for (size_t slot = 6; slot < IContentControlOverrides_methods; ++slot)
		SET(content_overrides, slot, content_override);
	SET(user, IUserControl_get_Content, get_user_content);
	SET(user, IUserControl_put_Content, put_user_content);
	SET(page, IPage_get_Frame, get_frame);
	SET(page, IPage_get_NavigationCacheMode, get_cache_mode);
	SET(page, IPage_put_NavigationCacheMode, put_cache_mode);
	SET(page, IPage_get_TopAppBar, get_top_app_bar);
	SET(page, IPage_put_TopAppBar, put_top_app_bar);
	SET(page, IPage_get_BottomAppBar, get_bottom_app_bar);
	SET(page, IPage_put_BottomAppBar, put_bottom_app_bar);
	for (size_t slot = 6; slot < IPageOverrides_methods; ++slot)
		SET(page_overrides, slot, page_override);

	SET(control_factory, IControlFactory_CreateInstance, control_create);
	SET(content_factory, IContentControlFactory_CreateInstance, content_create);
	SET(user_factory, IUserControlFactory_CreateInstance, user_create);
	SET(page_factory, IPageFactory_CreateInstance, page_create);
	SET(control_statics, IControlStatics_get_FontSizeProperty, font_size_identifier);
	SET(control_statics, IControlStatics_get_FontFamilyProperty, font_family_identifier);
	SET(control_statics, IControlStatics_get_FontWeightProperty, font_weight_identifier);
	SET(control_statics, IControlStatics_get_FontStyleProperty, font_style_identifier);
	SET(control_statics, IControlStatics_get_FontStretchProperty, font_stretch_identifier);
	SET(control_statics, IControlStatics_get_CharacterSpacingProperty, character_spacing_identifier);
	SET(control_statics, IControlStatics_get_ForegroundProperty, foreground_identifier);
	SET(control_statics, IControlStatics_get_IsTabStopProperty, tab_stop_identifier);
	SET(control_statics, IControlStatics_get_IsEnabledProperty, enabled_identifier);
	SET(control_statics, IControlStatics_get_TabIndexProperty, tab_index_identifier);
	SET(control_statics, IControlStatics_get_TabNavigationProperty, tab_navigation_identifier);
	SET(control_statics, IControlStatics_get_TemplateProperty, template_identifier);
	SET(control_statics, IControlStatics_get_PaddingProperty, padding_identifier);
	SET(control_statics, IControlStatics_get_HorizontalContentAlignmentProperty, horizontal_content_identifier);
	SET(control_statics, IControlStatics_get_VerticalContentAlignmentProperty, vertical_content_identifier);
	SET(control_statics, IControlStatics_get_BackgroundProperty, background_identifier);
	SET(control_statics, IControlStatics_get_BorderThicknessProperty, border_thickness_identifier);
	SET(control_statics, IControlStatics_get_BorderBrushProperty, border_brush_identifier);
	SET(control_statics, IControlStatics_get_DefaultStyleKeyProperty, default_style_key_identifier);
	SET(control_statics, IControlStatics_get_FocusStateProperty, focus_state_identifier);
	SET(content_statics, IContentControlStatics_get_ContentProperty, content_identifier);
	SET(content_statics, IContentControlStatics_get_ContentTemplateProperty, content_template_identifier);
	SET(content_statics, IContentControlStatics_get_ContentTemplateSelectorProperty, content_template_selector_identifier);
	SET(content_statics, IContentControlStatics_get_ContentTransitionsProperty, content_transitions_identifier);
	SET(user_statics, IUserControlStatics_get_ContentProperty, user_content_identifier);
	SET(page_statics, IPageStatics_get_FrameProperty, frame_identifier);
	SET(page_statics, IPageStatics_get_TopAppBarProperty, top_app_bar_identifier);
	SET(page_statics, IPageStatics_get_BottomAppBarProperty, bottom_app_bar_identifier);

	for (size_t place = 0; place < FACE_ELEMENT_FIRST_OWN; ++place)
		control_tables[place] = element_tables[place];
	control_tables[FACE_CONTROL] = control;
	control_tables[FACE_CONTROL_OVERRIDES] = overrides;
	control_tables[FACE_CONTROL_PROTECTED] = protected;
	control_tables[FACE_CONTENT] = content;
	control_tables[FACE_CONTENT_OVERRIDES] = content_overrides;
	control_tables[FACE_USER] = user;
	control_tables[FACE_PAGE] = page;
	control_tables[FACE_PAGE_OVERRIDES] = page_overrides;
	control_class = (struct object){{control_activation_table.slots, control_factory, control_statics}, &control_class_kind, 1};
	content_control_class = (struct object){{content_activation_table.slots, content_factory, content_statics}, &content_class_kind, 1};
	user_control_class = (struct object){{user_activation_table.slots, user_factory, user_statics}, &user_class_kind, 1};
	page_class = (struct object){{page_activation_table.slots, page_factory, page_statics}, &page_class_kind, 1};
	return TRUE;
}
