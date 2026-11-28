/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.UIElement and FrameworkElement, which every element derives from, as their documentation describes them.
 *
 * - Their properties are dependency properties of the documented types and defaults: Opacity 1, Visibility Visible, IsHitTestVisible true;
 *   Width and Height NaN (automatic), MinWidth and MinHeight 0, MaxWidth and MaxHeight infinite, the alignments Stretch, Margin 0, Name
 *   empty, and Tag, DataContext, Language and Style unset. Their identifiers are the statics of each class.
 * - Parent is the element an element is the child of, which a panel's Children sets; an element is the child of one element at most.
 * - Loaded, Unloaded, SizeChanged and LayoutUpdated keep their handlers and are not raised yet. Nothing is laid out or drawn yet: the sizes
 *   an element reports are 0, and the overrides of layout, which the app's classes may replace, measure nothing and arrange as given.
 * - Elements may be composed (composable.c), as an app's controls and pages derive from them. Every element has the faces of
 *   FACE_DEPENDENCY to FACE_FRAMEWORK_OVERRIDES at those places, so one table of each serves every element class; a class adds its own
 *   interfaces after them. */
#include "xaml.h"
#include "xaml_tables.h"

/* Windows.UI.Xaml.HorizontalAlignment and VerticalAlignment: Stretch; Visibility: Visible; FlowDirection: LeftToRight. */
#define ALIGNMENT_STRETCH 3
#define VISIBILITY_VISIBLE 0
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
static IUnknown *tag_property, *language_property, *actual_width_property, *actual_height_property, *width_property, *height_property;
static IUnknown *min_width_property, *max_width_property, *min_height_property, *max_height_property, *horizontal_property;
static IUnknown *vertical_property, *margin_property, *name_property, *data_context_property, *style_property, *flow_property;

const void *const *element_tables[FACE_ELEMENT_FIRST_OWN];

static struct element *element_of(void *iface) { return (struct element *)owner(iface); }

/* Typed access to an element's properties, through any of its faces. */
static HRESULT get_double(void *iface, IUnknown *property, DOUBLE *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_double(value, out);
	release(value);
	return result;
}

static HRESULT set_double(void *iface, IUnknown *property, DOUBLE number)
{
	IInspectable *value = NULL;
	HRESULT result = box_double(number, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

static HRESULT get_enum(void *iface, IUnknown *property, INT32 *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_enum(value, out);
	release(value);
	return result;
}

static HRESULT set_enum(void *iface, IUnknown *property, INT32 number)
{
	IInspectable *value = NULL;
	HRESULT result = box_int32(number, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

static HRESULT get_flag(void *iface, IUnknown *property, boolean *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_boolean(value, out);
	release(value);
	return result;
}

static HRESULT set_flag(void *iface, IUnknown *property, boolean flag)
{
	IInspectable *value = NULL;
	HRESULT result = box_boolean(flag, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

static HRESULT get_text(void *iface, IUnknown *property, HSTRING *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	*out = NULL;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_string(value, out);
	release(value);
	return result;
}

static HRESULT set_text(void *iface, IUnknown *property, HSTRING text)
{
	IInspectable *value = NULL;
	HRESULT result = box_string(text, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

static HRESULT get_object(void *iface, IUnknown *property, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	return dependency_get(iface, property, out);
}

static HRESULT set_object(void *iface, IUnknown *property, IInspectable *value) { return dependency_set(iface, property, value); }

#define DOUBLE_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, DOUBLE *out) { return get_double(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, DOUBLE value) { return set_double(iface, property, value); }
#define ENUM_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, INT32 *out) { return get_enum(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, INT32 value) { return set_enum(iface, property, value); }
#define FLAG_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, boolean *out) { return get_flag(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, boolean value) { return set_flag(iface, property, value); }
#define TEXT_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, HSTRING *out) { return get_text(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, HSTRING value) { return set_text(iface, property, value); }
#define OBJECT_PROPERTY(name, property) \
	static HRESULT WINAPI get_##name(void *iface, IInspectable **out) { return get_object(iface, property, out); } \
	static HRESULT WINAPI put_##name(void *iface, IInspectable *value) { return set_object(iface, property, value); }
#define IDENTIFIER(name, property) \
	static HRESULT WINAPI name(void *iface, IUnknown **out) \
	{ \
		if (!out) \
			return E_POINTER; \
		reference(*out = property); \
		return S_OK; \
	}

/* UIElement */
DOUBLE_PROPERTY(opacity, opacity_property)
ENUM_PROPERTY(visibility, visibility_property)
FLAG_PROPERTY(hit_test, hit_test_property)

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

static HRESULT WINAPI get_actual_width(void *iface, DOUBLE *out) { return get_double(iface, actual_width_property, out); }
static HRESULT WINAPI get_actual_height(void *iface, DOUBLE *out) { return get_double(iface, actual_height_property, out); }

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

/* Loaded, Unloaded, SizeChanged and LayoutUpdated: their handlers are kept. */
enum { EVENT_LOADED, EVENT_UNLOADED, EVENT_SIZE_CHANGED, EVENT_LAYOUT_UPDATED, ELEMENT_EVENTS };

struct element_events {
	struct handlers lists[ELEMENT_EVENTS];
};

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
EVENT(loaded, EVENT_LOADED)
EVENT(unloaded, EVENT_UNLOADED)
EVENT(size_changed, EVENT_SIZE_CHANGED)
EVENT(layout_updated, EVENT_LAYOUT_UPDATED)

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

HRESULT element_open(struct element *self, IInspectable *outer, IInspectable **inner, void **instance, size_t face)
{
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
	return opacity_property && visibility_property && hit_test_property && tag_property && language_property && actual_width_property &&
		actual_height_property && width_property && height_property && min_width_property && max_width_property && min_height_property &&
		max_height_property && horizontal_property && vertical_property && margin_property && name_property && data_context_property &&
		style_property && flow_property;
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
	framework[IFrameworkElement_get_Name] = (const void *)get_name;
	framework[IFrameworkElement_put_Name] = (const void *)put_name;
	framework[IFrameworkElement_get_DataContext] = (const void *)get_data_context;
	framework[IFrameworkElement_put_DataContext] = (const void *)put_data_context;
	framework[IFrameworkElement_get_Style] = (const void *)get_style;
	framework[IFrameworkElement_put_Style] = (const void *)put_style;
	framework[IFrameworkElement_get_Parent] = (const void *)get_parent;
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
