// The element tree of Windows 8 XAML as an app builds it in code, in C, from its OnLaunched on the UI thread: grids made alone and by
// composition, their properties with the documented defaults, set and read through the element's own methods and through the dependency
// property identifiers, a panel's Children making elements its children (and refusing an element that already has a parent, or anything
// that is not an element), its views and iterators, and Grid's attached properties. Methods not implemented answer E_NOTIMPL, also when
// called from 32-bit code with structures passed by value, which must leave the stack as it was. The exit code names the first check that
// failed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__declspec(dllimport) HRESULT WINAPI RoInitialize(int type);
__declspec(dllimport) HRESULT WINAPI RoGetActivationFactory(void *name, const GUID *iid, void **factory);
__declspec(dllimport) HRESULT WINAPI RoActivateInstance(void *name, void **instance);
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
typedef HRESULT (WINAPI *double_method)(object *, double *);
typedef HRESULT (WINAPI *set_double_method)(object *, double);
typedef HRESULT (WINAPI *number_method)(object *, INT32 *);
typedef HRESULT (WINAPI *set_number_method)(object *, INT32);
typedef HRESULT (WINAPI *flag_method)(object *, BYTE *);
typedef HRESULT (WINAPI *string_method)(object *, void **);
typedef HRESULT (WINAPI *set_string_method)(object *, void *);
typedef HRESULT (WINAPI *event_method)(object *, object *, INT64 *);
typedef HRESULT (WINAPI *get_value_method)(object *, object *, object **);
typedef HRESULT (WINAPI *create_method)(object *, object *, object **, object **);

struct thickness {
	double left, top, right, bottom;
};

struct size {
	FLOAT width, height;
};

struct rect {
	FLOAT x, y, width, height;
};

static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const GUID application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const GUID dependency_object = {0x5c526665, 0xf60e, 0x4912, {0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d}};
static const GUID dependency_object_factory = {0x9a03af92, 0x7d8a, 0x4937, {0x88, 0x4f, 0xec, 0xf3, 0x4f, 0xe0, 0x2a, 0xcb}};
static const GUID ui_element = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
static const GUID framework_element = {0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};
static const GUID framework_element_statics = {0x48383032, 0xfbeb, 0x4f8a, {0xae, 0xd2, 0xee, 0x21, 0xfb, 0x27, 0xa5, 0x7b}};
static const GUID panel = {0xa50a4bbd, 0x8361, 0x469c, {0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf}};
static const GUID grid = {0xfd104460, 0x2e15, 0x4ba3, {0x8b, 0x8f, 0xfa, 0x69, 0x3a, 0x41, 0x61, 0xe9}};
static const GUID grid_statics = {0x64fe2e9f, 0xf951, 0x42b6, {0xa9, 0xce, 0xbb, 0x17, 0x9a, 0xf1, 0x15, 0x95}};
static const GUID grid_factory = {0xae814041, 0xc531, 0x43b4, {0xbf, 0x99, 0x12, 0xf5, 0x06, 0xf7, 0xb0, 0x1c}};
static const GUID reference_thickness = {0xa19f7ba8, 0xd8cd, 0x5df2, {0xab, 0x44, 0xfe, 0xfd, 0x26, 0x64, 0x44, 0x84}};
static const GUID vector_view_element = {0xf3864c10, 0x14a4, 0x5516, {0xb1, 0xd9, 0x63, 0xb6, 0x57, 0x94, 0x29, 0xb1}};
static const GUID iterable_element = {0x42e26ae1, 0xd357, 0x57e8, {0xbb, 0x48, 0xf7, 0x5c, 0x9f, 0xf6, 0x9d, 0x91}};
static const GUID iterator_element = {0x1d1f9d60, 0xd53b, 0x57f7, {0xb1, 0x44, 0x8f, 0x7c, 0x48, 0x78, 0x46, 0xe8}};
static const GUID property_value = {0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};

static int failed;
static object *statics;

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

static BOOL same(const GUID *left, const GUID *right) { return !memcmp(left, right, sizeof *left); }

static object *new_grid(void)
{
	void *name = string(L"Windows.UI.Xaml.Controls.Grid");
	object *made = NULL;
	RoActivateInstance(name, (void **)&made);
	WindowsDeleteString(name);
	return made;
}

/* A grid the app composes: its own outer object passes everything to the inner one. */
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
static HRESULT WINAPI on_loaded(struct delegate *self, object *sender, object *arguments) { return S_OK; }

