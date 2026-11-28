// Resource dictionaries of Windows 8 XAML as an app uses them, in C, from its OnLaunched: entries inserted, replaced, looked up, iterated in
// order, viewed, removed and cleared, with string and type keys told apart, refused keys and a null value; merged dictionaries searched
// from the last, after the dictionary's own entries; theme dictionaries chosen by the app's theme, with Default standing in; and the
// Resources an element and the application hold. The exit code names the first check that failed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__declspec(dllimport) HRESULT WINAPI RoInitialize(int type);
__declspec(dllimport) HRESULT WINAPI RoGetActivationFactory(void *name, const GUID *iid, void **factory);
__declspec(dllimport) HRESULT WINAPI RoActivateInstance(void *name, void **instance);
__declspec(dllimport) HRESULT WINAPI WindowsCreateString(const WCHAR *text, UINT32 length, void **string);
__declspec(dllimport) HRESULT WINAPI WindowsDeleteString(void *string);

typedef struct {
	void **table;
} object;

#define METHOD(self, index, type) ((type)((object *)(self))->table[index])

typedef ULONG (WINAPI *release_method)(object *);
typedef HRESULT (WINAPI *query_method)(object *, const GUID *, void **);
typedef HRESULT (WINAPI *object_method)(object *, object **);
typedef HRESULT (WINAPI *put_method)(object *, object *);
typedef HRESULT (WINAPI *plain_method)(object *);
typedef HRESULT (WINAPI *create_method)(object *, object *, object **, object **);

static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const GUID application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const GUID ui_element = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
static const GUID framework_element = {0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};

static const GUID dependency_object = {0x5c526665, 0xf60e, 0x4912, {0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d}};
static const GUID resource_dictionary = {0xc1ea4f24, 0xd6de, 0x4191, {0x8e, 0x3a, 0xf4, 0x86, 0x01, 0xf7, 0x48, 0x9c}};
static const GUID object_map = {0xf5f69427, 0x55ed, 0x5512, {0x84, 0x29, 0xd4, 0xf6, 0x62, 0x6d, 0xfc, 0xdd}};
static const GUID object_view = {0xefe76d10, 0xcb60, 0x50ad, {0x8a, 0x4f, 0x68, 0x85, 0xcd, 0x62, 0x12, 0xa1}};
static const GUID object_pair = {0x59e7ae0c, 0xc29d, 0x5ad6, {0xbe, 0xf5, 0xde, 0xdb, 0x52, 0xa1, 0x98, 0xe1}};
static const GUID object_pairs = {0x33ac68f0, 0x1084, 0x529a, {0x8a, 0x17, 0x4e, 0x7c, 0x8a, 0xdb, 0x7a, 0x0c}};
static const GUID dictionary_vector = {0xfe820a0c, 0x694d, 0x518b, {0x8e, 0xc5, 0x37, 0x29, 0x93, 0xf6, 0xce, 0xaf}};
static const GUID type_reference = {0x3830ad99, 0xd8da, 0x53f3, {0x98, 0x9b, 0xfc, 0x92, 0xad, 0x22, 0x27, 0x78}};
static const GUID property_value_statics = {0x629bdbc8, 0xd932, 0x4ff4, {0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58}};
static const GUID application = {0x74b861a1, 0x7487, 0x46a9, {0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5}};

/* IMap<Object, Object>; IMapView; IIterator; IVector; IResourceDictionary; IFrameworkElement.Resources. */
#define MAP_LOOKUP 6
#define MAP_SIZE 7
#define MAP_HAS_KEY 8
#define MAP_VIEW 9
#define MAP_INSERT 10
#define MAP_REMOVE 11
#define MAP_CLEAR 12
#define VECTOR_APPEND 13
#define DICTIONARY_MERGED 8
#define DICTIONARY_THEMES 9
#define ELEMENT_RESOURCES 7
#define ELEMENT_PUT_RESOURCES 8

