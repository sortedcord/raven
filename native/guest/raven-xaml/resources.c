/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.ResourceDictionary, which FrameworkElement.Resources and Application.Resources hold, as its documentation and WinUI's
 * ResourceDictionary describe it.
 *
 * - It is an IMap<Object, Object> whose keys are strings, or types (an IReference<TypeName>, the implicit key of a style), told apart:
 *   a key that is neither is refused with the error of reading it as a string, and an empty one with E_INVALIDARG. A key is handed back
 *   as it was given. A value may be null.
 * - Lookup and HasKey see the dictionary's own entries, then its merged dictionaries from the last to the first, each in the same way,
 *   then its theme dictionary of the app's theme ("Light" or "Dark", else "Default"). Lookup of a key found nowhere fails with E_FAIL, as
 *   in WinUI; a null key finds null. Size, Insert, Remove, Clear, the view and the iteration are of its own entries, in the order they
 *   were added; Insert of a key it has replaces the value, and Remove of a key it lacks does nothing.
 * - MergedDictionaries is a collection of resource dictionaries (collection.c); ThemeDictionaries is a resource dictionary of resource
 *   dictionaries. Both are made when first asked for.
 * - Setting Source clears the dictionary's entries and merged dictionaries, as WinUI's CResourceDictionary does, and reads the markup it
 *   names into it (markup.c), whose root is a ResourceDictionary; a load that fails fails the set, the entries read until then kept.
 * - It is a DependencyObject, and may be composed, as an app may derive from it. */
#include "xaml.h"
#include "xaml_tables.h"
#include "../raven-winrt/winrt.h"

enum { FACE_DICTIONARY = FACE_DEPENDENCY + 1, FACE_MAP, FACE_PAIRS, DICTIONARY_FACES };

/* Windows.UI.Xaml.ApplicationTheme */
#define THEME_LIGHT 0

struct type_name {
	HSTRING name;
	INT32 kind;
};

struct resource {
	IInspectable *key, *value;
	/* The key as compared: its text, or the name of its type. */
	HSTRING text;
	BOOL type;
	/* The text's characters, compared in the guest. */
	const WCHAR *raw;
	UINT32 length;
};

struct dictionary {
	struct dependency_object base;
	struct resource *entries;
	UINT32 count, capacity;
	IUnknown *merged, *themes, *source;
};

static const void **dictionary_table, **map_table, **pairs_table;
static const struct winrt_items_kind dictionary_list = {&iid_IVectorView_ResourceDictionary, &iid_IIterable_ResourceDictionary,
	&iid_IIterator_ResourceDictionary, FALSE, &iid_IVector_ResourceDictionary};

static struct dictionary *dictionary_of(void *iface) { return (struct dictionary *)owner(iface); }

struct dictionary *dictionary_from(IUnknown *any)
{
	IUnknown *face = NULL;
	if (!any || FAILED(any->lpVtbl->QueryInterface(any, &iid_IResourceDictionary, (void **)&face)))
		return NULL;
	struct dictionary *found = *(const void *const **)face == dictionary_table ? dictionary_of(face) : NULL;
	release(face);
	return found;
}

static HRESULT usable(struct dictionary *self) { return GetCurrentThreadId() == self->base.thread ? S_OK : RPC_E_WRONG_THREAD; }

/* The text a key is compared by. */
static HRESULT key_text(IInspectable *key, HSTRING *text, BOOL *type)
{
	IUnknown *reference = NULL;
	struct type_name name = {0};
	HRESULT result;
	*text = NULL;
	*type = FALSE;
	if (SUCCEEDED(key->lpVtbl->QueryInterface(key, &iid_IReference_TypeName, (void **)&reference))) {
		result = ((HRESULT (WINAPI *)(void *, struct type_name *))method(reference, IReference_TypeName_get_Value))(reference, &name);
		release(reference);
		*text = name.name;
		*type = TRUE;
	} else
		result = unbox_string(key, text);
	if (SUCCEEDED(result) && !WindowsGetStringLen(*text))
		result = E_INVALIDARG;
	if (FAILED(result)) {
		WindowsDeleteString(*text);
		*text = NULL;
	}
	return result;
}

/* The key's text is looked at as its characters, once for a search. */
struct key {
	const WCHAR *raw;
	UINT32 length;
	BOOL type;
};