static void *loaded_table[] = {delegate_query, delegate_add, delegate_release, on_loaded};
static struct delegate loaded_handler = {loaded_table, 1};

#ifdef __i386__
/* How far the stack pointer moved over a stdcall method that takes the object and four words: a callee that takes off another count of
 * words leaves it moved, which a caller with a frame pointer would not notice. */
static int stack_moved(object *self, size_t slot, UINT32 first, UINT32 second, UINT32 third, UINT32 fourth, int words)
{
	int moved;
	void *method = self->table[slot];
	__asm__ volatile("movl %%esp, %%esi\n\t"
		"cmpl $4, %7\n\t"
		"jne 1f\n\t"
		"pushl %6\n\t"
		"pushl %5\n\t"
		"1:\n\t"
		"pushl %4\n\t"
		"pushl %3\n\t"
		"pushl %2\n\t"
		"call *%1\n\t"
		"movl %%esp, %0\n\t"
		"subl %%esi, %0\n\t"
		"movl %%esi, %%esp\n\t"
		: "=&a"(moved)
		: "m"(method), "m"(self), "m"(first), "m"(second), "m"(third), "m"(fourth), "m"(words)
		: "ecx", "edx", "esi", "memory", "cc");
	return moved;
}
#endif

static DWORD WINAPI other_thread(void *element)
{
	double width;
	return METHOD(element, 15, double_method)((object *)element, &width) == RPC_E_WRONG_THREAD ? 0 : 1;
}

static void check_defaults(object *root)
{
	object *ui = as(root, &ui_element), *framework = as(root, &framework_element);
	double value = 0;
	INT32 number = -1;
	BYTE flag = 0;
	struct thickness margin = {9, 9, 9, 9};
	void *name = NULL;
	object *parent = (object *)1;
	if (!ui || !framework || !as(root, &panel) || !as(root, &grid) || !as(root, &dependency_object)) {
		fail(20);
		return;
	}
	if (METHOD(ui, 9, double_method)(ui, &value) != S_OK || value != 1 || METHOD(ui, 21, number_method)(ui, &number) != S_OK || number != 0 ||
		METHOD(ui, 19, flag_method)(ui, &flag) != S_OK || !flag)
		fail(21);
	if (METHOD(framework, 15, double_method)(framework, &value) != S_OK || value == value ||
		METHOD(framework, 19, double_method)(framework, &value) != S_OK || value != 0 ||
		METHOD(framework, 21, double_method)(framework, &value) != S_OK || value < 1e308 ||
		METHOD(framework, 27, number_method)(framework, &number) != S_OK || number != 3)
		fail(22);
	if (METHOD(framework, 31, HRESULT (WINAPI *)(object *, struct thickness *))(framework, &margin) != S_OK || margin.left || margin.top ||
		margin.right || margin.bottom)
		fail(23);
	if (METHOD(framework, 33, string_method)(framework, &name) != S_OK || WindowsGetStringRawBuffer(name, NULL)[0] ||
		METHOD(framework, 40, object_method)(framework, &parent) != S_OK || parent)
		fail(24);
}