typedef HRESULT (WINAPI *lookup_method)(object *, object *, object **);
typedef HRESULT (WINAPI *insert_method)(object *, object *, object *, BYTE *);
typedef HRESULT (WINAPI *has_method)(object *, object *, BYTE *);
typedef HRESULT (WINAPI *size_method)(object *, UINT32 *);
typedef HRESULT (WINAPI *flag_method)(object *, BYTE *);

static int failed;
static object *statics, *values;

static void fail(int code)
{
	if (!failed)
		failed = code;
}

static void *string(const WCHAR *text)
{
	void *made = NULL;
	WindowsCreateString(text, (UINT32)lstrlenW(text), &made);
	return made;
}

static object *class_statics(const WCHAR *name, const GUID *iid)
{
	void *class_name = string(name);
	object *found = NULL;
	HRESULT result = RoGetActivationFactory(class_name, iid, (void **)&found);
	WindowsDeleteString(class_name);
	return SUCCEEDED(result) ? found : NULL;
}

static object *as(object *any, const GUID *iid)
{
	object *found = NULL;
	if (!any || METHOD(any, 0, query_method)(any, iid, (void **)&found) != S_OK)
		return NULL;
	METHOD(found, 2, release_method)(found);
	return found;
}

static object *activate(const WCHAR *name)
{
	void *class_name = string(name);
	object *made = NULL;
	RoActivateInstance(class_name, (void **)&made);
	WindowsDeleteString(class_name);
	return made;
}

static BOOL same(const GUID *left, const GUID *right) { return !memcmp(left, right, sizeof *left); }


/* A string key or value, boxed. */
static object *text(const WCHAR *value)
{
	object *boxed = NULL;
	void *made = string(value);
	METHOD(values, 18, HRESULT (WINAPI *)(object *, void *, object **))(values, made, &boxed);
	WindowsDeleteString(made);
	return boxed;
}

static object *number(INT32 value)
{
	object *boxed = NULL;
	METHOD(values, 10, HRESULT (WINAPI *)(object *, INT32, object **))(values, value, &boxed);
	return boxed;
}

/* The implicit key of a style: an IReference<TypeName>, as a language projection makes one. */
struct type_name {
	void *name;
	INT32 kind;
};

struct type_key {
	void **table;
	LONG refs;
	struct type_name value;
};

static HRESULT WINAPI type_query(struct type_key *self, const GUID *iid, void **out)
{
	if (!same(iid, &unknown) && !same(iid, &inspectable) && !same(iid, &type_reference)) {
		*out = NULL;
		return E_NOINTERFACE;
	}
	*out = self;
	InterlockedIncrement(&self->refs);
	return S_OK;
}

static ULONG WINAPI type_add(struct type_key *self) { return (ULONG)InterlockedIncrement(&self->refs); }
static ULONG WINAPI type_release(struct type_key *self) { return (ULONG)InterlockedDecrement(&self->refs); }
static HRESULT WINAPI type_value(struct type_key *self, struct type_name *out)
{
	*out = self->value;
	return S_OK;
}

static HRESULT WINAPI no_iids(object *self, ULONG *count, GUID **iids)
{
	*count = 0;
	*iids = NULL;
	return S_OK;
}
static HRESULT WINAPI no_name(object *self, void **name)
{
	*name = NULL;
	return S_OK;
}
static HRESULT WINAPI base_trust(object *self, int *level)
{
	*level = 0;
	return S_OK;
}

static void *type_table[] = {type_query, type_add, type_release, no_iids, no_name, base_trust, type_value};

static object *dictionary(void)
{
	return as(activate(L"Windows.UI.Xaml.ResourceDictionary"), &object_map);
}

static BOOL put(object *map, object *key, object *value)
{
	BYTE replaced = 2;
	return METHOD(map, MAP_INSERT, insert_method)(map, key, value, &replaced) == S_OK && !replaced;
}

/* What the map finds for the key: the object itself, (object *)1 for a failure, or NULL. */
static object *found(object *map, object *key)
{
	object *value = NULL;
	if (METHOD(map, MAP_LOOKUP, lookup_method)(map, key, &value) != S_OK)
		return (object *)1;
	return value ? as(value, &unknown) : NULL;
}