static struct resource *own_entry(struct dictionary *self, const struct key *key)
{
	for (UINT32 index = 0; index < self->count; ++index) {
		const struct resource *entry = &self->entries[index];
		if (entry->type == key->type && same_text(entry->raw, (int)entry->length, key->raw, (int)key->length, FALSE))
			return &self->entries[index];
	}
	return NULL;
}

static struct resource *own_resource(struct dictionary *self, HSTRING text, BOOL type)
{
	struct key key = {NULL, 0, type};
	key.raw = WindowsGetStringRawBuffer(text, &key.length);
	return own_entry(self, &key);
}

static struct dictionary *theme_dictionary(struct dictionary *self)
{
	struct dictionary *themes = self->themes ? dictionary_from(self->themes) : NULL;
	if (!themes)
		return NULL;
	static const WCHAR *const names[] = {L"Light", L"Dark", L"Default"};
	const WCHAR *wanted[] = {names[application_requested_theme() == THEME_LIGHT ? 0 : 1], names[2]};
	for (size_t index = 0; index < ARRAYSIZE(wanted); ++index) {
		HSTRING_HEADER header;
		HSTRING text;
		struct resource *entry;
		if (SUCCEEDED(WindowsCreateStringReference(wanted[index], (UINT32)lstrlenW(wanted[index]), &header, &text)) &&
			(entry = own_resource(themes, text, FALSE)) && dictionary_from((IUnknown *)entry->value))
			return dictionary_from((IUnknown *)entry->value);
	}
	return NULL;
}

static struct resource *find(struct dictionary *self, const struct key *key, UINT32 depth);

/* The merged dictionaries are searched from the last. */
static struct resource *find_merged(struct dictionary *self, const struct key *key, UINT32 depth)
{
	IUnknown *item = NULL;
	UINT32 count = 0;
	if (!self->merged)
		return NULL;
	((HRESULT (WINAPI *)(void *, UINT32 *))method(self->merged, IVector_ResourceDictionary_get_Size))(self->merged, &count);
	for (UINT32 index = count; index-- > 0;) {
		if (FAILED(((HRESULT (WINAPI *)(void *, UINT32, IUnknown **))method(self->merged, IVector_ResourceDictionary_GetAt))(self->merged, index,
			&item)))
			continue;
		struct dictionary *merged = dictionary_from(item);
		struct resource *found = merged ? find(merged, key, depth + 1) : NULL;
		release(item);
		if (found)
			return found;
	}
	return NULL;
}

/* A dictionary may be merged into itself through others; a search stops that deep. */
#define DEPTH_LIMIT 64

static struct resource *find(struct dictionary *self, const struct key *key, UINT32 depth)
{
	struct resource *found = own_entry(self, key);
	struct dictionary *theme;
	if (found || depth > DEPTH_LIMIT)
		return found;
	if ((found = find_merged(self, key, depth)))
		return found;
	return (theme = theme_dictionary(self)) && theme != self ? find(theme, key, depth + 1) : NULL;
}

static struct resource *find_text(struct dictionary *self, HSTRING text, BOOL type)
{
	struct key key = {NULL, 0, type};
	key.raw = WindowsGetStringRawBuffer(text, &key.length);
	return find(self, &key, 0);
}

HRESULT dictionary_find(struct dictionary *self, IInspectable *key, IInspectable **out)
{
	HSTRING text;
	BOOL type;
	*out = NULL;
	if (!key)
		return S_OK;
	HRESULT result = key_text(key, &text, &type);
	if (FAILED(result))
		return result;
	struct resource *found = find_text(self, text, type);
	WindowsDeleteString(text);
	if (!found)
		return E_FAIL;
	reference(*out = found->value);
	return S_OK;
}

/* IMap<Object, Object> */
static HRESULT WINAPI map_lookup(void *iface, IInspectable *key, IInspectable **out)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	return FAILED(result) ? result : dictionary_find(self, key, out);
}

static HRESULT WINAPI map_size(void *iface, UINT32 *out)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = SUCCEEDED(result) ? self->count : 0;
	return result;
}

/* As in WinUI, a key is there when Lookup finds it, so a null key is there too. */
static HRESULT WINAPI map_has_key(void *iface, IInspectable *key, boolean *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	*out = SUCCEEDED(map_lookup(iface, key, &value));
	release(value);
	return usable(dictionary_of(iface));
}

