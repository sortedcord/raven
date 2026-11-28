// The dependency property system as an app of Windows 8 XAML uses it, in C, from its OnLaunched on the UI thread: a property registered
// with metadata holding a default and a changed callback, and an attached property; a DependencyObject alone and one the app composes.
// GetValue gives the default until a value is set, ReadLocalValue gives UnsetValue for a property without a local value, SetValue refuses a
// value of another type than an Int32 property holds, setting an equal value tells no one, and ClearValue or setting UnsetValue returns
// to the default, telling the callback each time with the old and the new value. A default made by a callback is made once for each
// object. A DependencyObject cannot be made, nor used, on another thread, but its Dispatcher can be read there. The exit code names the
// first check that failed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__declspec(dllimport) HRESULT WINAPI RoInitialize(int type);
__declspec(dllimport) HRESULT WINAPI RoGetActivationFactory(void *name, const GUID *iid, void **factory);
__declspec(dllimport) HRESULT WINAPI WindowsCreateString(const WCHAR *text, UINT32 length, void **string);
__declspec(dllimport) HRESULT WINAPI WindowsDeleteString(void *string);
__declspec(dllimport) const WCHAR *WINAPI WindowsGetStringRawBuffer(void *string, UINT32 *length);

typedef struct {
	void **table;
} object;

#define METHOD(self, index, type) ((type)((object *)(self))->table[index])

typedef ULONG (WINAPI *release_method)(object *);
typedef HRESULT (WINAPI *query_method)(object *, const GUID *, void **);
typedef HRESULT (WINAPI *object_method)(object *, object **);
typedef HRESULT (WINAPI *put_method)(object *, object *);
typedef HRESULT (WINAPI *plain_method)(object *);
/* GetValue, ReadLocalValue and GetAnimationBaseValue; SetValue; ClearValue. */
typedef HRESULT (WINAPI *get_value_method)(object *, object *, object **);
typedef HRESULT (WINAPI *set_value_method)(object *, object *, object *);

/* Windows.UI.Xaml.Interop.TypeName */
struct type_name {
	void *name;
	INT32 kind;
};

typedef HRESULT (WINAPI *register_method)(object *, void *, struct type_name, struct type_name, object *, object **);

static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const GUID application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const GUID dependency_object = {0x5c526665, 0xf60e, 0x4912, {0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d}};
static const GUID dependency_object_factory = {0x9a03af92, 0x7d8a, 0x4937, {0x88, 0x4f, 0xec, 0xf3, 0x4f, 0xe0, 0x2a, 0xcb}};
static const GUID dependency_property = {0x85b13970, 0x9bc4, 0x4e96, {0xac, 0xf1, 0x30, 0xc8, 0xfd, 0x3d, 0x55, 0xc8}};
static const GUID dependency_property_statics = {0x49e5f28f, 0x8259, 0x4d5c, {0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9}};
static const GUID property_metadata = {0x814ef30d, 0x8d18, 0x448a, {0x86, 0x44, 0xf2, 0xcb, 0x51, 0xe7, 0x03, 0x80}};
static const GUID property_metadata_statics = {0x3b01077a, 0x6e06, 0x45e9, {0x8b, 0x5c, 0xaf, 0x24, 0x34, 0x58, 0xc0, 0x62}};
static const GUID changed_arguments = {0x81212c2b, 0x24d0, 0x4957, {0xab, 0xc3, 0x22, 0x44, 0x70, 0xa9, 0x3a, 0x4e}};
static const GUID property_value_statics = {0x629bdbc8, 0xd932, 0x4ff4, {0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58}};
static const GUID property_value = {0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};

static int failed, changes, made_defaults;
static object *statics, *values, *properties, *score, *last_sender, *last_property;
static INT32 last_old, last_new;

static void fail(int code)
{
	if (!failed)
		failed = code;
}