static void check_properties(object *root)
{
	object *framework = as(root, &framework_element), *dependency = as(root, &dependency_object), *ui = as(root, &ui_element);
	object *properties = class_statics(L"Windows.UI.Xaml.FrameworkElement", &framework_element_statics);
	object *width = NULL, *margin_property = NULL, *value = NULL, *box = NULL;
	double number = 0;
	INT32 visibility = -1;
	struct thickness margin = {1, 2, 3, 4}, read = {0};
	void *name = NULL;
	if (!properties || METHOD(properties, 10, object_method)(properties, &width) != S_OK || !width ||
		METHOD(properties, 18, object_method)(properties, &margin_property) != S_OK || !margin_property) {
		fail(30);
		return;
	}
	/* A width set by the element's method is the value of WidthProperty. */
	if (METHOD(framework, 16, set_double_method)(framework, 120) != S_OK || METHOD(framework, 15, double_method)(framework, &number) != S_OK ||
		number != 120 || METHOD(dependency, 6, get_value_method)(dependency, width, &value) != S_OK ||
		!(box = as(value, &property_value)) || METHOD(box, 16, double_method)(box, &number) != S_OK || number != 120)
		fail(31);
	/* A margin is boxed as IReference<Thickness>. */
	value = NULL;
	if (METHOD(framework, 32, HRESULT (WINAPI *)(object *, struct thickness))(framework, margin) != S_OK ||
		METHOD(framework, 31, HRESULT (WINAPI *)(object *, struct thickness *))(framework, &read) != S_OK || read.left != 1 || read.top != 2 ||
		read.right != 3 || read.bottom != 4 || METHOD(dependency, 9, get_value_method)(dependency, margin_property, &value) != S_OK ||
		!(box = as(value, &reference_thickness)) || METHOD(box, 6, HRESULT (WINAPI *)(object *, struct thickness *))(box, &read) != S_OK ||
		read.bottom != 4)
		fail(32);
	if (METHOD(ui, 22, set_number_method)(ui, 1) != S_OK || METHOD(ui, 21, number_method)(ui, &visibility) != S_OK || visibility != 1)
		fail(33);
	if (METHOD(framework, 34, set_string_method)(framework, string(L"LayoutRoot")) != S_OK ||
		METHOD(framework, 33, string_method)(framework, &name) != S_OK || lstrcmpW(WindowsGetStringRawBuffer(name, NULL), L"LayoutRoot"))
		fail(34);
	INT64 token = 0;
	if (METHOD(framework, 43, event_method)(framework, (object *)&loaded_handler, &token) != S_OK ||
		METHOD(framework, 44, HRESULT (WINAPI *)(object *, INT64))(framework, token) != S_OK)
		fail(35);
	/* UIElement's routed events keep their handlers: KeyUp, the first, and ManipulationCompleted, the last. */
	INT64 key_token = 0, manipulation_token = 0;
	if (METHOD(ui, 41, event_method)(ui, (object *)&loaded_handler, &key_token) != S_OK ||
		METHOD(ui, 89, event_method)(ui, (object *)&loaded_handler, &manipulation_token) != S_OK || !key_token || !manipulation_token ||
		METHOD(ui, 42, HRESULT (WINAPI *)(object *, INT64))(ui, key_token) != S_OK ||
		METHOD(ui, 90, HRESULT (WINAPI *)(object *, INT64))(ui, manipulation_token) != S_OK)
		fail(38);
	/* A method that is not implemented says so, and leaves a 32-bit caller's stack as it was. */
	struct size available = {100, 100};
	struct rect final = {0, 0, 100, 100};
	if (METHOD(ui, 91, HRESULT (WINAPI *)(object *, struct size))(ui, available) != E_NOTIMPL ||
		METHOD(ui, 92, HRESULT (WINAPI *)(object *, struct rect))(ui, final) != E_NOTIMPL)
		fail(36);
#ifdef __i386__
	/* Measure takes a Size, two words; Arrange a Rect, four. */
	if (stack_moved(ui, 91, 0x42c80000, 0x42c80000, 0, 0, 2) || stack_moved(ui, 92, 0, 0, 0x42c80000, 0x42c80000, 4))
		fail(37);
#endif
}

