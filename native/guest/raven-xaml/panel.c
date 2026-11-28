/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Controls.Panel and Grid, as their documentation describes them.
 *
 * - A panel's Children is an IVector<UIElement> that makes each element it holds the panel's child: an element is refused (E_INVALIDARG)
 *   when it is not an element, or when it is already the child of an element, and becomes no one's child once taken out. The views and
 *   iterators it hands out are snapshots (raven-winrt). The collection does not keep the panel: once the panel goes, it holds nothing.
 * - Background is a dependency property, unset by default; a panel is not an items host.
 * - Grid's attached properties Row, Column, RowSpan and ColumnSpan default to 0, 0, 1 and 1; GetRow, SetRow and the others read and set
 *   them on an element. A grid has no row or column definitions yet, and nothing is laid out. */
#include "xaml.h"
#include "xaml_tables.h"
#include "../raven-winrt/winrt.h"

enum { FACE_PANEL = FACE_ELEMENT_FIRST_OWN, FACE_GRID };

static IUnknown *background_property, *items_host_property, *row_property, *column_property, *row_span_property, *column_span_property;
static const void **panel_table, **grid_table, **children_table, **children_iterable_table;

static const struct winrt_items_kind element_list = {&iid_IVectorView_UIElement, &iid_IIterable_UIElement, &iid_IIterator_UIElement, FALSE,
	&iid_IVector_UIElement};

/* Panel.Children */
struct children {
	struct object base;
	struct element *panel;
	IUnknown **items;
	UINT32 count, capacity;
};

static struct children *children_of(void *iface) { return (struct children *)owner(iface); }

static void destroy_children(struct object *base)
{
	struct children *self = (struct children *)base;
	for (UINT32 index = 0; index < self->count; ++index) {
		struct element *child = element_from(self->items[index]);
		if (child && self->panel)
			element_orphan(self->panel, child);
		release(self->items[index]);
	}
	FREE(self->items);
}

/* The collection, when its panel is there and it is called on the panel's thread. */
static HRESULT usable(struct children *self)
{
	if (!self->panel)
		return RPC_E_DISCONNECTED;
	return GetCurrentThreadId() == self->panel->base.thread ? S_OK : RPC_E_WRONG_THREAD;
}

/* An element that may become the panel's child, other than the one at the place it is to take. */
static HRESULT adoptable(struct children *self, IUnknown *value, const IUnknown *replaced, struct element **child)
{
	*child = element_from(value);
	if (!*child || *child == self->panel)
		return E_INVALIDARG;
	if ((*child)->parent && !(replaced && element_from((IUnknown *)replaced) == *child))
		return E_INVALIDARG;
	return S_OK;
}

static void let_go(struct children *self, IUnknown *item)
{
	struct element *child = element_from(item);
	if (child)
		element_orphan(self->panel, child);
	release(item);
}

void panel_each_child(IUnknown *children, void (*visit)(struct element *child, void *context), void *context)
{
	struct children *self = children_of(children);
	for (UINT32 index = 0; index < self->count; ++index) {
		struct element *child = element_from(self->items[index]);
		if (child && child->parent == self->panel)
			visit(child, context);
	}
}

static HRESULT WINAPI children_get(void *iface, UINT32 index, IUnknown **out)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (FAILED(result))
		return result;
	if (index >= self->count)
		return E_BOUNDS;
	reference(*out = self->items[index]);
	return S_OK;
}

static HRESULT WINAPI children_size(void *iface, UINT32 *out)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = SUCCEEDED(result) ? self->count : 0;
	return result;
}

static HRESULT WINAPI children_view(void *iface, void **out)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	return FAILED(result) ? result : winrt_items(&element_list, (IInspectable **)self->items, self->count, FALSE, out);
}

static HRESULT WINAPI children_first(void *iface, void **out)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	return FAILED(result) ? result : winrt_items(&element_list, (IInspectable **)self->items, self->count, TRUE, out);
}