static UINT32 size_of(object *map)
{
	UINT32 size = 99;
	METHOD(map, MAP_SIZE, size_method)(map, &size);
	return size;
}

static BOOL has(object *map, object *key)
{
	BYTE flag = 2;
	return METHOD(map, MAP_HAS_KEY, has_method)(map, key, &flag) == S_OK && flag == 1;
}

static void check_entries(void)
{
	object *map = dictionary(), *first = text(L"first"), *second = text(L"second"), *missing = NULL;
	BYTE replaced = 0;
	if (!map || !as(map, &resource_dictionary) || !as(map, &dependency_object) || !as(map, &object_pairs)) {
		fail(10);
		return;
	}
	/* Insert adds, and replaces a value it has. */
	if (!put(map, text(L"Accent"), first) || METHOD(map, MAP_INSERT, insert_method)(map, text(L"Accent"), second, &replaced) != S_OK ||
		!replaced || size_of(map) != 1 || found(map, text(L"Accent")) != as(second, &unknown))
		fail(11);
	/* A key found nowhere fails as in WinUI; a null key finds null. */
	if (METHOD(map, MAP_LOOKUP, lookup_method)(map, text(L"Missing"), &missing) != E_FAIL || missing || has(map, text(L"Missing")) ||
		found(map, NULL) != NULL)
		fail(12);
	/* A type and a string of the same text are two keys; a number is no key, and neither is an empty string. */
	struct type_key button = {type_table, 1, {string(L"Windows.UI.Xaml.Controls.Button"), 1}};
	object *style = text(L"style"), *named = text(L"named");
	if (!put(map, (object *)&button, style) || !put(map, text(L"Windows.UI.Xaml.Controls.Button"), named) || size_of(map) != 3 ||
		found(map, (object *)&button) != as(style, &unknown) || found(map, text(L"Windows.UI.Xaml.Controls.Button")) != as(named, &unknown))
		fail(13);
	if (SUCCEEDED(METHOD(map, MAP_INSERT, insert_method)(map, number(7), first, &replaced)) ||
		METHOD(map, MAP_INSERT, insert_method)(map, text(L""), first, &replaced) != E_INVALIDARG || size_of(map) != 3)
		fail(14);
	/* A null value is a value. */
	if (!put(map, text(L"Nothing"), NULL) || found(map, text(L"Nothing")) != NULL || !has(map, text(L"Nothing")))
		fail(15);
	/* Iteration is in the order the entries came, with the keys as given. */
	object *pairs = as(map, &object_pairs), *iterator = NULL, *pair = NULL, *key = NULL;
	BYTE more = 0;
	if (METHOD(pairs, 6, object_method)(pairs, &iterator) != S_OK || METHOD(iterator, 6, object_method)(iterator, &pair) != S_OK ||
		METHOD(as(pair, &object_pair), 6, object_method)(as(pair, &object_pair), &key) != S_OK || !found(map, key) ||
		METHOD(iterator, 8, flag_method)(iterator, &more) != S_OK || !more ||
		METHOD(iterator, 6, object_method)(iterator, &pair) != S_OK ||
		METHOD(as(pair, &object_pair), 6, object_method)(as(pair, &object_pair), &key) != S_OK || as(key, &unknown) != (object *)&button)
		fail(16);
	/* A view is a snapshot of the entries. */
	object *view = NULL, *viewed = NULL;
	UINT32 count = 0;
	if (METHOD(map, MAP_VIEW, object_method)(map, &view) != S_OK || !as(view, &object_view) ||
		METHOD(view, 7, size_method)(view, &count) != S_OK || count != 4 ||
		METHOD(view, 6, lookup_method)(view, text(L"Missing"), &viewed) != E_BOUNDS)
		fail(17);
	/* Remove takes out an entry it has and ignores one it lacks; Clear empties it. */
	if (METHOD(map, MAP_REMOVE, put_method)(map, text(L"Accent")) != S_OK || has(map, text(L"Accent")) || size_of(map) != 3 ||
		METHOD(map, MAP_REMOVE, put_method)(map, text(L"Accent")) != S_OK || METHOD(map, MAP_CLEAR, plain_method)(map) != S_OK ||
		size_of(map) != 0 || METHOD(view, 7, size_method)(view, &count) != S_OK || count != 4)
		fail(18);
}