static void resource_clear(struct resource *entry)
{
	release(entry->key);
	release(entry->value);
	WindowsDeleteString(entry->text);
}

static HRESULT WINAPI map_insert(void *iface, IInspectable *key, IInspectable *value, boolean *replaced)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	HSTRING text;
	BOOL type;
	if (!replaced)
		return E_POINTER;
	*replaced = FALSE;
	if (FAILED(result) || !key)
		return result;
	if (FAILED(result = key_text(key, &text, &type)))
		return result;
	struct resource *entry = own_resource(self, text, type);
	if (entry) {
		IInspectable *old = entry->value;
		reference(entry->value = value);
		release(old);
		WindowsDeleteString(text);
		*replaced = TRUE;
		return S_OK;
	}
	if (self->count == self->capacity) {
		const UINT32 capacity = self->capacity ? self->capacity * 2 : 8;
		struct resource *grown = self->entries ? HeapReAlloc(GetProcessHeap(), 0, self->entries, capacity * sizeof *grown)
			: ALLOC(capacity * sizeof *grown);
		if (!grown) {
			WindowsDeleteString(text);
			return E_OUTOFMEMORY;
		}
		self->entries = grown;
		self->capacity = capacity;
	}
	reference(key);
	reference(value);
	self->entries[self->count] = (struct resource){key, value, text, type};
	self->entries[self->count].raw = WindowsGetStringRawBuffer(text, &self->entries[self->count].length);
	++self->count;
	return S_OK;
}

static HRESULT WINAPI map_remove(void *iface, IInspectable *key)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	HSTRING text;
	BOOL type;
	if (FAILED(result) || !key)
		return result;
	if (FAILED(result = key_text(key, &text, &type)))
		return result;
	struct resource *entry = own_resource(self, text, type);
	WindowsDeleteString(text);
	if (!entry)
		return S_OK;
	struct resource removed = *entry;
	memmove(entry, entry + 1, (size_t)(&self->entries[self->count] - (entry + 1)) * sizeof *entry);
	--self->count;
	resource_clear(&removed);
	return S_OK;
}

static HRESULT WINAPI map_clear(void *iface)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	while (self->count)
		resource_clear(&self->entries[--self->count]);
	return S_OK;
}

/* A snapshot of the entries: IMapView<Object, Object> with IIterable<IKeyValuePair<Object, Object>>, its iterators, and their pairs. */
struct snapshot {
	struct object base;
	UINT32 count;
	struct resource entries[];
};

struct iterator {
	struct object base;
	struct snapshot *snapshot;
	UINT32 index;
};

struct pair {
	struct object base;
	IInspectable *key, *value;
};

static void destroy_snapshot(struct object *base)
{
	struct snapshot *self = (struct snapshot *)base;
	for (UINT32 index = 0; index < self->count; ++index)
		resource_clear(&self->entries[index]);
}

static void destroy_iterator(struct object *base) { release(face_of(&((struct iterator *)base)->snapshot->base, 0)); }

static void destroy_pair(struct object *base)
{
	struct pair *self = (struct pair *)base;
	release(self->key);
	release(self->value);
}

static HRESULT WINAPI pair_key(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = ((struct pair *)owner(iface))->key);
	return S_OK;
}

static HRESULT WINAPI pair_value(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = ((struct pair *)owner(iface))->value);
	return S_OK;
}

TABLE(pair_table, 0, INSPECTABLE, (const void *)pair_key, (const void *)pair_value);
static const struct face_iid pair_iids[] = {{&iid_IKeyValuePair_Object_Object, 0}, {NULL, 0}};
static const struct kind pair_kind = {"IKeyValuePair<Object, Object>", L"Windows.Foundation.Collections.IKeyValuePair`2<Object, Object>",
	pair_iids, destroy_pair};

static struct iterator *iterator_of(void *iface) { return (struct iterator *)owner(iface); }

