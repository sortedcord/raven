/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.UIElement and FrameworkElement, which every element derives from, as their documentation describes them.
 *
 * - Their properties are dependency properties of the documented types and defaults: Opacity 1, Visibility Visible, IsHitTestVisible true,
 *   AllowDrop false, UseLayoutRounding true, IsTapEnabled, IsDoubleTapEnabled, IsRightTapEnabled and IsHoldingEnabled true, ManipulationMode
 *   System, RenderTransformOrigin (0, 0), and Clip, RenderTransform, Projection, Transitions and CacheMode unset;
 *   Width and Height NaN (automatic), MinWidth and MinHeight 0, MaxWidth and MaxHeight infinite, the alignments Stretch, Margin 0, Name
 *   empty, and Tag, DataContext, Language and Style unset. Their identifiers are the statics of each class. DataContext, FlowDirection and
 *   Language are inherited from an element's ancestors, as WinUI's metadata marks them.
 * - Parent is the element an element is the child of, which a panel's Children sets; an element is the child of one element at most.
 * - Loaded and Unloaded are raised as elements enter and leave the live tree (tree.c); SizeChanged and LayoutUpdated keep their handlers
 *   and are not raised yet. Nothing is laid out or drawn yet: the sizes an element reports are 0, and the overrides of layout, which the
 *   app's classes may replace, measure nothing and arrange as given.
 * - Elements may be composed (composable.c), as an app's controls and pages derive from them. Every element has the faces of
 *   FACE_DEPENDENCY to FACE_FRAMEWORK_OVERRIDES at those places, so one table of each serves every element class; a class adds its own
 *   interfaces after them. */
#include "xaml.h"
#include "xaml_tables.h"

/* Windows.UI.Xaml.HorizontalAlignment and VerticalAlignment: Stretch; Visibility: Visible; FlowDirection: LeftToRight. */
#define ALIGNMENT_STRETCH 3
#define VISIBILITY_VISIBLE 0
/* Windows.UI.Xaml.Input.ManipulationModes.System, ManipulationMode's documented default. */
#define MANIPULATION_SYSTEM 0x10000
#define FLOW_LEFT_TO_RIGHT 0

struct thickness {
	DOUBLE left, top, right, bottom;
};

struct size {
	FLOAT width, height;
};

struct point {
	FLOAT x, y;
};

struct rect {
	FLOAT x, y, width, height;
};

static IUnknown *opacity_property, *visibility_property, *hit_test_property;
static IUnknown *allow_drop_property, *clip_property, *render_transform_property, *projection_property, *origin_property, *rounding_property,
	*transitions_property, *cache_mode_property, *tap_property, *double_tap_property, *right_tap_property, *holding_property,
	*manipulation_property;
static IUnknown *tag_property, *language_property, *actual_width_property, *actual_height_property, *width_property, *height_property;
static IUnknown *min_width_property, *max_width_property, *min_height_property, *max_height_property, *horizontal_property;
static IUnknown *vertical_property, *margin_property, *name_property, *data_context_property, *style_property, *flow_property;

const void *const *element_tables[FACE_ELEMENT_FIRST_OWN];

static struct element *element_of(void *iface) { return (struct element *)owner(iface); }

/* UIElement */
DOUBLE_PROPERTY(opacity, opacity_property)
ENUM_PROPERTY(visibility, visibility_property)
FLAG_PROPERTY(hit_test, hit_test_property)
FLAG_PROPERTY(allow_drop, allow_drop_property)
OBJECT_PROPERTY(clip, clip_property)
OBJECT_PROPERTY(render_transform, render_transform_property)
OBJECT_PROPERTY(projection, projection_property)
FLAG_PROPERTY(rounding, rounding_property)
OBJECT_PROPERTY(transitions, transitions_property)
OBJECT_PROPERTY(cache_mode, cache_mode_property)
FLAG_PROPERTY(tap, tap_property)
FLAG_PROPERTY(double_tap, double_tap_property)
FLAG_PROPERTY(right_tap, right_tap_property)
FLAG_PROPERTY(holding, holding_property)
ENUM_PROPERTY(manipulation, manipulation_property)

/* RenderTransformOrigin, a Point of two Singles, passed by value. */
struct point {
	FLOAT x, y;
};

static HRESULT WINAPI get_origin(void *iface, struct point *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, origin_property, &value);
	if (SUCCEEDED(result))
		result = unbox_struct(value, &iid_IReference_Point, out);
	release(value);
	return result;
}

static HRESULT WINAPI put_origin(void *iface, struct point origin)
{
	IInspectable *value = NULL;
	HRESULT result = box_struct(&iid_IReference_Point, &origin, sizeof origin, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, origin_property, value);
	release(value);
	return result;
}

/* DesiredSize and RenderSize: nothing is measured or arranged yet. */
static HRESULT WINAPI zero_size(void *iface, struct size *out)
{
	if (!out)
		return E_POINTER;
	out->width = out->height = 0;
	return S_OK;
}