static void check_children(object *root)
{
	object *panel_face = as(root, &panel), *children = NULL, *child = new_grid(), *other = new_grid(), *found = NULL, *parent = NULL;
	object *child_framework = as(child, &framework_element), *child_ui = as(child, &ui_element), *other_children = NULL;
	UINT32 size = 0, index = 99;
	BYTE contained = 0;
	if (!panel_face || METHOD(panel_face, 6, object_method)(panel_face, &children) != S_OK || !children || !child_ui || !other) {
		fail(50);
		return;
	}
	/* Appending makes the element the panel's child. */
	if (METHOD(children, 13, put_method)(children, child_ui) != S_OK || METHOD(children, 7, HRESULT (WINAPI *)(object *, UINT32 *))(children,
		&size) != S_OK || size != 1 || METHOD(child_framework, 40, object_method)(child_framework, &parent) != S_OK ||
		as(parent, &unknown) != as(root, &unknown))
		fail(51);
	if (METHOD(children, 9, HRESULT (WINAPI *)(object *, object *, UINT32 *, BYTE *))(children, child_ui, &index, &contained) != S_OK ||
		!contained || index != 0 || METHOD(children, 6, HRESULT (WINAPI *)(object *, UINT32, object **))(children, 0, &found) != S_OK ||
		as(found, &unknown) != as(child, &unknown))
		fail(52);
	/* An element with a parent is refused, here and in another panel; so is anything that is not an element. */
	object *other_panel = as(other, &panel), *plain = NULL, *factory = class_statics(L"Windows.UI.Xaml.DependencyObject",
		&dependency_object_factory), *inner = NULL;
	if (METHOD(other_panel, 6, object_method)(other_panel, &other_children) != S_OK || !other_children ||
		METHOD(children, 13, put_method)(children, child_ui) != E_INVALIDARG ||
		METHOD(other_children, 13, put_method)(other_children, child_ui) != E_INVALIDARG)
		fail(53);
	if (!factory || METHOD(factory, 6, create_method)(factory, NULL, &inner, &plain) != S_OK ||
		METHOD(children, 13, put_method)(children, plain) != E_INVALIDARG)
		fail(54);
	/* Views and iterators hold the children. */
	object *view = NULL, *iterator = NULL, *current = NULL;
	if (METHOD(children, 8, object_method)(children, &view) != S_OK || !as(view, &vector_view_element) ||
		METHOD(view, 7, HRESULT (WINAPI *)(object *, UINT32 *))(view, &size) != S_OK || size != 1)
		fail(55);
	object *iterable = as(children, &iterable_element);
	BYTE has = 0;
	if (!iterable || METHOD(iterable, 6, object_method)(iterable, &iterator) != S_OK || !as(iterator, &iterator_element) ||
		METHOD(iterator, 7, flag_method)(iterator, &has) != S_OK || !has || METHOD(iterator, 6, object_method)(iterator, &current) != S_OK ||
		as(current, &unknown) != as(child, &unknown))
		fail(63);
	/* Taking the child out makes it no one's child. */
	parent = (object *)1;
	if (METHOD(children, 12, HRESULT (WINAPI *)(object *, UINT32))(children, 0) != S_OK ||
		METHOD(child_framework, 40, object_method)(child_framework, &parent) != S_OK || parent)
		fail(56);
	/* It may then go to the other panel. */
	if (METHOD(other_children, 13, put_method)(other_children, child_ui) != S_OK ||
		METHOD(child_framework, 40, object_method)(child_framework, &parent) != S_OK || as(parent, &unknown) != as(other, &unknown) ||
		METHOD(other_children, 15, plain_method)(other_children) != S_OK ||
		METHOD(child_framework, 40, object_method)(child_framework, &parent) != S_OK || parent)
		fail(57);
	/* An element the app composes is a child as any other. */
	object *grids = class_statics(L"Windows.UI.Xaml.Controls.Grid", &grid_factory), *instance = NULL;
	composed.table = composed_table;
	composed.refs = 1;
	if (!grids || METHOD(grids, 6, create_method)(grids, (object *)&composed, &composed.inner, &instance) != S_OK || !composed.inner ||
		as(instance, &unknown) != (object *)&composed)
		fail(58);
	else if (METHOD(children, 13, put_method)(children, as(instance, &ui_element)) != S_OK ||
		METHOD(as(instance, &framework_element), 40, object_method)(as(instance, &framework_element), &parent) != S_OK ||
		as(parent, &unknown) != as(root, &unknown))
		fail(59);
}

static void check_attached(void)
{
	object *grids = class_statics(L"Windows.UI.Xaml.Controls.Grid", &grid_statics), *child = new_grid(), *row = NULL, *value = NULL;
	object *framework = as(child, &framework_element), *box;
	INT32 number = -1;
	if (!grids || !framework || METHOD(grids, 6, object_method)(grids, &row) != S_OK || !row) {
		fail(60);
		return;
	}
	if (METHOD(grids, 7, HRESULT (WINAPI *)(object *, object *, INT32 *))(grids, framework, &number) != S_OK || number != 0 ||
		METHOD(grids, 13, HRESULT (WINAPI *)(object *, object *, INT32 *))(grids, framework, &number) != S_OK || number != 1)
		fail(61);
	if (METHOD(grids, 8, HRESULT (WINAPI *)(object *, object *, INT32))(grids, framework, 2) != S_OK ||
		METHOD(grids, 7, HRESULT (WINAPI *)(object *, object *, INT32 *))(grids, framework, &number) != S_OK || number != 2 ||
		METHOD(as(child, &dependency_object), 6, get_value_method)(as(child, &dependency_object), row, &value) != S_OK ||
		!(box = as(value, &property_value)) || METHOD(box, 11, number_method)(box, &number) != S_OK || number != 2)
		fail(62);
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
	object *app = NULL, *root = new_grid();
	++launched;
	if (!root)
		fail(19);
	else {
		check_defaults(root);
		check_properties(root);
		check_children(root);
		check_attached();
		HANDLE thread = CreateThread(NULL, 0, other_thread, as(root, &framework_element), 0, NULL);
		DWORD code = 99;
		if (!thread || WaitForSingleObject(thread, 5000) != WAIT_OBJECT_0 || !GetExitCodeThread(thread, &code) || code)
			fail(70);
	}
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
