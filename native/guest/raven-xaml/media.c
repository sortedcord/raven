/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Media.Brush and SolidColorBrush, as their documentation and WinUI describe them.
 *
 * - Brush is a DependencyObject with Opacity (1 by default, as WinUI's CBrush keeps it), Transform and RelativeTransform (null). Apps
 *   do not make a Brush itself: its factory is not public.
 * - SolidColorBrush is a Brush with Color, a Windows.UI.Color that is 0 (transparent black) by default, as WinUI's CSolidColorBrush keeps
 *   it. It is made with no color or with one, and is not composable. Color is its content property, which markup sets from its text.
 * - FontFamily names a family of fonts by its Source, the name it is made with; it is not a DependencyObject, may be composed, as apps
 *   derive from it, and is agile, as its metadata marks it.
 * - Nothing is drawn with a brush or a font yet: they hold the values markup and apps give them. */
#include "xaml.h"
#include "xaml_tables.h"

enum { FACE_BRUSH = FACE_DEPENDENCY + 1, FACE_SOLID, BRUSH_FACES };

struct color {
	BYTE a, r, g, b;
};

static IUnknown *opacity_property, *transform_property, *relative_transform_property, *color_property;
static const void **brush_table, **solid_table;

DOUBLE_PROPERTY(opacity, opacity_property)
OBJECT_PROPERTY(transform, transform_property)
OBJECT_PROPERTY(relative_transform, relative_transform_property)
IDENTIFIER(opacity_identifier, opacity_property)
IDENTIFIER(transform_identifier, transform_property)
IDENTIFIER(relative_transform_identifier, relative_transform_property)
IDENTIFIER(color_identifier, color_property)

static HRESULT WINAPI get_color(void *iface, struct color *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, color_property, &value);
	if (SUCCEEDED(result))
		result = unbox_struct(value, &iid_IReference_Color, out);
	release(value);
	return result;
}

/* A Color is passed by value: four bytes, one 32-bit word for a 32-bit caller. */
static HRESULT WINAPI put_color(void *iface, struct color color)
{
	IInspectable *value = NULL;
	HRESULT result = box_struct(&iid_IReference_Color, &color, sizeof color, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, color_property, value);
	release(value);
	return result;
}

static void destroy_brush(struct object *base) { dependency_close((struct dependency_object *)base); }

static const struct face_iid solid_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IBrush, FACE_BRUSH},
	{&iid_ISolidColorBrush, FACE_SOLID}, {NULL, 0}};
static const struct kind solid_kind = {"SolidColorBrush", L"Windows.UI.Xaml.Media.SolidColorBrush", solid_iids, destroy_brush};

static HRESULT make_solid(const struct color *color, void **out)
{
	const void *const *tables[] = {element_tables[0], element_tables[FACE_DEPENDENCY], brush_table, solid_table};
	if (!out)
		return E_POINTER;
	*out = NULL;
	struct dependency_object *self = make(sizeof *self, &solid_kind, tables, BRUSH_FACES);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = dependency_open(self);
	if (SUCCEEDED(result) && color)
		result = put_color(face_of(&self->base.base, FACE_SOLID), *color);
	if (FAILED(result)) {
		release(face_of(&self->base.base, 0));
		return result;
	}
	return composable_hand_out(&self->base, NULL, NULL, out, FACE_SOLID);
}

static HRESULT WINAPI solid_activate(void *iface, IInspectable **out) { return make_solid(NULL, (void **)out); }
static HRESULT WINAPI solid_with_color(void *iface, struct color color, void **out) { return make_solid(&color, out); }

HRESULT brush_of_color(UINT32 argb, IInspectable **out)
{
	struct color color = {argb >> 24, argb >> 16, argb >> 8, argb};
	IUnknown *solid = NULL;
	HRESULT result = make_solid(&color, (void **)&solid);
	*out = NULL;
	if (SUCCEEDED(result))
		result = solid->lpVtbl->QueryInterface(solid, &iid_IBrush, (void **)out);
	release(solid);
	return result;
}

/* FontFamily */
struct font_family {
	struct composable base;
	HSTRING source;
};

static HRESULT WINAPI font_source(void *iface, HSTRING *out)
{
	if (!out)
		return E_POINTER;
	return WindowsDuplicateString(((struct font_family *)owner(iface))->source, out);
}

static void destroy_font_family(struct object *base) { WindowsDeleteString(((struct font_family *)base)->source); }

TABLE(font_inner_table, 0, COMPOSED_INNER);
TABLE(font_table, 1, COMPOSED, (const void *)font_source);
static const struct face_iid font_iids[] = {{&iid_IFontFamily, 1}, {NULL, 0}};
static const struct kind font_kind = {"FontFamily", L"Windows.UI.Xaml.Media.FontFamily", font_iids, destroy_font_family};

static HRESULT WINAPI font_create(void *iface, HSTRING name, IInspectable *outer, IInspectable **inner, void **out)
{
	static const void *const *const tables[] = {font_inner_table.slots, font_table.slots};
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	struct font_family *self = make(sizeof *self, &font_kind, tables, 2);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = WindowsDuplicateString(name, &self->source);
	if (FAILED(result)) {
		release(face_of(&self->base.base, 0));
		return result;
	}
	return composable_hand_out(&self->base, outer, inner, out, 1);
}