/* UIElementOverrides: no automation peer and no elements for touch targeting, as the base class has none of its own. */
static HRESULT WINAPI no_peer(void *iface, IInspectable **out) { return answer_null((void **)out); }
static HRESULT WINAPI disconnect_children(void *iface) { return S_OK; }
static HRESULT WINAPI no_touch_targets(void *iface, struct point point, struct rect bounds, IInspectable **out)
{
	return answer_null((void **)out);
}

/* FrameworkElement */
OBJECT_PROPERTY(tag, tag_property)
TEXT_PROPERTY(language, language_property)
DOUBLE_PROPERTY(width, width_property)
DOUBLE_PROPERTY(height, height_property)
DOUBLE_PROPERTY(min_width, min_width_property)
DOUBLE_PROPERTY(max_width, max_width_property)
DOUBLE_PROPERTY(min_height, min_height_property)
DOUBLE_PROPERTY(max_height, max_height_property)
ENUM_PROPERTY(horizontal, horizontal_property)
ENUM_PROPERTY(vertical, vertical_property)
TEXT_PROPERTY(name, name_property)
OBJECT_PROPERTY(data_context, data_context_property)
OBJECT_PROPERTY(style, style_property)
ENUM_PROPERTY(flow, flow_property)

static HRESULT WINAPI get_actual_width(void *iface, DOUBLE *out) { return value_get_double(iface, actual_width_property, out); }
static HRESULT WINAPI get_actual_height(void *iface, DOUBLE *out) { return value_get_double(iface, actual_height_property, out); }

static HRESULT WINAPI get_margin(void *iface, struct thickness *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, margin_property, &value);
	if (SUCCEEDED(result))
		result = unbox_struct(value, &iid_IReference_Thickness, out);
	release(value);
	return result;
}

static HRESULT WINAPI put_margin(void *iface, struct thickness margin)
{
	IInspectable *value = NULL;
	HRESULT result = box_struct(&iid_IReference_Thickness, &margin, sizeof margin, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, margin_property, value);
	release(value);
	return result;
}

IUnknown *element_face(struct element *self, REFIID iid)
{
	IUnknown *whole = composable_whole(&self->base.base), *face = NULL;
	whole->lpVtbl->QueryInterface(whole, iid, (void **)&face);
	return face;
}

