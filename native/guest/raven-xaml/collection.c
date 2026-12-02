/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* XAML's collections of objects, IVector<T> with IIterable<T> for an interface type T, which tell their owner what comes and goes: a
 * panel's Children, a resource dictionary's MergedDictionaries.
 *
 * - The owner may refuse an item (accept), and hears of each item added and each item taken out, so that it can make it its child or
 *   let it go; an item put back in its own place stays where it is, and the owner hears of nothing.
 * - A collection is the owner's, on the owner's thread: called from another thread it answers RPC_E_WRONG_THREAD. It does not keep its
 *   owner, which lets it go before it goes (collection_detach): from then on it answers RPC_E_DISCONNECTED.
 * - Its views and iterators are snapshots (raven-winrt). */
#include "xaml.h"
#include "xaml_tables.h"
#include "../raven-winrt/winrt.h"

struct collection {
	struct object base;
	void *owner;
	DWORD thread;
	IUnknown **items;
	UINT32 count, capacity;
};

/* Every collection's IVector<T> and IIterable<T>, whose methods are the same for any interface type T. */
static const void **vector_table, **iterable_table;

static struct collection *collection_of(void *iface) { return (struct collection *)owner(iface); }
static const struct collection_kind *type_of(struct collection *self) { return (const struct collection_kind *)self->base.kind; }

/* Whether two interface pointers are of one object. */
static BOOL same_object(IUnknown *left, IUnknown *right)
{
	IUnknown *left_identity = NULL, *right_identity = NULL;
	if (!left || !right)
		return left == right;
	left->lpVtbl->QueryInterface(left, &iid_unknown, (void **)&left_identity);
	right->lpVtbl->QueryInterface(right, &iid_unknown, (void **)&right_identity);
	const BOOL found = left_identity && left_identity == right_identity;
	release(left_identity);
	release(right_identity);
	return found;
}

static HRESULT usable(struct collection *self)
{
	if (!self->owner)
		return RPC_E_DISCONNECTED;
	return GetCurrentThreadId() == self->thread ? S_OK : RPC_E_WRONG_THREAD;
}

static void let_go(struct collection *self, IUnknown *item)
{
	if (self->owner && type_of(self)->removed)
		type_of(self)->removed(self->owner, item);
	release(item);
}

static void taken(struct collection *self, IUnknown *item)
{
	if (type_of(self)->added)
		type_of(self)->added(self->owner, item);
}

void collection_destroy(struct object *base)
{
	struct collection *self = (struct collection *)base;
	while (self->count)
		let_go(self, self->items[--self->count]);
	FREE(self->items);
}

void collection_detach(IUnknown *collection)
{
	struct collection *self = collection_of(collection);
	for (UINT32 index = 0; self->owner && index < self->count; ++index)
		if (type_of(self)->removed)
			type_of(self)->removed(self->owner, self->items[index]);
	self->owner = NULL;
}

void collection_each(IUnknown *collection, void (*visit)(IUnknown *item, void *context), void *context)
{
	struct collection *self = collection_of(collection);
	for (UINT32 index = 0; index < self->count; ++index)
		visit(self->items[index], context);
}

static HRESULT WINAPI vector_get(void *iface, UINT32 index, IUnknown **out)
{
	struct collection *self = collection_of(iface);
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

static HRESULT WINAPI vector_size(void *iface, UINT32 *out)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = SUCCEEDED(result) ? self->count : 0;
	return result;
}

static HRESULT snapshot(void *iface, BOOL iterator, void **out)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	return FAILED(result) ? result : winrt_items(type_of(self)->items, (IInspectable **)self->items, self->count, iterator, out);
}

static HRESULT WINAPI vector_view(void *iface, void **out) { return snapshot(iface, FALSE, out); }
static HRESULT WINAPI iterable_first(void *iface, void **out) { return snapshot(iface, TRUE, out); }

static HRESULT WINAPI vector_index(void *iface, IUnknown *value, UINT32 *index, boolean *found)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (!index || !found)
		return E_POINTER;
	*index = 0;
	*found = FALSE;
	if (FAILED(result))
		return result;
	for (UINT32 place = 0; value && place < self->count; ++place)
		if (same_object(self->items[place], value)) {
			*index = place;
			*found = TRUE;
			break;
		}
	return S_OK;
}