static HRESULT WINAPI iterator_current(void *iface, IInspectable **out)
{
	static const void *const *const tables[] = {pair_table.slots};
	struct iterator *self = iterator_of(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (self->index >= self->snapshot->count)
		return E_BOUNDS;
	struct pair *pair = make(sizeof *pair, &pair_kind, tables, 1);
	if (!pair)
		return E_OUTOFMEMORY;
	reference(pair->key = self->snapshot->entries[self->index].key);
	reference(pair->value = self->snapshot->entries[self->index].value);
	*out = (IInspectable *)face_of(&pair->base, 0);
	return S_OK;
}

static HRESULT WINAPI iterator_has_current(void *iface, boolean *out)
{
	return answer_flag(out, iterator_of(iface)->index < iterator_of(iface)->snapshot->count);
}

static HRESULT WINAPI iterator_move(void *iface, boolean *out)
{
	struct iterator *self = iterator_of(iface);
	if (self->index < self->snapshot->count)
		++self->index;
	return answer_flag(out, self->index < self->snapshot->count);
}

static HRESULT WINAPI iterator_many(void *iface, UINT32 capacity, IInspectable **items, UINT32 *actual)
{
	struct iterator *self = iterator_of(iface);
	if (!actual || (capacity && !items))
		return E_POINTER;
	*actual = 0;
	while (*actual < capacity && self->index < self->snapshot->count) {
		HRESULT result = iterator_current(iface, &items[*actual]);
		if (FAILED(result))
			return result;
		++*actual;
		++self->index;
	}
	return S_OK;
}

TABLE(iterator_table, 0, INSPECTABLE, (const void *)iterator_current, (const void *)iterator_has_current, (const void *)iterator_move,
	(const void *)iterator_many);
static const struct face_iid iterator_iids[] = {{&iid_IIterator_IKeyValuePair_Object_Object, 0}, {NULL, 0}};
static const struct kind iterator_kind = {"IIterator<IKeyValuePair<Object, Object>>", L"", iterator_iids, destroy_iterator};

static struct snapshot *snapshot_of(void *iface) { return (struct snapshot *)owner(iface); }

static HRESULT WINAPI view_lookup(void *iface, IInspectable *key, IInspectable **out)
{
	struct snapshot *self = snapshot_of(iface);
	HSTRING text;
	BOOL type;
	INT32 order;
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (!key)
		return E_BOUNDS;
	HRESULT result = key_text(key, &text, &type);
	if (FAILED(result))
		return result;
	for (UINT32 index = 0; index < self->count; ++index)
		if (self->entries[index].type == type && SUCCEEDED(WindowsCompareStringOrdinal(self->entries[index].text, text, &order)) && !order) {
			reference(*out = self->entries[index].value);
			WindowsDeleteString(text);
			return S_OK;
		}
	WindowsDeleteString(text);
	return E_BOUNDS;
}

static HRESULT WINAPI view_size(void *iface, UINT32 *out)
{
	if (!out)
		return E_POINTER;
	*out = snapshot_of(iface)->count;
	return S_OK;
}

static HRESULT WINAPI view_has_key(void *iface, IInspectable *key, boolean *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	*out = SUCCEEDED(view_lookup(iface, key, &value));
	release(value);
	return S_OK;
}

/* A view this small is not split. */
static HRESULT WINAPI view_split(void *iface, void **first, void **second)
{
	if (!first || !second)
		return E_POINTER;
	*first = *second = NULL;
	return S_OK;
}

static HRESULT WINAPI view_first(void *iface, void **out)
{
	static const void *const *const tables[] = {iterator_table.slots};
	struct snapshot *self = snapshot_of(iface);
	if (!out)
		return E_POINTER;
	struct iterator *iterator = make(sizeof *iterator, &iterator_kind, tables, 1);
	*out = NULL;
	if (!iterator)
		return E_OUTOFMEMORY;
	reference(face_of(&self->base, 0));
	iterator->snapshot = self;
	*out = face_of(&iterator->base, 0);
	return S_OK;
}

TABLE(view_table, 0, INSPECTABLE, (const void *)view_lookup, (const void *)view_size, (const void *)view_has_key, (const void *)view_split);
TABLE(view_pairs_table, 1, INSPECTABLE, (const void *)view_first);
static const struct face_iid snapshot_iids[] = {{&iid_IMapView_Object_Object, 0}, {&iid_IIterable_IKeyValuePair_Object_Object, 1}, {NULL, 0}};
static const struct kind snapshot_kind = {"IMapView<Object, Object>", L"Windows.Foundation.Collections.IMapView`2<Object, Object>",
	snapshot_iids, destroy_snapshot};

static HRESULT take_snapshot(struct dictionary *self, struct snapshot **out)
{
	static const void *const *const tables[] = {view_table.slots, view_pairs_table.slots};
	struct snapshot *snapshot = make(sizeof *snapshot + self->count * sizeof *snapshot->entries, &snapshot_kind, tables, 2);
	*out = NULL;
	if (!snapshot)
		return E_OUTOFMEMORY;
	for (UINT32 index = 0; index < self->count; ++index) {
		struct resource *entry = &self->entries[index];
		reference(entry->key);
		reference(entry->value);
		snapshot->entries[index] = (struct resource){entry->key, entry->value, NULL, entry->type};
		WindowsDuplicateString(entry->text, &snapshot->entries[index].text);
	}
	snapshot->count = self->count;
	*out = snapshot;
	return S_OK;
}

static HRESULT WINAPI map_get_view(void *iface, void **out)
{
	struct dictionary *self = dictionary_of(iface);
	struct snapshot *snapshot;
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (FAILED(result) || FAILED(result = take_snapshot(self, &snapshot)))
		return result;
	*out = face_of(&snapshot->base, 0);
	return S_OK;
}

static HRESULT WINAPI pairs_first(void *iface, void **out)
{
	struct dictionary *self = dictionary_of(iface);
	struct snapshot *snapshot;
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (FAILED(result) || FAILED(result = take_snapshot(self, &snapshot)))
		return result;
	result = view_first(face_of(&snapshot->base, 1), out);
	release(face_of(&snapshot->base, 0));
	return result;
}

/* IResourceDictionary */
static HRESULT WINAPI get_source(void *iface, IUnknown **out)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (SUCCEEDED(result))
		reference(*out = self->source);
	return result;
}