static HRESULT WINAPI get_parent(void *iface, IUnknown **out)
{
	struct element *self = element_of(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (GetCurrentThreadId() != self->base.thread)
		return RPC_E_WRONG_THREAD;
	if (self->parent)
		*out = element_face(self->parent, &iid_dependency_object);
	return S_OK;
}

/* Resources: a resource dictionary (resources.c), made when first asked for. */
static HRESULT WINAPI get_resources(void *iface, IUnknown **out)
{
	struct element *self = element_of(iface);
	if (GetCurrentThreadId() != self->base.thread)
		return RPC_E_WRONG_THREAD;
	return resources_get(&self->resources, out);
}

static HRESULT WINAPI put_resources(void *iface, IUnknown *value)
{
	struct element *self = element_of(iface);
	if (GetCurrentThreadId() != self->base.thread)
		return RPC_E_WRONG_THREAD;
	return resources_put(&self->resources, value);
}

/* Loaded, Unloaded, SizeChanged and LayoutUpdated, and UIElement's routed events: their handlers are kept, and tree.c raises Loaded and
 * Unloaded. The routed events come with input. */
struct element_events {
	struct handlers lists[ELEMENT_EVENTS];
};

void element_raise(struct element *self, size_t event, IInspectable *arguments)
{
	if (self->events && self->events->lists[event].count)
		handlers_raise(&self->events->lists[event], composable_whole(&self->base.base), arguments);
}

static struct handlers *events_of(void *iface, size_t event)
{
	struct element *self = element_of(iface);
	if (!self->events)
		self->events = ALLOC(sizeof *self->events);
	return self->events ? &self->events->lists[event] : NULL;
}

static HRESULT add_event(void *iface, size_t event, void *handler, INT64 *token)
{
	struct handlers *list = events_of(iface, event);
	if (GetCurrentThreadId() != element_of(iface)->base.thread)
		return RPC_E_WRONG_THREAD;
	return list ? handlers_add(list, handler, token) : E_OUTOFMEMORY;
}

static HRESULT remove_event(void *iface, size_t event, INT64 token)
{
	struct handlers *list = events_of(iface, event);
	if (GetCurrentThreadId() != element_of(iface)->base.thread)
		return RPC_E_WRONG_THREAD;
	return list ? handlers_remove(list, token) : S_OK;
}

#define EVENT(name, event) \
	static HRESULT WINAPI add_##name(void *iface, void *handler, INT64 *token) { return add_event(iface, event, handler, token); } \
	static HRESULT WINAPI remove_##name(void *iface, INT64 token) { return remove_event(iface, event, token); }
EVENT(loaded, ELEMENT_LOADED)
EVENT(unloaded, ELEMENT_UNLOADED)
EVENT(size_changed, ELEMENT_SIZE_CHANGED)
EVENT(layout_updated, ELEMENT_LAYOUT_UPDATED)
EVENT(key_up, ELEMENT_KEY_UP)
EVENT(key_down, ELEMENT_KEY_DOWN)
EVENT(got_focus, ELEMENT_GOT_FOCUS)
EVENT(lost_focus, ELEMENT_LOST_FOCUS)
EVENT(drag_enter, ELEMENT_DRAG_ENTER)
EVENT(drag_leave, ELEMENT_DRAG_LEAVE)
EVENT(drag_over, ELEMENT_DRAG_OVER)
EVENT(drop, ELEMENT_DROP)
EVENT(pointer_pressed, ELEMENT_POINTER_PRESSED)
EVENT(pointer_moved, ELEMENT_POINTER_MOVED)
EVENT(pointer_released, ELEMENT_POINTER_RELEASED)
EVENT(pointer_entered, ELEMENT_POINTER_ENTERED)
EVENT(pointer_exited, ELEMENT_POINTER_EXITED)
EVENT(pointer_capture_lost, ELEMENT_POINTER_CAPTURE_LOST)
EVENT(pointer_canceled, ELEMENT_POINTER_CANCELED)
EVENT(pointer_wheel_changed, ELEMENT_POINTER_WHEEL_CHANGED)
EVENT(tapped, ELEMENT_TAPPED)
EVENT(double_tapped, ELEMENT_DOUBLE_TAPPED)
EVENT(holding, ELEMENT_HOLDING)
EVENT(right_tapped, ELEMENT_RIGHT_TAPPED)
EVENT(manipulation_starting, ELEMENT_MANIPULATION_STARTING)
EVENT(manipulation_inertia_starting, ELEMENT_MANIPULATION_INERTIA_STARTING)
EVENT(manipulation_started, ELEMENT_MANIPULATION_STARTED)
EVENT(manipulation_delta, ELEMENT_MANIPULATION_DELTA)
EVENT(manipulation_completed, ELEMENT_MANIPULATION_COMPLETED)

/* IUIElement's add_ and remove_ methods of its routed events, in the order of their places. */
static const void *const routed_events[] = {
	(const void *)add_key_up, (const void *)remove_key_up,
	(const void *)add_key_down, (const void *)remove_key_down,
	(const void *)add_got_focus, (const void *)remove_got_focus,
	(const void *)add_lost_focus, (const void *)remove_lost_focus,
	(const void *)add_drag_enter, (const void *)remove_drag_enter,
	(const void *)add_drag_leave, (const void *)remove_drag_leave,
	(const void *)add_drag_over, (const void *)remove_drag_over,
	(const void *)add_drop, (const void *)remove_drop,
	(const void *)add_pointer_pressed, (const void *)remove_pointer_pressed,
	(const void *)add_pointer_moved, (const void *)remove_pointer_moved,
	(const void *)add_pointer_released, (const void *)remove_pointer_released,
	(const void *)add_pointer_entered, (const void *)remove_pointer_entered,
	(const void *)add_pointer_exited, (const void *)remove_pointer_exited,
	(const void *)add_pointer_capture_lost, (const void *)remove_pointer_capture_lost,
	(const void *)add_pointer_canceled, (const void *)remove_pointer_canceled,
	(const void *)add_pointer_wheel_changed, (const void *)remove_pointer_wheel_changed,
	(const void *)add_tapped, (const void *)remove_tapped,
	(const void *)add_double_tapped, (const void *)remove_double_tapped,
	(const void *)add_holding, (const void *)remove_holding,
	(const void *)add_right_tapped, (const void *)remove_right_tapped,
	(const void *)add_manipulation_starting, (const void *)remove_manipulation_starting,
	(const void *)add_manipulation_inertia_starting, (const void *)remove_manipulation_inertia_starting,
	(const void *)add_manipulation_started, (const void *)remove_manipulation_started,
	(const void *)add_manipulation_delta, (const void *)remove_manipulation_delta,
	(const void *)add_manipulation_completed, (const void *)remove_manipulation_completed,
};

/* FrameworkElementOverrides: the base class measures nothing and takes the size it is arranged in. */
static HRESULT WINAPI measure_override(void *iface, struct size available, struct size *out)
{
	if (!out)
		return E_POINTER;
	out->width = out->height = 0;
	return S_OK;
}

static HRESULT WINAPI arrange_override(void *iface, struct size final, struct size *out)
{
	if (!out)
		return E_POINTER;
	*out = final;
	return S_OK;
}

static HRESULT WINAPI apply_template(void *iface) { return S_OK; }

/* The statics of UIElement and FrameworkElement: the identifiers of their properties. */
IDENTIFIER(opacity_identifier, opacity_property)
IDENTIFIER(visibility_identifier, visibility_property)
IDENTIFIER(hit_test_identifier, hit_test_property)
IDENTIFIER(allow_drop_identifier, allow_drop_property)
IDENTIFIER(clip_identifier, clip_property)
IDENTIFIER(render_transform_identifier, render_transform_property)
IDENTIFIER(projection_identifier, projection_property)
IDENTIFIER(origin_identifier, origin_property)
IDENTIFIER(rounding_identifier, rounding_property)
IDENTIFIER(transitions_identifier, transitions_property)
IDENTIFIER(cache_mode_identifier, cache_mode_property)
IDENTIFIER(tap_identifier, tap_property)
IDENTIFIER(double_tap_identifier, double_tap_property)
IDENTIFIER(right_tap_identifier, right_tap_property)
IDENTIFIER(holding_identifier, holding_property)
IDENTIFIER(manipulation_identifier, manipulation_property)
IDENTIFIER(tag_identifier, tag_property)
IDENTIFIER(language_identifier, language_property)
IDENTIFIER(actual_width_identifier, actual_width_property)
IDENTIFIER(actual_height_identifier, actual_height_property)
IDENTIFIER(width_identifier, width_property)
IDENTIFIER(height_identifier, height_property)
IDENTIFIER(min_width_identifier, min_width_property)
IDENTIFIER(max_width_identifier, max_width_property)
IDENTIFIER(min_height_identifier, min_height_property)
IDENTIFIER(max_height_identifier, max_height_property)
IDENTIFIER(horizontal_identifier, horizontal_property)
IDENTIFIER(vertical_identifier, vertical_property)
IDENTIFIER(margin_identifier, margin_property)
IDENTIFIER(name_identifier, name_property)
IDENTIFIER(data_context_identifier, data_context_property)
IDENTIFIER(style_identifier, style_property)
IDENTIFIER(flow_identifier, flow_property)

static struct element *element_of_face(IUnknown *face) { return element_of(face); }

struct element *element_from(IUnknown *any)
{
	IUnknown *face = NULL;
	if (!any || FAILED(any->lpVtbl->QueryInterface(any, &iid_IUIElement, (void **)&face)))
		return NULL;
	struct element *found = *(const void *const **)face == element_tables[FACE_UI] ? element_of_face(face) : NULL;
	release(face);
	return found;
}

/* An element inherits its parent's values. */
static struct dependency_object *element_up(struct dependency_object *self)
{
	struct element *parent = ((struct element *)self)->parent;
	return parent ? &parent->base : NULL;
}

/* A public SetValue/ClearValue on NameProperty must affect lookup just as the Name setter does. */
static HRESULT accept_name(struct dependency_object *base, IInspectable *value)
{
	if (base->up != element_up) return E_INVALIDARG;
	HSTRING name = NULL;
	HRESULT hr = unbox_string(value, &name);
	if (SUCCEEDED(hr)) hr = names_can_rename((struct element *)base, name);
	WindowsDeleteString(name);
	return hr;
}

static void name_changed(struct dependency_object *base, IUnknown *property, IInspectable *old, IInspectable *value)
{
	struct element *self = (struct element *)base;
	WindowsDeleteString(self->scope_name);
	self->scope_name = NULL;
	unbox_string(value, &self->scope_name);
	self->scope_raw = WindowsGetStringRawBuffer(self->scope_name, &self->scope_length);
}

static const struct property_hooks name_hooks = {accept_name, name_changed};

HRESULT element_open(struct element *self, IInspectable *outer, IInspectable **inner, void **instance, size_t face)
{
	self->base.up = element_up;
	HRESULT result = dependency_open(&self->base);
	if (FAILED(result))
		return result;
	return composable_hand_out(&self->base.base, outer, inner, instance, face);
}

void element_close(struct element *self)
{
	if (self->events) {
		for (size_t event = 0; event < ELEMENT_EVENTS; ++event)
			handlers_clear(&self->events->lists[event]);
		FREE(self->events);
		self->events = NULL;
	}
	WindowsDeleteString(self->scope_name);
	release(self->resources);
	self->resources = NULL;
	dependency_close(&self->base);
}

static void destroy_element(struct object *base) { element_close((struct element *)base); }

static const struct face_iid framework_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI},
	{&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, {&iid_IFrameworkElement, FACE_FRAMEWORK},
	{&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {NULL, 0}};
static const struct kind framework_kind = {"FrameworkElement", L"Windows.UI.Xaml.FrameworkElement", framework_iids, destroy_element};

static HRESULT WINAPI framework_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	struct element *self = make(sizeof *self, &framework_kind, element_tables, FACE_ELEMENT_FIRST_OWN);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = element_open(self, outer, inner, out, FACE_FRAMEWORK);
	if (FAILED(result))
		release(face_of(&self->base.base.base, 0));
	return result;
}

