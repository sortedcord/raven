// The live tree of Windows 8 XAML as an app sees it, in C: the window's content is a page holding a grid with a grid and a content control
// in it, whose content is another grid. Setting the content raises nothing at once; on the dispatcher's next turn Loaded is raised on
// each element, parent first, with the element as sender and a null OriginalSource. From the last Loaded handler the app takes a grid
// out, puts a new one in, empties the content control, and puts in and takes out another grid at once: in the same turn the first grid
// and the content hear Unloaded and the new grid Loaded, and the grid that came and went hears nothing. Emptying the window then unloads
// what is left, parent first. The exit code names the first check that failed.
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
typedef HRESULT (WINAPI *index_method)(object *, UINT32);
typedef HRESULT (WINAPI *event_method)(object *, object *, INT64 *);
typedef HRESULT (WINAPI *run_method)(object *, INT32, object *, object **);
typedef HRESULT (WINAPI *create_method)(object *, object *, object **, object **);

static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const GUID application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const GUID window_statics = {0x93328409, 0x4ea1, 0x4afa, {0x83, 0xdc, 0x0c, 0x4e, 0x73, 0xe8, 0x8b, 0xb1}};
static const GUID ui_element = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
static const GUID framework_element = {0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};
static const GUID panel = {0xa50a4bbd, 0x8361, 0x469c, {0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf}};
static const GUID element_vector = {0xb4c1e3ac, 0x8768, 0x5b9d, {0xa6, 0x61, 0xf6, 0x33, 0x30, 0xb8, 0x50, 0x7b}};
static const GUID content_control = {0xa26dd1dc, 0xcd44, 0x435c, {0xbe, 0x94, 0x01, 0xd6, 0x24, 0x1c, 0x23, 0x1c}};
static const GUID user_control = {0xa7a69ec9, 0xea35, 0x4679, {0xbf, 0x29, 0xf4, 0xf0, 0x92, 0x86, 0xd3, 0x14}};
static const GUID routed_arguments = {0x5c985ac6, 0xd802, 0x4b38, {0xa2, 0x23, 0xbf, 0x07, 0x0c, 0x43, 0xfe, 0xdf}};

/* IVector: RemoveAt and Append. ICoreDispatcher.RunAsync. IWindow: Content and Dispatcher. */
#define VECTOR_REMOVE 12
#define VECTOR_APPEND 13
#define DISPATCHER_RUN 8
#define WINDOW_PUT_CONTENT 9
#define WINDOW_DISPATCHER 11

static int failed;
static object *statics, *window;
/* What the handlers heard, a letter for the event and one for the element: Lp is the page's Loaded. */
static char heard[64];
static int heard_count;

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