static HRESULT WINAPI put_source(void *iface, IUnknown *source)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (FAILED(result))
		return result;
	IUnknown *old = self->source;
	reference(self->source = source);
	release(old);
	/* As in WinUI, the dictionary's own entries and merged dictionaries give way to those of the markup it names. */
	map_clear(iface);
	if (self->merged)
		((HRESULT (WINAPI *)(void *))method(self->merged, IVector_ResourceDictionary_Clear))(self->merged);
	if (!source)
		return S_OK;
	IUnknown *whole = composable_whole(&self->base.base);
	return markup_load((IInspectable *)whole, (IInspectable *)source);
}

static HRESULT accept_merged(void *owner, IUnknown *item, IUnknown *replaced) { return dictionary_from(item) ? S_OK : E_INVALIDARG; }

static const struct face_iid merged_iids[] = {{&iid_IVector_ResourceDictionary, 0}, {&iid_IIterable_ResourceDictionary, 1}, {NULL, 0}};
static const struct collection_kind merged_kind = {{"IVector<ResourceDictionary>", L"", merged_iids, collection_destroy}, &dictionary_list,
	accept_merged, NULL, NULL};

static HRESULT WINAPI get_merged(void *iface, IUnknown **out)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (FAILED(result))
		return result;
	if (!self->merged && FAILED(result = collection_make(&merged_kind, self, self->base.thread, &self->merged)))
		return result;
	reference(*out = self->merged);
	return S_OK;
}

static HRESULT WINAPI get_themes(void *iface, IUnknown **out)
{
	struct dictionary *self = dictionary_of(iface);
	HRESULT result = usable(self);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (FAILED(result))
		return result;
	if (!self->themes) {
		IUnknown *made = NULL;
		if (FAILED(result = dictionary_make(&made)))
			return result;
		result = made->lpVtbl->QueryInterface(made, &iid_IMap_Object_Object, (void **)&self->themes);
		release(made);
		if (FAILED(result))
			return result;
	}
	reference(*out = self->themes);
	return S_OK;
}

static void destroy_dictionary(struct object *base)
{
	struct dictionary *self = (struct dictionary *)base;
	while (self->count)
		resource_clear(&self->entries[--self->count]);
	FREE(self->entries);
	if (self->merged) {
		collection_detach(self->merged);
		release(self->merged);
	}
	release(self->themes);
	release(self->source);
	dependency_close(&self->base);
}