/* The class objects, whose statics tables are made with the element tables. */
struct object ui_element_class, framework_element_class;
static const struct face_iid ui_element_class_iids[] = {{&iid_factory, 0}, {&iid_IUIElementStatics, 1}, {NULL, 0}};
static const struct kind ui_element_class_kind = {"UIElement", L"Windows.UI.Xaml.UIElement", ui_element_class_iids, NULL};
static const struct face_iid framework_class_iids[] = {{&iid_factory, 0}, {&iid_IFrameworkElementFactory, 1},
	{&iid_IFrameworkElementStatics, 2}, {NULL, 0}};
static const struct kind framework_class_kind = {"FrameworkElement", L"Windows.UI.Xaml.FrameworkElement", framework_class_iids, NULL};
TABLE(class_factory_table, 0, FACTORY);
TABLE(element_inner_table, 0, COMPOSED_INNER);

static const void *const inspectable_methods[6] = {INSPECTABLE};

static IUnknown *builtin(const WCHAR *name, const WCHAR *type, INT32 kind, const WCHAR *owner_type, IInspectable *value)
{
	return property_builtin(name, type, kind, owner_type, value, FALSE);
}

static IInspectable *double_value(DOUBLE number)
{
	IInspectable *value = NULL;
	box_double(number, &value);
	return value;
}