static BOOL heard_is(const char *expected)
{
	return heard_count == lstrlenA(expected) && !memcmp(heard, expected, (size_t)heard_count);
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

/* A Loaded or Unloaded handler of one element. */
struct listener {
	void **table;
	LONG refs;
	char event, name;
	object *element;
	void (*then)(void);
};

static HRESULT WINAPI on_event(struct listener *self, object *sender, object *arguments)
{
	object *checked = as(arguments, &routed_arguments), *source = (object *)1;
	if (heard_count + 2 <= (int)sizeof heard) {
		heard[heard_count++] = self->event;
		heard[heard_count++] = self->name;
	}
	if (as(sender, &unknown) != as(self->element, &unknown))
		fail(50);
	if (!checked || METHOD(checked, 6, object_method)(checked, &source) != S_OK || source)
		fail(51);
	if (self->then)
		self->then();
	return S_OK;
}

static void *listener_table[] = {delegate_query, delegate_add, delegate_release, on_event};
static struct listener listeners[16];
static int listener_count;

static void listen(object *element, char name, void (*then_loaded)(void))
{
	object *framework = as(element, &framework_element);
	INT64 token;
	struct listener *loaded = &listeners[listener_count++], *unloaded = &listeners[listener_count++];
	*loaded = (struct listener){listener_table, 1, 'L', name, element, then_loaded};
	*unloaded = (struct listener){listener_table, 1, 'U', name, element, NULL};
	if (!framework || METHOD(framework, 43, event_method)(framework, (object *)loaded, &token) != S_OK ||
		METHOD(framework, 45, event_method)(framework, (object *)unloaded, &token) != S_OK)
		fail(11);
}

static object *children_of(object *element)
{
	object *the_panel = as(element, &panel), *children = NULL;
	if (!the_panel || METHOD(the_panel, 6, object_method)(the_panel, &children) != S_OK)
		return NULL;
	return as(children, &element_vector);
}

static object *the_page, *outer, *first, *holder, *content, *added, *passing;

/* Work for the dispatcher's next turn. */
static void post(struct delegate *work)
{
	object *dispatcher = NULL, *action = NULL;
	if (METHOD(window, WINDOW_DISPATCHER, object_method)(window, &dispatcher) != S_OK ||
		METHOD(dispatcher, DISPATCHER_RUN, run_method)(dispatcher, 0, (object *)work, &action) != S_OK)
		fail(12);
}

static HRESULT WINAPI on_last_check(struct delegate *self)
{
	object *app = NULL;
	/* What was left heard Unloaded, parent first: the page, the outer grid, the content control, the added grid. */
	if (!failed && !heard_is("LpLoLfLhLcUfLaUcUpUoUhUa"))
		fail(40);
	if (METHOD(statics, 6, object_method)(statics, &app) == S_OK && app)
		METHOD(app, 17, plain_method)(app);
	return S_OK;
}

static void *last_check_table[] = {delegate_query, delegate_add, delegate_release, on_last_check};
static struct delegate last_check = {last_check_table, 1};

static HRESULT WINAPI on_check(struct delegate *self)
{
	/* In the turn of the last Loaded, the first grid and the content left and the added grid came; the passing grid heard nothing. */
	if (!heard_is("LpLoLfLhLcUfLaUc"))
		fail(30);
	if (METHOD(window, WINDOW_PUT_CONTENT, put_method)(window, NULL) != S_OK || heard_count != 16)
		fail(31);
	post(&last_check);
	return S_OK;
}

static void *check_table[] = {delegate_query, delegate_add, delegate_release, on_check};
static struct delegate check = {check_table, 1};

/* The content's Loaded, the last of the first turn: the app changes the tree. */
static void change_tree(void)
{
	object *children = children_of(outer), *control = as(holder, &content_control);
	if (!heard_is("LpLoLfLhLc"))
		fail(20);
	if (!children || METHOD(children, VECTOR_REMOVE, index_method)(children, 0) != S_OK ||
		METHOD(children, VECTOR_APPEND, put_method)(children, as(added, &ui_element)) != S_OK ||
		METHOD(control, 7, put_method)(control, NULL) != S_OK ||
		METHOD(children, VECTOR_APPEND, put_method)(children, as(passing, &ui_element)) != S_OK ||
		METHOD(children, 14, plain_method)(children) != S_OK)
		fail(21);
	/* Nothing is raised from inside the calls. */
	if (heard_count != 10)
		fail(22);
	post(&check);
}

static void build_tree(void)
{
	object *window_class = class_statics(L"Windows.UI.Xaml.Window", &window_statics);
	if (!window_class || METHOD(window_class, 6, object_method)(window_class, &window) != S_OK || !window) {
		fail(15);
		return;
	}
	the_page = activate(L"Windows.UI.Xaml.Controls.Page");
	outer = activate(L"Windows.UI.Xaml.Controls.Grid");
	first = activate(L"Windows.UI.Xaml.Controls.Grid");
	holder = activate(L"Windows.UI.Xaml.Controls.ContentControl");
	content = activate(L"Windows.UI.Xaml.Controls.Grid");
	added = activate(L"Windows.UI.Xaml.Controls.Grid");
	passing = activate(L"Windows.UI.Xaml.Controls.Grid");
	listen(the_page, 'p', NULL);
	listen(outer, 'o', NULL);
	listen(first, 'f', NULL);
	listen(holder, 'h', NULL);
	listen(content, 'c', change_tree);
	listen(added, 'a', NULL);
	listen(passing, 'x', NULL);
	object *children = children_of(outer), *user = as(the_page, &user_control), *control = as(holder, &content_control);
	if (!children || !user || !control || METHOD(user, 7, put_method)(user, as(outer, &ui_element)) != S_OK ||
		METHOD(children, VECTOR_APPEND, put_method)(children, as(first, &ui_element)) != S_OK ||
		METHOD(children, VECTOR_APPEND, put_method)(children, as(holder, &ui_element)) != S_OK ||
		METHOD(control, 7, put_method)(control, content) != S_OK)
		fail(13);
	/* A tree that is not the window's hears nothing; the window's hears nothing until the dispatcher's next turn. */
	if (METHOD(window, WINDOW_PUT_CONTENT, put_method)(window, as(the_page, &ui_element)) != S_OK || heard_count)
		fail(14);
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
	build_tree();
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