static object *class_statics(const WCHAR *name, const GUID *iid)
{
	void *class_name = NULL;
	object *found = NULL;
	WindowsCreateString(name, (UINT32)lstrlenW(name), &class_name);
	HRESULT result = RoGetActivationFactory(class_name, iid, (void **)&found);
	WindowsDeleteString(class_name);
	return SUCCEEDED(result) ? found : NULL;
}

static void *string(const WCHAR *text)
{
	void *made = NULL;
	WindowsCreateString(text, (UINT32)lstrlenW(text), &made);
	return made;
}

static BOOL same(const GUID *left, const GUID *right) { return !memcmp(left, right, sizeof *left); }

static object *identity(object *any)
{
	object *found = NULL;
	if (any && METHOD(any, 0, query_method)(any, &unknown, (void **)&found) == S_OK)
		METHOD(found, 2, release_method)(found);
	return found;
}

/* A box of an Int32, through PropertyValue.CreateInt32, and the number in one. */
static object *box(INT32 value)
{
	object *made = NULL;
	METHOD(values, 10, HRESULT (WINAPI *)(object *, INT32, object **))(values, value, &made);
	return made;
}

static INT32 unbox(object *boxed)
{
	object *value = NULL;
	INT32 number = -1000;
	if (boxed && METHOD(boxed, 0, query_method)(boxed, &property_value, (void **)&value) == S_OK)
		METHOD(value, 11, HRESULT (WINAPI *)(object *, INT32 *))(value, &number);
	return number;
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

/* PropertyChangedCallback: the object, and the arguments of the change. */
static HRESULT WINAPI on_changed(struct delegate *self, object *sender, object *arguments)
{
	object *checked = NULL, *property = NULL, *old_value = NULL, *new_value = NULL;
	++changes;
	last_sender = sender;
	if (!arguments || METHOD(arguments, 0, query_method)(arguments, &changed_arguments, (void **)&checked) != S_OK ||
		METHOD(checked, 6, object_method)(checked, &property) != S_OK || METHOD(checked, 7, object_method)(checked, &old_value) != S_OK ||
		METHOD(checked, 8, object_method)(checked, &new_value) != S_OK)
		fail(90);
	last_property = property;
	last_old = unbox(old_value);
	last_new = unbox(new_value);
	return S_OK;
}

static void *changed_table[] = {delegate_query, delegate_add, delegate_release, on_changed};
static struct delegate changed_handler = {changed_table, 1};

/* CreateDefaultValueCallback: a new box of 42 each time it is called. */
static HRESULT WINAPI on_make_default(struct delegate *self, object **out)
{
	++made_defaults;
	*out = box(42);
	return S_OK;
}

static void *make_default_table[] = {delegate_query, delegate_add, delegate_release, on_make_default};
static struct delegate make_default_handler = {make_default_table, 1};

static object *register_property(const WCHAR *name, const WCHAR *type, INT32 kind, object *metadata, BOOL attached)
{
	struct type_name property_type = {string(type), kind}, owner_type = {string(L"Test.Owner"), 2};
	object *made = NULL;
	METHOD(properties, attached ? 8 : 7, register_method)(properties, string(name), property_type, owner_type, metadata, &made);
	return made;
}

/* A DependencyObject that stands alone, through its IDependencyObject. */
static object *new_object(void)
{
	object *factory = class_statics(L"Windows.UI.Xaml.DependencyObject", &dependency_object_factory), *inner = NULL, *made = NULL;
	if (!factory || METHOD(factory, 6, HRESULT (WINAPI *)(object *, object *, object **, object **))(factory, NULL, &inner, &made) != S_OK)
		return NULL;
	return made;
}

/* An object the app composes: its own outer one, which passes everything to the inner one. */
struct composed {
	void **table;
	LONG refs;
	object *inner;
};

static struct composed composed;

static HRESULT WINAPI composed_query(object *self, const GUID *iid, void **out)
{
	if (same(iid, &unknown) || same(iid, &inspectable)) {
		*out = &composed;
		InterlockedIncrement(&composed.refs);
		return S_OK;
	}
	return METHOD(composed.inner, 0, query_method)(composed.inner, iid, out);
}

static ULONG WINAPI composed_add(object *self) { return (ULONG)InterlockedIncrement(&composed.refs); }
static ULONG WINAPI composed_release(object *self) { return (ULONG)InterlockedDecrement(&composed.refs); }

static void *composed_table[] = {composed_query, composed_add, composed_release};

static DWORD WINAPI other_thread(void *target)
{
	object *factory = class_statics(L"Windows.UI.Xaml.DependencyObject", &dependency_object_factory), *inner = NULL, *made = NULL;
	object *value = NULL, *dispatcher = NULL;
	/* No DependencyObject is made away from the UI thread. */
	if (!factory || METHOD(factory, 6, HRESULT (WINAPI *)(object *, object *, object **, object **))(factory, NULL, &inner, &made) !=
		RPC_E_WRONG_THREAD || made)
		return 1;
	/* Nor is one used there, but for its Dispatcher. */
	if (METHOD(target, 6, get_value_method)((object *)target, score, &value) != RPC_E_WRONG_THREAD)
		return 2;
	if (METHOD(target, 11, object_method)((object *)target, &dispatcher) != S_OK || !dispatcher)
		return 3;
	return 0;
}

static void check_properties(void)
{
	object *unset = NULL, *metadata = NULL, *made_metadata = NULL, *value = NULL, *checked = NULL;
	object *metadatas = class_statics(L"Windows.UI.Xaml.PropertyMetadata", &property_metadata_statics);
	properties = class_statics(L"Windows.UI.Xaml.DependencyProperty", &dependency_property_statics);
	values = class_statics(L"Windows.Foundation.PropertyValue", &property_value_statics);
	if (!metadatas || !properties || !values || METHOD(properties, 6, object_method)(properties, &unset) != S_OK || !unset) {
		fail(20);
		return;
	}
	/* PropertyMetadata.Create(5, callback), and a property of Int32 with it. */
	if (METHOD(metadatas, 7, HRESULT (WINAPI *)(object *, object *, object *, object **))(metadatas, box(5), (object *)&changed_handler,
		&metadata) != S_OK || !metadata || METHOD(metadata, 6, object_method)(metadata, &value) != S_OK || unbox(value) != 5) {
		fail(21);
		return;
	}
	score = register_property(L"Score", L"Int32", 0, metadata, FALSE);
	object *given = NULL;
	struct type_name any = {NULL, 0};
	if (!score || METHOD(score, 6, HRESULT (WINAPI *)(object *, struct type_name, object **))(score, any, &given) != S_OK ||
		identity(given) != identity(metadata))
		fail(22);
	object *target = new_object();
	if (!target) {
		fail(23);
		return;
	}
	/* The default, and no local value. */
	if (METHOD(target, 6, get_value_method)(target, score, &value) != S_OK || unbox(value) != 5 ||
		METHOD(target, 9, get_value_method)(target, score, &value) != S_OK || value != unset)
		fail(24);
	/* A new value tells the callback, with the object as sender. */
	if (METHOD(target, 7, set_value_method)(target, score, box(7)) != S_OK || changes != 1 || last_old != 5 || last_new != 7 ||
		identity(last_sender) != identity(target) || identity(last_property) != identity(score))
		fail(25);
	if (METHOD(target, 6, get_value_method)(target, score, &value) != S_OK || unbox(value) != 7 ||
		METHOD(target, 9, get_value_method)(target, score, &value) != S_OK || unbox(value) != 7 ||
		METHOD(target, 10, get_value_method)(target, score, &value) != S_OK || unbox(value) != 7)
		fail(26);
	/* An equal value in a new box changes nothing. */
	if (METHOD(target, 7, set_value_method)(target, score, box(7)) != S_OK || changes != 1)
		fail(27);
	/* A string does not fit a property of Int32. */
	object *text = NULL;
	METHOD(values, 18, HRESULT (WINAPI *)(object *, void *, object **))(values, string(L"seven"), &text);
	if (!text || SUCCEEDED(METHOD(target, 7, set_value_method)(target, score, text)) || changes != 1 ||
		METHOD(target, 6, get_value_method)(target, score, &value) != S_OK || unbox(value) != 7)
		fail(28);
	/* ClearValue returns to the default, and tells the callback. */
	if (METHOD(target, 8, put_method)(target, score) != S_OK || changes != 2 || last_old != 7 || last_new != 5 ||
		METHOD(target, 9, get_value_method)(target, score, &value) != S_OK || value != unset ||
		METHOD(target, 6, get_value_method)(target, score, &value) != S_OK || unbox(value) != 5)
		fail(29);
	/* Setting UnsetValue clears the value as well. */
	if (METHOD(target, 7, set_value_method)(target, score, box(9)) != S_OK || changes != 3 ||
		METHOD(target, 7, set_value_method)(target, score, unset) != S_OK || changes != 4 || last_new != 5 ||
		METHOD(target, 9, get_value_method)(target, score, &value) != S_OK || value != unset)
		fail(30);
	/* A default made by a callback is made once for each object. */
	if (METHOD(metadatas, 8, HRESULT (WINAPI *)(object *, object *, object **))(metadatas, (object *)&make_default_handler, &made_metadata) !=
		S_OK || !made_metadata) {
		fail(31);
		return;
	}
	object *made_property = register_property(L"Made", L"Object", 0, made_metadata, FALSE), *first = NULL, *second = NULL;
	if (!made_property || METHOD(target, 6, get_value_method)(target, made_property, &first) != S_OK || unbox(first) != 42 ||
		METHOD(target, 6, get_value_method)(target, made_property, &second) != S_OK || second != first || made_defaults != 1)
		fail(32);
	object *other = new_object();
	if (!other || METHOD(other, 6, get_value_method)(other, made_property, &second) != S_OK || second == first || made_defaults != 2)
		fail(33);
	/* An attached property, without metadata: its default is null, and any value fits. */
	object *attached = register_property(L"Row", L"Test.Row", 2, NULL, TRUE);
	if (!attached || METHOD(target, 6, get_value_method)(target, attached, &value) != S_OK || value ||
		METHOD(target, 7, set_value_method)(target, attached, text) != S_OK ||
		METHOD(target, 6, get_value_method)(target, attached, &value) != S_OK || value != text)
		fail(34);
	/* An object of the UI thread has that thread's dispatcher. */
	object *dispatcher = NULL;
	if (METHOD(target, 11, object_method)(target, &dispatcher) != S_OK || !dispatcher)
		fail(35);
	/* A composed object answers through the app's. */
	object *factory = class_statics(L"Windows.UI.Xaml.DependencyObject", &dependency_object_factory), *instance = NULL;
	composed.table = composed_table;
	composed.refs = 1;
	if (!factory || METHOD(factory, 6, HRESULT (WINAPI *)(object *, object *, object **, object **))(factory, (object *)&composed,
		&composed.inner, &instance) != S_OK || !composed.inner || identity(instance) != (object *)&composed)
		fail(36);
	else if (METHOD(instance, 7, set_value_method)(instance, score, box(11)) != S_OK || identity(last_sender) != (object *)&composed ||
		METHOD(instance, 6, get_value_method)(instance, score, &value) != S_OK || unbox(value) != 11)
		fail(37);
	/* Other threads. */
	HANDLE thread = CreateThread(NULL, 0, other_thread, target, 0, NULL);
	DWORD code = 99;
	if (!thread || WaitForSingleObject(thread, 5000) != WAIT_OBJECT_0 || !GetExitCodeThread(thread, &code) || code)
		fail(40 + (int)code);
	(void)checked;
}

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
static HRESULT WINAPI override_ignored(object *self, object *arguments) { return S_OK; }

static HRESULT WINAPI on_launched(object *self, object *arguments)
{
	object *app = NULL;
	++launched;
	check_properties();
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
	if (!factory || METHOD(factory, 6, HRESULT (WINAPI *)(object *, object *, object **, object **))(factory, (object *)&the_app,
		&the_app.inner, &instance) != S_OK)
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