static HRESULT WINAPI children_index(void *iface, IUnknown *value, UINT32 *index, boolean *found)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (!index || !found)
		return E_POINTER;
	*index = 0;
	*found = FALSE;
	if (FAILED(result))
		return result;
	struct element *wanted = element_from(value);
	for (UINT32 place = 0; wanted && place < self->count; ++place)
		if (element_from(self->items[place]) == wanted) {
			*index = place;
			*found = TRUE;
			break;
		}
	return S_OK;
}

static HRESULT WINAPI children_set(void *iface, UINT32 index, IUnknown *value)
{
	struct children *self = children_of(iface);
	struct element *child;
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	if (index >= self->count)
		return E_BOUNDS;
	if (FAILED(result = adoptable(self, value, self->items[index], &child)))
		return result;
	IUnknown *old = self->items[index];
	reference(self->items[index] = value);
	/* An element put back in its own place stays in the tree. */
	if (element_from(old) == child) {
		release(old);
		return S_OK;
	}
	let_go(self, old);
	element_adopt(self->panel, child);
	return S_OK;
}

static HRESULT WINAPI children_insert(void *iface, UINT32 index, IUnknown *value)
{
	struct children *self = children_of(iface);
	struct element *child;
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	if (index > self->count)
		return E_BOUNDS;
	if (FAILED(result = adoptable(self, value, NULL, &child)))
		return result;
	if (self->count == self->capacity) {
		const UINT32 capacity = self->capacity ? self->capacity * 2 : 4;
		IUnknown **grown = self->items ? HeapReAlloc(GetProcessHeap(), 0, self->items, capacity * sizeof *grown) : ALLOC(capacity * sizeof *grown);
		if (!grown)
			return E_OUTOFMEMORY;
		self->items = grown;
		self->capacity = capacity;
	}
	memmove(&self->items[index + 1], &self->items[index], (self->count - index) * sizeof *self->items);
	reference(self->items[index] = value);
	++self->count;
	element_adopt(self->panel, child);
	return S_OK;
}

static HRESULT WINAPI children_remove(void *iface, UINT32 index)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	if (index >= self->count)
		return E_BOUNDS;
	IUnknown *old = self->items[index];
	memmove(&self->items[index], &self->items[index + 1], (self->count - index - 1) * sizeof *self->items);
	--self->count;
	let_go(self, old);
	return S_OK;
}

static HRESULT WINAPI children_append(void *iface, IUnknown *value) { return children_insert(iface, children_of(iface)->count, value); }

static HRESULT WINAPI children_remove_end(void *iface)
{
	struct children *self = children_of(iface);
	return self->count ? children_remove(iface, self->count - 1) : E_BOUNDS;
}

static HRESULT WINAPI children_clear(void *iface)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	while (self->count)
		let_go(self, self->items[--self->count]);
	return S_OK;
}

static HRESULT WINAPI children_get_many(void *iface, UINT32 start, UINT32 capacity, IUnknown **items, UINT32 *actual)
{
	struct children *self = children_of(iface);
	HRESULT result = usable(self);
	if (!actual || (capacity && !items))
		return E_POINTER;
	*actual = 0;
	if (FAILED(result))
		return result;
	for (UINT32 place = start; place < self->count && *actual < capacity; ++place)
		reference(items[(*actual)++] = self->items[place]);
	return S_OK;
}

static HRESULT WINAPI children_replace(void *iface, UINT32 count, IUnknown **items)
{
	HRESULT result = children_clear(iface);
	for (UINT32 index = 0; SUCCEEDED(result) && index < count; ++index)
		result = children_append(iface, items[index]);
	return result;
}

static const struct face_iid children_iids[] = {{&iid_IVector_UIElement, 0}, {&iid_IIterable_UIElement, 1}, {NULL, 0}};
static const struct kind children_kind = {"UIElementCollection", L"Windows.UI.Xaml.Controls.UIElementCollection", children_iids,
	destroy_children};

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
		struct children *children = children_of(self->children);
		/* The children are no one's once their panel goes. */
		for (UINT32 index = 0; index < children->count; ++index) {
			struct element *child = element_from(children->items[index]);
			if (child)
				element_orphan(self, child);
		}
		children->panel = NULL;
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

