/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Controls.Panel, Grid and SwapChainBackgroundPanel, as their documentation describes them.
 *
 * - A panel's Children is an IVector<UIElement> that makes each element it holds the panel's child: an element is refused (E_INVALIDARG)
 *   when it is not an element, or when it is already the child of an element, and becomes no one's child once taken out. The views and
 *   iterators it hands out are snapshots (raven-winrt). The collection (collection.c) does not keep the panel: once the panel goes, it
 *   serves no one.
 * - Background is a dependency property, unset by default; a panel is not an items host.
 * - Grid's attached properties Row, Column, RowSpan and ColumnSpan default to 0, 0, 1 and 1; GetRow, SetRow and the others read and set
 *   them on an element. A grid has no row or column definitions yet, and nothing is laid out.
 * - A SwapChainBackgroundPanel is a Grid that shows the swap chain its ISwapChainBackgroundPanelNative.SetSwapChain is given over its
 *   window (present.c), as the documentation of DirectX and XAML interop describes it: one swap chain per window, behind the rest, filling
 *   the client area whatever the layout. SetSwapChain is called on the panel's UI thread (RPC_E_WRONG_THREAD otherwise); a null swap chain
 *   stops showing one. The panel may be composed. */
#include "xaml.h"
#include "xaml_tables.h"
#include "../raven-winrt/winrt.h"
#include "present.h"

enum { FACE_PANEL = FACE_ELEMENT_FIRST_OWN, FACE_GRID, FACE_SWAP_CHAIN_PANEL, FACE_SWAP_CHAIN_NATIVE };

/* ISwapChainBackgroundPanelNative of windows.ui.xaml.media.dxinterop.h. */
static const IID iid_swap_chain_native = {0x43bebd4e, 0xadd5, 0x4035, {0x8f, 0x85, 0x56, 0x08, 0xd0, 0x8e, 0x9d, 0xc9}};

struct swap_chain_panel {
	struct element base;
	IUnknown *swap_chain;
};

static IUnknown *background_property, *items_host_property, *row_property, *column_property, *row_span_property, *column_span_property;
static const void **panel_table, **grid_table, **swap_chain_panel_table;

static const struct winrt_items_kind element_list = {&iid_IVectorView_UIElement, &iid_IIterable_UIElement, &iid_IIterator_UIElement, FALSE,
	&iid_IVector_UIElement};

/* Panel.Children: each element in it is the panel's child. */
static HRESULT accept_child(void *owner, IUnknown *value, IUnknown *replaced)
{
	struct element *panel = owner, *child = element_from(value);
	return !child || child->parent ? E_INVALIDARG : names_can_attach(panel, child, element_from(replaced));
}

static void child_added(void *owner, IUnknown *item) { element_adopt(owner, element_from(item)); }

static void child_removed(void *owner, IUnknown *item)
{
	struct element *child = element_from(item);
	if (child)
		element_orphan(owner, child);
}

static const struct face_iid children_iids[] = {{&iid_IVector_UIElement, 0}, {&iid_IIterable_UIElement, 1}, {NULL, 0}};
static const struct collection_kind children_kind = {
	{"UIElementCollection", L"Windows.UI.Xaml.Controls.UIElementCollection", children_iids, collection_destroy}, &element_list,
	accept_child, child_added, child_removed};

struct visit {
	void (*visit)(struct element *child, void *context);
	void *context;
};

static void visit_child(IUnknown *item, void *context)
{
	struct visit *visit = context;
	visit->visit(element_from(item), visit->context);
}

void panel_each_child(IUnknown *children, void (*visit)(struct element *child, void *context), void *context)
{
	struct visit each = {visit, context};
	collection_each(children, visit_child, &each);
}

/* Panel */
static struct element *panel_of(void *iface) { return (struct element *)owner(iface); }