static IInspectable *enum_value(INT32 number)
{
	IInspectable *value = NULL;
	box_int32(number, &value);
	return value;
}

static IInspectable *flag_value(boolean flag)
{
	IInspectable *value = NULL;
	box_boolean(flag, &value);
	return value;
}

static IInspectable *text_value(const WCHAR *text)
{
	IInspectable *value = NULL;
	HSTRING made = NULL;
	WindowsCreateString(text, (UINT32)lstrlenW(text), &made);
	box_string(made, &value);
	WindowsDeleteString(made);
	return value;
}

static BOOL register_properties(void)
{
	static const WCHAR ui[] = L"Windows.UI.Xaml.UIElement", framework[] = L"Windows.UI.Xaml.FrameworkElement";
	const struct thickness zero = {0};
	IInspectable *no_margin = NULL;
	box_struct(&iid_IReference_Thickness, &zero, sizeof zero, &no_margin);
	opacity_property = builtin(L"Opacity", L"Double", 0, ui, double_value(1));
	visibility_property = builtin(L"Visibility", L"Windows.UI.Xaml.Visibility", 1, ui, enum_value(VISIBILITY_VISIBLE));
	hit_test_property = builtin(L"IsHitTestVisible", L"Boolean", 0, ui, flag_value(TRUE));
	static const struct point no_origin;
	IInspectable *origin = NULL, *system_mode = NULL;
	box_struct(&iid_IReference_Point, &no_origin, sizeof no_origin, &origin);
	box_uint32(MANIPULATION_SYSTEM, &system_mode);
	allow_drop_property = builtin(L"AllowDrop", L"Boolean", 0, ui, flag_value(FALSE));
	clip_property = builtin(L"Clip", L"Windows.UI.Xaml.Media.RectangleGeometry", 1, ui, NULL);
	render_transform_property = builtin(L"RenderTransform", L"Windows.UI.Xaml.Media.Transform", 1, ui, NULL);
	projection_property = builtin(L"Projection", L"Windows.UI.Xaml.Media.Projection", 1, ui, NULL);
	origin_property = builtin(L"RenderTransformOrigin", L"Windows.Foundation.Point", 1, ui, origin);
	rounding_property = builtin(L"UseLayoutRounding", L"Boolean", 0, ui, flag_value(TRUE));
	transitions_property = builtin(L"Transitions", L"Windows.UI.Xaml.Media.Animation.TransitionCollection", 1, ui, NULL);
	cache_mode_property = builtin(L"CacheMode", L"Windows.UI.Xaml.Media.CacheMode", 1, ui, NULL);
	tap_property = builtin(L"IsTapEnabled", L"Boolean", 0, ui, flag_value(TRUE));
	double_tap_property = builtin(L"IsDoubleTapEnabled", L"Boolean", 0, ui, flag_value(TRUE));
	right_tap_property = builtin(L"IsRightTapEnabled", L"Boolean", 0, ui, flag_value(TRUE));
	holding_property = builtin(L"IsHoldingEnabled", L"Boolean", 0, ui, flag_value(TRUE));
	manipulation_property = builtin(L"ManipulationMode", L"Windows.UI.Xaml.Input.ManipulationModes", 1, ui, system_mode);
	tag_property = builtin(L"Tag", L"Object", 0, framework, NULL);
	language_property = builtin(L"Language", L"String", 0, framework, text_value(L""));
	actual_width_property = builtin(L"ActualWidth", L"Double", 0, framework, double_value(0));
	actual_height_property = builtin(L"ActualHeight", L"Double", 0, framework, double_value(0));
	width_property = builtin(L"Width", L"Double", 0, framework, double_value(__builtin_nan("")));
	height_property = builtin(L"Height", L"Double", 0, framework, double_value(__builtin_nan("")));
	min_width_property = builtin(L"MinWidth", L"Double", 0, framework, double_value(0));
	max_width_property = builtin(L"MaxWidth", L"Double", 0, framework, double_value(__builtin_inf()));
	min_height_property = builtin(L"MinHeight", L"Double", 0, framework, double_value(0));
	max_height_property = builtin(L"MaxHeight", L"Double", 0, framework, double_value(__builtin_inf()));
	horizontal_property = builtin(L"HorizontalAlignment", L"Windows.UI.Xaml.HorizontalAlignment", 1, framework, enum_value(ALIGNMENT_STRETCH));
	vertical_property = builtin(L"VerticalAlignment", L"Windows.UI.Xaml.VerticalAlignment", 1, framework, enum_value(ALIGNMENT_STRETCH));
	margin_property = builtin(L"Margin", L"Windows.UI.Xaml.Thickness", 1, framework, no_margin);
	name_property = builtin(L"Name", L"String", 0, framework, text_value(L""));
	data_context_property = builtin(L"DataContext", L"Object", 0, framework, NULL);
	style_property = builtin(L"Style", L"Windows.UI.Xaml.Style", 1, framework, NULL);
	flow_property = builtin(L"FlowDirection", L"Windows.UI.Xaml.FlowDirection", 1, framework, enum_value(FLOW_LEFT_TO_RIGHT));
	if (!(opacity_property && visibility_property && hit_test_property && allow_drop_property && clip_property && render_transform_property &&
		projection_property && origin_property && rounding_property && transitions_property && cache_mode_property && tap_property &&
		double_tap_property && right_tap_property && holding_property && manipulation_property && tag_property && language_property && actual_width_property &&
		actual_height_property && width_property && height_property && min_width_property && max_width_property && min_height_property &&
		max_height_property && horizontal_property && vertical_property && margin_property && name_property && data_context_property &&
		style_property && flow_property))
		return FALSE;
	property_hook(name_property, &name_hooks);
	property_inherit(data_context_property, INHERIT_DATA_CONTEXT);
	property_inherit(flow_property, INHERIT_FLOW_DIRECTION);
	property_inherit(language_property, INHERIT_LANGUAGE);
	return TRUE;
}