/* A new panel of a kind, with its children collection. */
static HRESULT make_panel(const struct kind *kind, size_t faces, IInspectable *outer, IInspectable **inner, void **out, size_t face)
{
	static const void *const *children_tables[2];
	const void *const *tables[FACES];
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	for (size_t place = 0; place < FACE_ELEMENT_FIRST_OWN; ++place)
		tables[place] = element_tables[place];
	tables[FACE_PANEL] = panel_table;
	tables[FACE_GRID] = grid_table;
	children_tables[0] = children_table;
	children_tables[1] = children_iterable_table;
	struct element *self = make(sizeof *self, kind, tables, faces);
	struct children *children = self ? make(sizeof *children, &children_kind, children_tables, 2) : NULL;
	if (!children) {
		if (self)
			release(face_of(&self->base.base.base, 0));
		return E_OUTOFMEMORY;
	}
	children->panel = self;
	self->children = face_of(&children->base, 0);
	HRESULT result = element_open(self, outer, inner, out, face);
	if (FAILED(result))
		release(face_of(&self->base.base.base, 0));
	return result;
}

static HRESULT WINAPI panel_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_panel(&panel_kind, FACE_PANEL + 1, outer, inner, out, FACE_PANEL);
}

static HRESULT WINAPI grid_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_panel(&grid_kind, FACE_GRID + 1, outer, inner, out, FACE_GRID);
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

struct object panel_class, grid_class;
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
	children_table = table_make(0, IVector_UIElement_stubs, IVector_UIElement_methods, inspectable_methods);
	children_iterable_table = table_make(1, IIterable_UIElement_stubs, IIterable_UIElement_methods, inspectable_methods);
	const void **panel_factory = table_make(1, IPanelFactory_stubs, IPanelFactory_methods, inspectable_methods);
	const void **panel_statics = table_make(2, IPanelStatics_stubs, IPanelStatics_methods, inspectable_methods);
	const void **grid_factory = table_make(1, IGridFactory_stubs, IGridFactory_methods, inspectable_methods);
	const void **grid_statics = table_make(2, IGridStatics_stubs, IGridStatics_methods, inspectable_methods);
	if (!background_property || !items_host_property || !row_property || !column_property || !row_span_property || !column_span_property ||
		!panel_table || !grid_table || !children_table || !children_iterable_table || !panel_factory || !panel_statics || !grid_factory ||
		!grid_statics)
		return FALSE;
	panel_table[IPanel_get_Children] = (const void *)panel_children;
	panel_table[IPanel_get_Background] = (const void *)panel_background;
	panel_table[IPanel_put_Background] = (const void *)panel_set_background;
	panel_table[IPanel_get_IsItemsHost] = (const void *)panel_items_host;
	children_table[IVector_UIElement_GetAt] = (const void *)children_get;
	children_table[IVector_UIElement_get_Size] = (const void *)children_size;
	children_table[IVector_UIElement_GetView] = (const void *)children_view;
	children_table[IVector_UIElement_IndexOf] = (const void *)children_index;
	children_table[IVector_UIElement_SetAt] = (const void *)children_set;
	children_table[IVector_UIElement_InsertAt] = (const void *)children_insert;
	children_table[IVector_UIElement_RemoveAt] = (const void *)children_remove;
	children_table[IVector_UIElement_Append] = (const void *)children_append;
	children_table[IVector_UIElement_RemoveAtEnd] = (const void *)children_remove_end;
	children_table[IVector_UIElement_Clear] = (const void *)children_clear;
	children_table[IVector_UIElement_GetMany] = (const void *)children_get_many;
	children_table[IVector_UIElement_ReplaceAll] = (const void *)children_replace;
	children_iterable_table[IIterable_UIElement_First] = (const void *)children_first;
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