static HRESULT WINAPI panel_children(void *iface, IUnknown **out)
{
	struct element *self = panel_of(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (GetCurrentThreadId() != self->base.thread)
		return RPC_E_WRONG_THREAD;
	reference(*out = self->children);
	return S_OK;
}

static HRESULT WINAPI panel_background(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	return dependency_get(iface, background_property, out);
}

static HRESULT WINAPI panel_set_background(void *iface, IInspectable *value) { return dependency_set(iface, background_property, value); }
static HRESULT WINAPI panel_items_host(void *iface, boolean *out) { return answer_flag(out, FALSE); }

static void destroy_panel(struct object *base)
{
	struct element *self = (struct element *)base;
	if (self->children) {
		/* The children are no one's once their panel goes. */
		collection_detach(self->children);
		release(self->children);
	}
	element_close(self);
}

static const struct face_iid panel_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI},
	{&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, {&iid_IFrameworkElement, FACE_FRAMEWORK},
	{&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {&iid_IPanel, FACE_PANEL}, {NULL, 0}};
static const struct kind panel_kind = {"Panel", L"Windows.UI.Xaml.Controls.Panel", panel_iids, destroy_panel};
static const struct face_iid grid_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI},
	{&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, {&iid_IFrameworkElement, FACE_FRAMEWORK},
	{&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {&iid_IPanel, FACE_PANEL}, {&iid_IGrid, FACE_GRID}, {NULL, 0}};
static const struct kind grid_kind = {"Grid", L"Windows.UI.Xaml.Controls.Grid", grid_iids, destroy_panel};

static void destroy_swap_chain_panel(struct object *base)
{
	struct swap_chain_panel *self = (struct swap_chain_panel *)base;
	if (self->swap_chain) {
		HWND window = window_handle();
		if (window)
			present_swap_chain(window, NULL);
		release(self->swap_chain);
	}
	destroy_panel(base);
}

static const struct face_iid swap_chain_panel_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI},
	{&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, {&iid_IFrameworkElement, FACE_FRAMEWORK},
	{&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {&iid_IPanel, FACE_PANEL}, {&iid_IGrid, FACE_GRID},
	{&iid_ISwapChainBackgroundPanel, FACE_SWAP_CHAIN_PANEL}, {&iid_swap_chain_native, FACE_SWAP_CHAIN_NATIVE}, {NULL, 0}};
static const struct kind swap_chain_panel_kind = {"SwapChainBackgroundPanel", L"Windows.UI.Xaml.Controls.SwapChainBackgroundPanel",
	swap_chain_panel_iids, destroy_swap_chain_panel};

static HRESULT WINAPI set_swap_chain(void *iface, IUnknown *swap_chain)
{
	struct swap_chain_panel *self = (struct swap_chain_panel *)owner(iface);
	if (GetCurrentThreadId() != self->base.base.thread)
		return RPC_E_WRONG_THREAD;
	HWND window = window_handle();
	HRESULT result = window ? present_swap_chain(window, swap_chain) : E_UNEXPECTED;
	if (FAILED(result))
		return result;
	reference(swap_chain);
	release(self->swap_chain);
	self->swap_chain = swap_chain;
	return S_OK;
}

static const void *const swap_chain_native_table[] = {(const void *)(size_t)FACE_SWAP_CHAIN_NATIVE, (const void *)composable_query,
	(const void *)composable_reference, (const void *)composable_release, (const void *)set_swap_chain};

/* A new panel of a kind, with its children collection. */
static HRESULT make_panel(const struct kind *kind, size_t size, size_t faces, IInspectable *outer, IInspectable **inner, void **out,
	size_t face)
{
	const void *const *tables[FACES];
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	for (size_t place = 0; place < FACE_ELEMENT_FIRST_OWN; ++place)
		tables[place] = element_tables[place];
	tables[FACE_PANEL] = panel_table;
	tables[FACE_GRID] = grid_table;
	tables[FACE_SWAP_CHAIN_PANEL] = swap_chain_panel_table;
	tables[FACE_SWAP_CHAIN_NATIVE] = swap_chain_native_table + 1;
	struct element *self = make(size, kind, tables, faces);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = collection_make(&children_kind, self, GetCurrentThreadId(), &self->children);
	if (SUCCEEDED(result))
		result = element_open(self, outer, inner, out, face);
	if (FAILED(result))
		release(face_of(&self->base.base.base, 0));
	return result;
}

static HRESULT WINAPI panel_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_panel(&panel_kind, sizeof(struct element), FACE_PANEL + 1, outer, inner, out, FACE_PANEL);
}

static HRESULT WINAPI grid_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_panel(&grid_kind, sizeof(struct element), FACE_GRID + 1, outer, inner, out, FACE_GRID);
}