static BOOL make_tables(void)
{
	static const void *const dependency_methods[] = {DEPENDENCY_OBJECT};
	const void **dependency = ALLOC((ARRAYSIZE(dependency_methods) + 1) * sizeof *dependency);
	const void **ui = (const void **)table_make(FACE_UI, IUIElement_stubs, IUIElement_methods, composed_inspectable);
	const void **ui_overrides = table_make(FACE_UI_OVERRIDES, IUIElementOverrides_stubs, IUIElementOverrides_methods, composed_inspectable);
	const void **framework = table_make(FACE_FRAMEWORK, IFrameworkElement_stubs, IFrameworkElement_methods, composed_inspectable);
	const void **framework_overrides = table_make(FACE_FRAMEWORK_OVERRIDES, IFrameworkElementOverrides_stubs,
		IFrameworkElementOverrides_methods, composed_inspectable);
	const void **ui_statics = table_make(1, IUIElementStatics_stubs, IUIElementStatics_methods, inspectable_methods);
	const void **framework_statics = table_make(2, IFrameworkElementStatics_stubs, IFrameworkElementStatics_methods, inspectable_methods);
	const void **framework_factory = table_make(1, IFrameworkElementFactory_stubs, IFrameworkElementFactory_methods, inspectable_methods);
	if (!dependency || !ui || !ui_overrides || !framework || !framework_overrides || !ui_statics || !framework_statics || !framework_factory)
		return FALSE;
	dependency[0] = (const void *)(SIZE_T)FACE_DEPENDENCY;
	for (size_t place = 0; place < ARRAYSIZE(dependency_methods); ++place)
		dependency[place + 1] = dependency_methods[place];

	ui[IUIElement_get_DesiredSize] = (const void *)zero_size;
	ui[IUIElement_get_Opacity] = (const void *)get_opacity;
	ui[IUIElement_put_Opacity] = (const void *)put_opacity;
	ui[IUIElement_get_IsHitTestVisible] = (const void *)get_hit_test;
	ui[IUIElement_put_IsHitTestVisible] = (const void *)put_hit_test;
	ui[IUIElement_get_AllowDrop] = (const void *)get_allow_drop;
	ui[IUIElement_put_AllowDrop] = (const void *)put_allow_drop;
	ui[IUIElement_get_Clip] = (const void *)get_clip;
	ui[IUIElement_put_Clip] = (const void *)put_clip;
	ui[IUIElement_get_RenderTransform] = (const void *)get_render_transform;
	ui[IUIElement_put_RenderTransform] = (const void *)put_render_transform;
	ui[IUIElement_get_Projection] = (const void *)get_projection;
	ui[IUIElement_put_Projection] = (const void *)put_projection;
	ui[IUIElement_get_RenderTransformOrigin] = (const void *)get_origin;
	ui[IUIElement_put_RenderTransformOrigin] = (const void *)put_origin;
	ui[IUIElement_get_UseLayoutRounding] = (const void *)get_rounding;
	ui[IUIElement_put_UseLayoutRounding] = (const void *)put_rounding;
	ui[IUIElement_get_Transitions] = (const void *)get_transitions;
	ui[IUIElement_put_Transitions] = (const void *)put_transitions;
	ui[IUIElement_get_CacheMode] = (const void *)get_cache_mode;
	ui[IUIElement_put_CacheMode] = (const void *)put_cache_mode;
	ui[IUIElement_get_IsTapEnabled] = (const void *)get_tap;
	ui[IUIElement_put_IsTapEnabled] = (const void *)put_tap;
	ui[IUIElement_get_IsDoubleTapEnabled] = (const void *)get_double_tap;
	ui[IUIElement_put_IsDoubleTapEnabled] = (const void *)put_double_tap;
	ui[IUIElement_get_IsRightTapEnabled] = (const void *)get_right_tap;
	ui[IUIElement_put_IsRightTapEnabled] = (const void *)put_right_tap;
	ui[IUIElement_get_IsHoldingEnabled] = (const void *)get_holding;
	ui[IUIElement_put_IsHoldingEnabled] = (const void *)put_holding;
	ui[IUIElement_get_ManipulationMode] = (const void *)get_manipulation;
	ui[IUIElement_put_ManipulationMode] = (const void *)put_manipulation;
	_Static_assert(ARRAYSIZE(routed_events) == IUIElement_remove_ManipulationCompleted - IUIElement_add_KeyUp + 1,
		"the routed events of IUIElement are its methods from add_KeyUp to remove_ManipulationCompleted");
	for (size_t place = 0; place < ARRAYSIZE(routed_events); ++place)
		ui[IUIElement_add_KeyUp + place] = routed_events[place];
	ui[IUIElement_get_Visibility] = (const void *)get_visibility;
	ui[IUIElement_put_Visibility] = (const void *)put_visibility;
	ui[IUIElement_get_RenderSize] = (const void *)zero_size;
	ui_overrides[IUIElementOverrides_OnCreateAutomationPeer] = (const void *)no_peer;
	ui_overrides[IUIElementOverrides_OnDisconnectVisualChildren] = (const void *)disconnect_children;
	ui_overrides[IUIElementOverrides_FindSubElementsForTouchTargeting] = (const void *)no_touch_targets;

	framework[IFrameworkElement_get_Tag] = (const void *)get_tag;
	framework[IFrameworkElement_put_Tag] = (const void *)put_tag;
	framework[IFrameworkElement_get_Language] = (const void *)get_language;
	framework[IFrameworkElement_put_Language] = (const void *)put_language;
	framework[IFrameworkElement_get_ActualWidth] = (const void *)get_actual_width;
	framework[IFrameworkElement_get_ActualHeight] = (const void *)get_actual_height;
	framework[IFrameworkElement_get_Width] = (const void *)get_width;
	framework[IFrameworkElement_put_Width] = (const void *)put_width;
	framework[IFrameworkElement_get_Height] = (const void *)get_height;
	framework[IFrameworkElement_put_Height] = (const void *)put_height;
	framework[IFrameworkElement_get_MinWidth] = (const void *)get_min_width;
	framework[IFrameworkElement_put_MinWidth] = (const void *)put_min_width;
	framework[IFrameworkElement_get_MaxWidth] = (const void *)get_max_width;
	framework[IFrameworkElement_put_MaxWidth] = (const void *)put_max_width;
	framework[IFrameworkElement_get_MinHeight] = (const void *)get_min_height;
	framework[IFrameworkElement_put_MinHeight] = (const void *)put_min_height;
	framework[IFrameworkElement_get_MaxHeight] = (const void *)get_max_height;
	framework[IFrameworkElement_put_MaxHeight] = (const void *)put_max_height;
	framework[IFrameworkElement_get_HorizontalAlignment] = (const void *)get_horizontal;
	framework[IFrameworkElement_put_HorizontalAlignment] = (const void *)put_horizontal;
	framework[IFrameworkElement_get_VerticalAlignment] = (const void *)get_vertical;
	framework[IFrameworkElement_put_VerticalAlignment] = (const void *)put_vertical;
	framework[IFrameworkElement_get_Margin] = (const void *)get_margin;
	framework[IFrameworkElement_put_Margin] = (const void *)put_margin;
	framework[IFrameworkElement_FindName] = (const void *)element_find_name;
	framework[IFrameworkElement_get_Name] = (const void *)get_name;
	framework[IFrameworkElement_put_Name] = (const void *)put_name;
	framework[IFrameworkElement_get_DataContext] = (const void *)get_data_context;
	framework[IFrameworkElement_put_DataContext] = (const void *)put_data_context;
	framework[IFrameworkElement_get_Style] = (const void *)get_style;
	framework[IFrameworkElement_put_Style] = (const void *)put_style;
	framework[IFrameworkElement_get_Parent] = (const void *)get_parent;
	framework[IFrameworkElement_get_Resources] = (const void *)get_resources;
	framework[IFrameworkElement_put_Resources] = (const void *)put_resources;
	framework[IFrameworkElement_get_FlowDirection] = (const void *)get_flow;
	framework[IFrameworkElement_put_FlowDirection] = (const void *)put_flow;
	framework[IFrameworkElement_add_Loaded] = (const void *)add_loaded;
	framework[IFrameworkElement_remove_Loaded] = (const void *)remove_loaded;
	framework[IFrameworkElement_add_Unloaded] = (const void *)add_unloaded;
	framework[IFrameworkElement_remove_Unloaded] = (const void *)remove_unloaded;
	framework[IFrameworkElement_add_SizeChanged] = (const void *)add_size_changed;
	framework[IFrameworkElement_remove_SizeChanged] = (const void *)remove_size_changed;
	framework[IFrameworkElement_add_LayoutUpdated] = (const void *)add_layout_updated;
	framework[IFrameworkElement_remove_LayoutUpdated] = (const void *)remove_layout_updated;
	framework_overrides[IFrameworkElementOverrides_MeasureOverride] = (const void *)measure_override;
	framework_overrides[IFrameworkElementOverrides_ArrangeOverride] = (const void *)arrange_override;
	framework_overrides[IFrameworkElementOverrides_OnApplyTemplate] = (const void *)apply_template;

	ui_statics[IUIElementStatics_get_OpacityProperty] = (const void *)opacity_identifier;
	ui_statics[IUIElementStatics_get_VisibilityProperty] = (const void *)visibility_identifier;
	ui_statics[IUIElementStatics_get_IsHitTestVisibleProperty] = (const void *)hit_test_identifier;
	ui_statics[IUIElementStatics_get_AllowDropProperty] = (const void *)allow_drop_identifier;
	ui_statics[IUIElementStatics_get_ClipProperty] = (const void *)clip_identifier;
	ui_statics[IUIElementStatics_get_RenderTransformProperty] = (const void *)render_transform_identifier;
	ui_statics[IUIElementStatics_get_ProjectionProperty] = (const void *)projection_identifier;
	ui_statics[IUIElementStatics_get_RenderTransformOriginProperty] = (const void *)origin_identifier;
	ui_statics[IUIElementStatics_get_UseLayoutRoundingProperty] = (const void *)rounding_identifier;
	ui_statics[IUIElementStatics_get_TransitionsProperty] = (const void *)transitions_identifier;
	ui_statics[IUIElementStatics_get_CacheModeProperty] = (const void *)cache_mode_identifier;
	ui_statics[IUIElementStatics_get_IsTapEnabledProperty] = (const void *)tap_identifier;
	ui_statics[IUIElementStatics_get_IsDoubleTapEnabledProperty] = (const void *)double_tap_identifier;
	ui_statics[IUIElementStatics_get_IsRightTapEnabledProperty] = (const void *)right_tap_identifier;
	ui_statics[IUIElementStatics_get_IsHoldingEnabledProperty] = (const void *)holding_identifier;
	ui_statics[IUIElementStatics_get_ManipulationModeProperty] = (const void *)manipulation_identifier;
	framework_statics[IFrameworkElementStatics_get_TagProperty] = (const void *)tag_identifier;
	framework_statics[IFrameworkElementStatics_get_LanguageProperty] = (const void *)language_identifier;
	framework_statics[IFrameworkElementStatics_get_ActualWidthProperty] = (const void *)actual_width_identifier;
	framework_statics[IFrameworkElementStatics_get_ActualHeightProperty] = (const void *)actual_height_identifier;
	framework_statics[IFrameworkElementStatics_get_WidthProperty] = (const void *)width_identifier;
	framework_statics[IFrameworkElementStatics_get_HeightProperty] = (const void *)height_identifier;
	framework_statics[IFrameworkElementStatics_get_MinWidthProperty] = (const void *)min_width_identifier;
	framework_statics[IFrameworkElementStatics_get_MaxWidthProperty] = (const void *)max_width_identifier;
	framework_statics[IFrameworkElementStatics_get_MinHeightProperty] = (const void *)min_height_identifier;
	framework_statics[IFrameworkElementStatics_get_MaxHeightProperty] = (const void *)max_height_identifier;
	framework_statics[IFrameworkElementStatics_get_HorizontalAlignmentProperty] = (const void *)horizontal_identifier;
	framework_statics[IFrameworkElementStatics_get_VerticalAlignmentProperty] = (const void *)vertical_identifier;
	framework_statics[IFrameworkElementStatics_get_MarginProperty] = (const void *)margin_identifier;
	framework_statics[IFrameworkElementStatics_get_NameProperty] = (const void *)name_identifier;
	framework_statics[IFrameworkElementStatics_get_DataContextProperty] = (const void *)data_context_identifier;
	framework_statics[IFrameworkElementStatics_get_StyleProperty] = (const void *)style_identifier;
	framework_statics[IFrameworkElementStatics_get_FlowDirectionProperty] = (const void *)flow_identifier;
	framework_factory[IFrameworkElementFactory_CreateInstance] = (const void *)framework_create;

	element_tables[0] = element_inner_table.slots;
	element_tables[FACE_DEPENDENCY] = dependency + 1;
	element_tables[FACE_UI] = ui;
	element_tables[FACE_UI_OVERRIDES] = ui_overrides;
	element_tables[FACE_FRAMEWORK] = framework;
	element_tables[FACE_FRAMEWORK_OVERRIDES] = framework_overrides;
	ui_element_class = (struct object){{class_factory_table.slots, ui_statics}, &ui_element_class_kind, 1};
	framework_element_class = (struct object){{class_factory_table.slots, framework_factory, framework_statics}, &framework_class_kind, 1};
	return TRUE;
}

BOOL elements_start(void) { return register_properties() && make_tables(); }