static void check_merged(void)
{
	object *main = dictionary(), *early = dictionary(), *late = dictionary(), *merged = NULL, *grid = activate(L"Windows.UI.Xaml.Controls.Grid");
	object *a = text(L"a"), *b = text(L"b"), *own = text(L"own"), *only = text(L"only");
	object *face = as(main, &resource_dictionary);
	if (!put(early, text(L"Shared"), a) || !put(early, text(L"OnlyEarly"), only) || !put(late, text(L"Shared"), b) ||
		METHOD(face, DICTIONARY_MERGED, object_method)(face, &merged) != S_OK || !as(merged, &dictionary_vector)) {
		fail(20);
		return;
	}
	merged = as(merged, &dictionary_vector);
	/* The last merged dictionary is searched first, and the dictionary's own entries before any. */
	if (METHOD(merged, VECTOR_APPEND, put_method)(merged, as(early, &resource_dictionary)) != S_OK ||
		METHOD(merged, VECTOR_APPEND, put_method)(merged, as(late, &resource_dictionary)) != S_OK ||
		found(main, text(L"Shared")) != as(b, &unknown) || found(main, text(L"OnlyEarly")) != as(only, &unknown) ||
		!has(main, text(L"OnlyEarly")) || size_of(main) != 0)
		fail(21);
	if (!put(main, text(L"Shared"), own) || found(main, text(L"Shared")) != as(own, &unknown))
		fail(22);
	/* Only resource dictionaries can be merged. */
	if (METHOD(merged, VECTOR_APPEND, put_method)(merged, as(grid, &ui_element)) != E_INVALIDARG)
		fail(23);
}

static void check_themes(void)
{
	object *main = dictionary(), *themes = NULL, *dark = dictionary(), *light = dictionary(), *fallback = dictionary();
	object *face = as(main, &resource_dictionary), *d = text(L"d"), *l = text(L"l"), *f = text(L"f"), *o = text(L"o");
	if (!put(dark, text(L"Brush"), d) || !put(light, text(L"Brush"), l) || !put(fallback, text(L"Brush"), f) ||
		!put(fallback, text(L"Only"), o) || METHOD(face, DICTIONARY_THEMES, object_method)(face, &themes) != S_OK || !themes) {
		fail(30);
		return;
	}
	themes = as(themes, &object_map);
	/* The app's theme is Dark: its dictionary is the one, and Default only stands in when there is none. */
	if (!put(themes, text(L"Light"), light) || !put(themes, text(L"Dark"), dark) || !put(themes, text(L"Default"), fallback) ||
		found(main, text(L"Brush")) != as(d, &unknown) || found(main, text(L"Only")) != (object *)1)
		fail(31);
	if (METHOD(themes, MAP_REMOVE, put_method)(themes, text(L"Dark")) != S_OK || found(main, text(L"Brush")) != as(f, &unknown) ||
		found(main, text(L"Only")) != as(o, &unknown))
		fail(32);
}