static const struct face_iid dictionary_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IResourceDictionary, FACE_DICTIONARY},
	{&iid_IMap_Object_Object, FACE_MAP}, {&iid_IIterable_IKeyValuePair_Object_Object, FACE_PAIRS}, {NULL, 0}};
static const struct kind dictionary_kind = {"ResourceDictionary", L"Windows.UI.Xaml.ResourceDictionary", dictionary_iids,
	destroy_dictionary};

static HRESULT WINAPI dictionary_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	const void *const *tables[] = {element_tables[0], element_tables[FACE_DEPENDENCY], dictionary_table, map_table, pairs_table};
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	struct dictionary *self = make(sizeof *self, &dictionary_kind, tables, DICTIONARY_FACES);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = dependency_open(&self->base);
	if (FAILED(result)) {
		release(face_of(&self->base.base.base, 0));
		return result;
	}
	return composable_hand_out(&self->base.base, outer, inner, out, FACE_DICTIONARY);
}

HRESULT dictionary_make(IUnknown **out) { return dictionary_create(NULL, NULL, NULL, (void **)out); }

HRESULT resources_get(IUnknown **held, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (!*held) {
		HRESULT result = dictionary_make(held);
		if (FAILED(result))
			return result;
	}
	reference(*out = *held);
	return S_OK;
}

HRESULT resources_put(IUnknown **held, IUnknown *value)
{
	IUnknown *face = NULL;
	if (value && (!dictionary_from(value) || FAILED(value->lpVtbl->QueryInterface(value, &iid_IResourceDictionary, (void **)&face))))
		return E_INVALIDARG;
	IUnknown *old = *held;
	*held = face;
	release(old);
	return S_OK;
}

static HRESULT WINAPI dictionary_activate(void *iface, IInspectable **out) { return dictionary_create(iface, NULL, NULL, (void **)out); }

struct object resource_dictionary_class;
static const struct face_iid dictionary_class_iids[] = {{&iid_factory, 0}, {&iid_IResourceDictionaryFactory, 1}, {NULL, 0}};
static const struct kind dictionary_class_kind = {"ResourceDictionary", L"Windows.UI.Xaml.ResourceDictionary", dictionary_class_iids, NULL};
TABLE(dictionary_activation_table, 0, INSPECTABLE, (const void *)dictionary_activate);

BOOL resources_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	const void **factory = table_make(1, IResourceDictionaryFactory_stubs, IResourceDictionaryFactory_methods, inspectable_methods);
	dictionary_table = table_make(FACE_DICTIONARY, IResourceDictionary_stubs, IResourceDictionary_methods, composed_inspectable);
	map_table = table_make(FACE_MAP, IMap_Object_Object_stubs, IMap_Object_Object_methods, composed_inspectable);
	pairs_table = table_make(FACE_PAIRS, IIterable_IKeyValuePair_Object_Object_stubs, IIterable_IKeyValuePair_Object_Object_methods,
		composed_inspectable);
	if (!factory || !dictionary_table || !map_table || !pairs_table)
		return FALSE;
	factory[IResourceDictionaryFactory_CreateInstance] = (const void *)dictionary_create;
	dictionary_table[IResourceDictionary_get_Source] = (const void *)get_source;
	dictionary_table[IResourceDictionary_put_Source] = (const void *)put_source;
	dictionary_table[IResourceDictionary_get_MergedDictionaries] = (const void *)get_merged;
	dictionary_table[IResourceDictionary_get_ThemeDictionaries] = (const void *)get_themes;
	map_table[IMap_Object_Object_Lookup] = (const void *)map_lookup;
	map_table[IMap_Object_Object_get_Size] = (const void *)map_size;
	map_table[IMap_Object_Object_HasKey] = (const void *)map_has_key;
	map_table[IMap_Object_Object_GetView] = (const void *)map_get_view;
	map_table[IMap_Object_Object_Insert] = (const void *)map_insert;
	map_table[IMap_Object_Object_Remove] = (const void *)map_remove;
	map_table[IMap_Object_Object_Clear] = (const void *)map_clear;
	pairs_table[IIterable_IKeyValuePair_Object_Object_First] = (const void *)pairs_first;
	resource_dictionary_class = (struct object){{dictionary_activation_table.slots, factory}, &dictionary_class_kind, 1};
	return TRUE;
}