static HRESULT WINAPI swap_chain_panel_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_panel(&swap_chain_panel_kind, sizeof(struct swap_chain_panel), FACE_SWAP_CHAIN_NATIVE + 1, outer, inner, out,
		FACE_SWAP_CHAIN_PANEL);
}

static HRESULT WINAPI swap_chain_panel_activate(void *iface, IInspectable **out)
{
	return swap_chain_panel_create(iface, NULL, NULL, (void **)out);
}

static HRESULT WINAPI grid_activate(void *iface, IInspectable **out) { return grid_create(iface, NULL, NULL, (void **)out); }

/* Grid's attached properties, through the element they are read from or set on. */
static HRESULT attached_get(IUnknown *target, IUnknown *property, INT32 *out)
{
	struct element *element = element_from(target);
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	if (!element)
		return E_INVALIDARG;
	HRESULT result = dependency_get(face_of(&element->base.base.base, FACE_DEPENDENCY), property, &value);
	if (SUCCEEDED(result))
		result = unbox_enum(value, out);
	release(value);
	return result;
}

static HRESULT attached_set(IUnknown *target, IUnknown *property, INT32 number)
{
	struct element *element = element_from(target);
	IInspectable *value = NULL;
	if (!element)
		return E_INVALIDARG;
	HRESULT result = box_int32(number, &value);
	if (SUCCEEDED(result))
		result = dependency_set(face_of(&element->base.base.base, FACE_DEPENDENCY), property, value);
	release(value);
	return result;
}

#define ATTACHED(name, property) \
	static HRESULT WINAPI name##_identifier(void *iface, IUnknown **out) \
	{ \
		if (!out) \
			return E_POINTER; \
		reference(*out = property); \
		return S_OK; \
	} \
	static HRESULT WINAPI get_##name(void *iface, IUnknown *target, INT32 *out) { return attached_get(target, property, out); } \
	static HRESULT WINAPI set_##name(void *iface, IUnknown *target, INT32 value) { return attached_set(target, property, value); }
ATTACHED(row, row_property)
ATTACHED(column, column_property)
ATTACHED(row_span, row_span_property)
ATTACHED(column_span, column_span_property)

static HRESULT WINAPI background_identifier(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = background_property);
	return S_OK;
}

static HRESULT WINAPI items_host_identifier(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = items_host_property);
	return S_OK;
}

struct object panel_class, grid_class, swap_chain_panel_class;
static const struct face_iid swap_chain_panel_class_iids[] = {{&iid_factory, 0}, {&iid_ISwapChainBackgroundPanelFactory, 1}, {NULL, 0}};
static const struct kind swap_chain_panel_class_kind = {"SwapChainBackgroundPanel", L"Windows.UI.Xaml.Controls.SwapChainBackgroundPanel",
	swap_chain_panel_class_iids, NULL};
TABLE(swap_chain_panel_factory_table, 0, INSPECTABLE, (const void *)swap_chain_panel_activate);
static const struct face_iid panel_class_iids[] = {{&iid_factory, 0}, {&iid_IPanelFactory, 1}, {&iid_IPanelStatics, 2}, {NULL, 0}};
static const struct kind panel_class_kind = {"Panel", L"Windows.UI.Xaml.Controls.Panel", panel_class_iids, NULL};
static const struct face_iid grid_class_iids[] = {{&iid_factory, 0}, {&iid_IGridFactory, 1}, {&iid_IGridStatics, 2}, {NULL, 0}};
static const struct kind grid_class_kind = {"Grid", L"Windows.UI.Xaml.Controls.Grid", grid_class_iids, NULL};
TABLE(panel_factory_table, 0, FACTORY);
TABLE(grid_factory_table, 0, INSPECTABLE, (const void *)grid_activate);

static IInspectable *number(INT32 value)
{
	IInspectable *boxed = NULL;
	box_int32(value, &boxed);
	return boxed;
}