static void check_holders(void)
{
	object *grid = as(activate(L"Windows.UI.Xaml.Controls.Grid"), &framework_element), *resources = NULL, *again = NULL;
	object *other = dictionary(), *app = NULL, *app_resources = NULL;
	/* An element's Resources is made when first asked for, and stays; only a resource dictionary may take its place. */
	if (!grid || METHOD(grid, ELEMENT_RESOURCES, object_method)(grid, &resources) != S_OK || !as(resources, &resource_dictionary) ||
		METHOD(grid, ELEMENT_RESOURCES, object_method)(grid, &again) != S_OK || as(again, &unknown) != as(resources, &unknown))
		fail(40);
	if (METHOD(grid, ELEMENT_PUT_RESOURCES, put_method)(grid, as(other, &resource_dictionary)) != S_OK ||
		METHOD(grid, ELEMENT_RESOURCES, object_method)(grid, &again) != S_OK || as(again, &unknown) != as(other, &unknown) ||
		METHOD(grid, ELEMENT_PUT_RESOURCES, put_method)(grid, as(grid, &ui_element)) != E_INVALIDARG)
		fail(41);
	if (METHOD(statics, 6, object_method)(statics, &app) != S_OK || !as(app, &application) ||
		METHOD(as(app, &application), 6, object_method)(as(app, &application), &app_resources) != S_OK ||
		!as(app_resources, &resource_dictionary))
		fail(42);
}

struct delegate {
	void **table;
	LONG refs;
};

static HRESULT WINAPI delegate_query(struct delegate *self, const GUID *iid, void **out)
{
	*out = self;
	InterlockedIncrement(&self->refs);
	return S_OK;
}

static ULONG WINAPI delegate_add(struct delegate *self) { return (ULONG)InterlockedIncrement(&self->refs); }
static ULONG WINAPI delegate_release(struct delegate *self) { return (ULONG)InterlockedDecrement(&self->refs); }

/* The app, which only overrides OnLaunched. */
struct app {
	void **table;
	void **overrides_table;
	LONG refs;
	object *inner;
};

static struct app the_app;
static int launched;

static HRESULT WINAPI app_query(object *self, const GUID *iid, void **out)
{
	if (same(iid, &unknown) || same(iid, &inspectable))
		*out = &the_app.table;
	else if (same(iid, &application_overrides))
		*out = &the_app.overrides_table;
	else
		return METHOD(the_app.inner, 0, query_method)(the_app.inner, iid, out);
	InterlockedIncrement(&the_app.refs);
	return S_OK;
}

static ULONG WINAPI app_add(object *self) { return (ULONG)InterlockedIncrement(&the_app.refs); }
static ULONG WINAPI app_release(object *self) { return (ULONG)InterlockedDecrement(&the_app.refs); }
static HRESULT WINAPI override_ignored(object *self, object *arguments) { return S_OK; }

static HRESULT WINAPI on_launched(object *self, object *arguments)
{
	++launched;
	object *app = NULL;
	values = class_statics(L"Windows.Foundation.PropertyValue", &property_value_statics);
	check_entries();
	check_merged();
	check_themes();
	check_holders();
	if (METHOD(statics, 6, object_method)(statics, &app) == S_OK && app)
		METHOD(app, 17, plain_method)(app);
	return S_OK;
}

static void *app_table[] = {app_query, app_add, app_release, no_iids, no_name, base_trust};
static void *overrides_table[] = {app_query, app_add, app_release, no_iids, no_name, base_trust, override_ignored, on_launched,
	override_ignored, override_ignored, override_ignored, override_ignored, override_ignored, override_ignored, override_ignored};

static HRESULT WINAPI on_initialize(struct delegate *self, object *parameters)
{
	object *factory = class_statics(L"Windows.UI.Xaml.Application", &application_factory), *instance = NULL;
	the_app.table = app_table;
	the_app.overrides_table = overrides_table;
	the_app.refs = 1;
	if (!factory || METHOD(factory, 6, create_method)(factory, (object *)&the_app, &the_app.inner, &instance) != S_OK)
		fail(10);
	return S_OK;
}

static void *initialize_table[] = {delegate_query, delegate_add, delegate_release, on_initialize};
static struct delegate initialize_handler = {initialize_table, 1};

int raven_entry(void)
{
	if (FAILED(RoInitialize(0)))
		return 1;
	if (!(statics = class_statics(L"Windows.UI.Xaml.Application", &application_statics)))
		return 2;
	if (METHOD(statics, 7, put_method)(statics, (object *)&initialize_handler) != S_OK)
		return 3;
	if (failed)
		return failed;
	return launched == 1 ? 0 : 4;
}