HRESULT font_family_named(const WCHAR *name, IInspectable **out)
{
	HSTRING text = NULL;
	HRESULT result = WindowsCreateString(name, (UINT32)lstrlenW(name), &text);
	if (SUCCEEDED(result))
		result = font_create(NULL, text, NULL, NULL, (void **)out);
	WindowsDeleteString(text);
	return result;
}

struct object brush_class, solid_color_brush_class, font_family_class;
static const struct face_iid brush_class_iids[] = {{&iid_factory, 0}, {&iid_IBrushStatics, 1}, {NULL, 0}};
static const struct kind brush_class_kind = {"Brush", L"Windows.UI.Xaml.Media.Brush", brush_class_iids, NULL};
static const struct face_iid solid_class_iids[] = {{&iid_factory, 0}, {&iid_ISolidColorBrushFactory, 1}, {&iid_ISolidColorBrushStatics, 2},
	{NULL, 0}};
static const struct kind solid_class_kind = {"SolidColorBrush", L"Windows.UI.Xaml.Media.SolidColorBrush", solid_class_iids, NULL};
TABLE(brush_factory_table, 0, FACTORY);
TABLE(font_factory_table, 0, FACTORY);
TABLE(font_creation_table, 1, INSPECTABLE, (const void *)font_create);
static const struct face_iid font_class_iids[] = {{&iid_factory, 0}, {&iid_IFontFamilyFactory, 1}, {NULL, 0}};
static const struct kind font_class_kind = {"FontFamily", L"Windows.UI.Xaml.Media.FontFamily", font_class_iids, NULL};
TABLE(solid_activation_table, 0, INSPECTABLE, (const void *)solid_activate);

BOOL media_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	static const WCHAR brush[] = L"Windows.UI.Xaml.Media.Brush", solid[] = L"Windows.UI.Xaml.Media.SolidColorBrush";
	static const struct color transparent;
	IInspectable *one = NULL, *no_color = NULL;
	box_double(1, &one);
	box_struct(&iid_IReference_Color, &transparent, sizeof transparent, &no_color);
	opacity_property = property_builtin(L"Opacity", L"Double", 0, brush, one, FALSE);
	transform_property = property_builtin(L"Transform", L"Windows.UI.Xaml.Media.Transform", 1, brush, NULL, FALSE);
	relative_transform_property = property_builtin(L"RelativeTransform", L"Windows.UI.Xaml.Media.Transform", 1, brush, NULL, FALSE);
	color_property = property_builtin(L"Color", L"Windows.UI.Color", 1, solid, no_color, FALSE);
	brush_table = table_make(FACE_BRUSH, IBrush_stubs, IBrush_methods, composed_inspectable);
	solid_table = table_make(FACE_SOLID, ISolidColorBrush_stubs, ISolidColorBrush_methods, composed_inspectable);
	const void **brush_statics = table_make(1, IBrushStatics_stubs, IBrushStatics_methods, inspectable_methods);
	const void **solid_factory = table_make(1, ISolidColorBrushFactory_stubs, ISolidColorBrushFactory_methods, inspectable_methods);
	const void **solid_statics = table_make(2, ISolidColorBrushStatics_stubs, ISolidColorBrushStatics_methods, inspectable_methods);
	if (!opacity_property || !transform_property || !relative_transform_property || !color_property || !brush_table || !solid_table ||
		!brush_statics || !solid_factory || !solid_statics)
		return FALSE;
	brush_table[IBrush_get_Opacity] = (const void *)get_opacity;
	brush_table[IBrush_put_Opacity] = (const void *)put_opacity;
	brush_table[IBrush_get_Transform] = (const void *)get_transform;
	brush_table[IBrush_put_Transform] = (const void *)put_transform;
	brush_table[IBrush_get_RelativeTransform] = (const void *)get_relative_transform;
	brush_table[IBrush_put_RelativeTransform] = (const void *)put_relative_transform;
	solid_table[ISolidColorBrush_get_Color] = (const void *)get_color;
	solid_table[ISolidColorBrush_put_Color] = (const void *)put_color;
	brush_statics[IBrushStatics_get_OpacityProperty] = (const void *)opacity_identifier;
	brush_statics[IBrushStatics_get_TransformProperty] = (const void *)transform_identifier;
	brush_statics[IBrushStatics_get_RelativeTransformProperty] = (const void *)relative_transform_identifier;
	solid_factory[ISolidColorBrushFactory_CreateInstanceWithColor] = (const void *)solid_with_color;
	solid_statics[ISolidColorBrushStatics_get_ColorProperty] = (const void *)color_identifier;
	brush_class = (struct object){{brush_factory_table.slots, brush_statics}, &brush_class_kind, 1};
	font_family_class = (struct object){{font_factory_table.slots, font_creation_table.slots}, &font_class_kind, 1};
	solid_color_brush_class = (struct object){{solid_activation_table.slots, solid_factory, solid_statics}, &solid_class_kind, 1};
	return TRUE;
}