BOOL panels_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	static const WCHAR panel[] = L"Windows.UI.Xaml.Controls.Panel", grid[] = L"Windows.UI.Xaml.Controls.Grid";
	IInspectable *no = NULL;
	box_boolean(FALSE, &no);
	background_property = property_builtin(L"Background", L"Windows.UI.Xaml.Media.Brush", 1, panel, NULL, FALSE);
	items_host_property = property_builtin(L"IsItemsHost", L"Boolean", 0, panel, no, FALSE);
	row_property = property_builtin(L"Row", L"Int32", 0, grid, number(0), TRUE);
	column_property = property_builtin(L"Column", L"Int32", 0, grid, number(0), TRUE);
	row_span_property = property_builtin(L"RowSpan", L"Int32", 0, grid, number(1), TRUE);
	column_span_property = property_builtin(L"ColumnSpan", L"Int32", 0, grid, number(1), TRUE);
	panel_table = table_make(FACE_PANEL, IPanel_stubs, IPanel_methods, composed_inspectable);
	grid_table = table_make(FACE_GRID, IGrid_stubs, IGrid_methods, composed_inspectable);
	swap_chain_panel_table = table_make(FACE_SWAP_CHAIN_PANEL, ISwapChainBackgroundPanel_stubs, ISwapChainBackgroundPanel_methods,
		composed_inspectable);
	const void **swap_chain_panel_factory = table_make(1, ISwapChainBackgroundPanelFactory_stubs, ISwapChainBackgroundPanelFactory_methods,
		inspectable_methods);
	if (!swap_chain_panel_table || !swap_chain_panel_factory)
		return FALSE;
	swap_chain_panel_factory[ISwapChainBackgroundPanelFactory_CreateInstance] = (const void *)swap_chain_panel_create;
	swap_chain_panel_class = (struct object){{swap_chain_panel_factory_table.slots, swap_chain_panel_factory}, &swap_chain_panel_class_kind, 1};
	const void **panel_factory = table_make(1, IPanelFactory_stubs, IPanelFactory_methods, inspectable_methods);
	const void **panel_statics = table_make(2, IPanelStatics_stubs, IPanelStatics_methods, inspectable_methods);
	const void **grid_factory = table_make(1, IGridFactory_stubs, IGridFactory_methods, inspectable_methods);
	const void **grid_statics = table_make(2, IGridStatics_stubs, IGridStatics_methods, inspectable_methods);
	if (!background_property || !items_host_property || !row_property || !column_property || !row_span_property || !column_span_property ||
		!panel_table || !grid_table || !panel_factory || !panel_statics || !grid_factory ||
		!grid_statics)
		return FALSE;
	panel_table[IPanel_get_Children] = (const void *)panel_children;
	panel_table[IPanel_get_Background] = (const void *)panel_background;
	panel_table[IPanel_put_Background] = (const void *)panel_set_background;
	panel_table[IPanel_get_IsItemsHost] = (const void *)panel_items_host;
	panel_factory[IPanelFactory_CreateInstance] = (const void *)panel_create;
	panel_statics[IPanelStatics_get_BackgroundProperty] = (const void *)background_identifier;
	panel_statics[IPanelStatics_get_IsItemsHostProperty] = (const void *)items_host_identifier;
	grid_factory[IGridFactory_CreateInstance] = (const void *)grid_create;
	grid_statics[IGridStatics_get_RowProperty] = (const void *)row_identifier;
	grid_statics[IGridStatics_GetRow] = (const void *)get_row;
	grid_statics[IGridStatics_SetRow] = (const void *)set_row;
	grid_statics[IGridStatics_get_ColumnProperty] = (const void *)column_identifier;
	grid_statics[IGridStatics_GetColumn] = (const void *)get_column;
	grid_statics[IGridStatics_SetColumn] = (const void *)set_column;
	grid_statics[IGridStatics_get_RowSpanProperty] = (const void *)row_span_identifier;
	grid_statics[IGridStatics_GetRowSpan] = (const void *)get_row_span;
	grid_statics[IGridStatics_SetRowSpan] = (const void *)set_row_span;
	grid_statics[IGridStatics_get_ColumnSpanProperty] = (const void *)column_span_identifier;
	grid_statics[IGridStatics_GetColumnSpan] = (const void *)get_column_span;
	grid_statics[IGridStatics_SetColumnSpan] = (const void *)set_column_span;
	panel_class = (struct object){{panel_factory_table.slots, panel_factory, panel_statics}, &panel_class_kind, 1};
	grid_class = (struct object){{grid_factory_table.slots, grid_factory, grid_statics}, &grid_class_kind, 1};
	return TRUE;
}