static HRESULT WINAPI vector_set(void *iface, UINT32 index, IUnknown *value)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	if (index >= self->count)
		return E_BOUNDS;
	IUnknown *old = self->items[index];
	if (same_object(old, value)) {
		reference(self->items[index] = value);
		release(old);
		return S_OK;
	}
	if (type_of(self)->accept && FAILED(result = type_of(self)->accept(self->owner, value, old)))
		return result;
	reference(self->items[index] = value);
	let_go(self, old);
	taken(self, value);
	return S_OK;
}

static HRESULT WINAPI vector_insert(void *iface, UINT32 index, IUnknown *value)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	if (index > self->count)
		return E_BOUNDS;
	if (type_of(self)->accept && FAILED(result = type_of(self)->accept(self->owner, value, NULL)))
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
	taken(self, value);
	return S_OK;
}

static HRESULT WINAPI vector_remove(void *iface, UINT32 index)
{
	struct collection *self = collection_of(iface);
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

static HRESULT WINAPI vector_append(void *iface, IUnknown *value) { return vector_insert(iface, collection_of(iface)->count, value); }

static HRESULT WINAPI vector_remove_end(void *iface)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	return self->count ? vector_remove(iface, self->count - 1) : E_BOUNDS;
}

static HRESULT WINAPI vector_clear(void *iface)
{
	struct collection *self = collection_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	while (self->count)
		let_go(self, self->items[--self->count]);
	return S_OK;
}

static HRESULT WINAPI vector_get_many(void *iface, UINT32 start, UINT32 capacity, IUnknown **items, UINT32 *actual)
{
	struct collection *self = collection_of(iface);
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

static HRESULT WINAPI vector_replace(void *iface, UINT32 count, IUnknown **items)
{
	HRESULT result = vector_clear(iface);
	for (UINT32 index = 0; SUCCEEDED(result) && index < count; ++index)
		result = vector_append(iface, items[index]);
	return result;
}

HRESULT collection_make(const struct collection_kind *type, void *owner, DWORD thread, IUnknown **out)
{
	const void *const *tables[] = {vector_table, iterable_table, type->extra};
	struct collection *self = make(sizeof *self, &type->kind, tables, type->extra ? 3 : 2);
	*out = NULL;
	if (!self)
		return E_OUTOFMEMORY;
	self->owner = owner;
	self->thread = thread;
	*out = face_of(&self->base, 0);
	return S_OK;
}

void *collection_owner(void *iface) { return collection_of(iface)->owner; }

BOOL collections_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	vector_table = table_make(0, IVector_UIElement_stubs, IVector_UIElement_methods, inspectable_methods);
	iterable_table = table_make(1, IIterable_UIElement_stubs, IIterable_UIElement_methods, inspectable_methods);
	if (!vector_table || !iterable_table)
		return FALSE;
	vector_table[IVector_UIElement_GetAt] = (const void *)vector_get;
	vector_table[IVector_UIElement_get_Size] = (const void *)vector_size;
	vector_table[IVector_UIElement_GetView] = (const void *)vector_view;
	vector_table[IVector_UIElement_IndexOf] = (const void *)vector_index;
	vector_table[IVector_UIElement_SetAt] = (const void *)vector_set;
	vector_table[IVector_UIElement_InsertAt] = (const void *)vector_insert;
	vector_table[IVector_UIElement_RemoveAt] = (const void *)vector_remove;
	vector_table[IVector_UIElement_Append] = (const void *)vector_append;
	vector_table[IVector_UIElement_RemoveAtEnd] = (const void *)vector_remove_end;
	vector_table[IVector_UIElement_Clear] = (const void *)vector_clear;
	vector_table[IVector_UIElement_GetMany] = (const void *)vector_get_many;
	vector_table[IVector_UIElement_ReplaceAll] = (const void *)vector_replace;
	iterable_table[IIterable_UIElement_First] = (const void *)iterable_first;
	return TRUE;
}
