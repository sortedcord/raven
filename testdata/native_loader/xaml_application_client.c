// A XAML app as Visual Studio's templates write one, in C. Its entry calls Application.Start, whose callback makes the app's application
// by composition: the app's object is the outer one and overrides OnLaunched, and Raven's is the inner one. OnLaunched comes with the
// arguments of a launch on the thread of the app's view, and finds Window.Current there, over the view's core window: it sets the window's
// content, listens to its SizeChanged, activates it, resizes it and ends the app with Application.Exit, after which Start returns.
// Window.Current is null on other threads, and the window's members refuse them. The theme is Dark until the app is activated, and fixed
// from then on. A SwapChainBackgroundPanel is the window's content, with its native interface, which refuses other threads; the app
// ends from the third frame of CompositionTarget.Rendering, whose arguments' RenderingTime moves on. The exit code names the first check
// that failed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__declspec(dllimport) HRESULT WINAPI RoInitialize(int type);
__declspec(dllimport) HRESULT WINAPI RoGetActivationFactory(void *name, const GUID *iid, void **factory);
__declspec(dllimport) HRESULT WINAPI WindowsCreateString(const WCHAR *text, UINT32 length, void **string);
__declspec(dllimport) HRESULT WINAPI WindowsDeleteString(void *string);
__declspec(dllimport) HRESULT WINAPI RoActivateInstance(void *name, void *out);

/* An interface pointer seen as its table of methods; the first six are IInspectable's. */
typedef struct {
	void **table;
} object;

#define METHOD(self, index, type) ((type)((object *)(self))->table[index])

typedef ULONG (WINAPI *release_method)(object *);
typedef HRESULT (WINAPI *query_method)(object *, const GUID *, void **);
typedef HRESULT (WINAPI *object_method)(object *, object **);
typedef HRESULT (WINAPI *put_method)(object *, object *);
typedef HRESULT (WINAPI *event_method)(object *, object *, INT64 *);
typedef HRESULT (WINAPI *number_method)(object *, INT32 *);
typedef HRESULT (WINAPI *set_number_method)(object *, INT32);
typedef HRESULT (WINAPI *plain_method)(object *);

static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const GUID application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID application = {0x74b861a1, 0x7487, 0x46a9, {0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5}};
static const GUID application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const GUID initialization_parameters = {0x751b792e, 0x5772, 0x4488, {0x8b, 0x87, 0xf5, 0x47, 0xfa, 0xa6, 0x44, 0x74}};
static const GUID window_statics = {0x93328409, 0x4ea1, 0x4afa, {0x83, 0xdc, 0x0c, 0x4e, 0x73, 0xe8, 0x8b, 0xb1}};
static const GUID core_window_static = {0x4d239005, 0x3c2a, 0x41b1, {0x90, 0x22, 0x53, 0x6b, 0xb9, 0xcf, 0x93, 0xb1}};
static const GUID core_window_interop = {0x45d64a29, 0xa63e, 0x4cb6, {0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f}};
static const GUID activated_arguments = {0xcf651713, 0xcd08, 0x4fd8, {0xb6, 0x97, 0xa2, 0x81, 0xb6, 0x54, 0x4e, 0x2e}};
static const GUID launch_arguments = {0xfbc93e26, 0xa14a, 0x4b4f, {0x82, 0xb0, 0x33, 0xbe, 0xd9, 0x20, 0xaf, 0x52}};

#define NOT_SUPPORTED ((HRESULT)0x80131515)
#define LIGHT 0
#define DARK 1

static const GUID composition_target_statics = {0x2b1af03d, 0x1ed2, 0x4b59, {0xbd, 0x00, 0x75, 0x94, 0xee, 0x92, 0x83, 0x2b}};
static const GUID rendering_arguments = {0x5bf7d30d, 0x9748, 0x4aed, {0x83, 0x80, 0xd7, 0x89, 0x0e, 0xb7, 0x76, 0xa0}};
static const GUID swap_chain_native = {0x43bebd4e, 0xadd5, 0x4035, {0x8f, 0x85, 0x56, 0x08, 0xd0, 0x8e, 0x9d, 0xc9}};
static const GUID ui_element = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};

static int failed, initialized, launched, sized, frames;
static INT64 last_time = -1, rendering_token;
static object *targets;
static DWORD view_thread;
static object *statics, *windows, *window_seen;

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

static BOOL same(const GUID *left, const GUID *right) { return !memcmp(left, right, sizeof *left); }

static object *identity(object *any)
{
	object *found = NULL;
	if (any && METHOD(any, 0, query_method)(any, &unknown, (void **)&found) == S_OK)
		METHOD(found, 2, release_method)(found);
	return found;
}

static HRESULT WINAPI no_iids(object *self, ULONG *count, GUID **iids)
{
	*count = 0;
	*iids = NULL;
	return S_OK;
}

static HRESULT WINAPI base_trust(object *self, int *level)
{
	*level = 0;
	return S_OK;
}

/* The app's application: its own object, the outer one, answers IUnknown, IInspectable and IApplicationOverrides, and passes every other
 * interface to the inner object it was given. */
struct app {
	void **table;
	void **overrides_table;
	LONG refs;
	object *inner;
};

static struct app the_app;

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

/* The app's class name, which a composed application's own interfaces give as the whole's. */
static int named;

static HRESULT WINAPI app_name(object *self, void **name)
{
	++named;
	*name = NULL;
	return S_OK;
}

static void *app_table[] = {app_query, app_add, app_release, no_iids, app_name, base_trust};

static HRESULT WINAPI override_ignored(object *self, object *arguments) { return S_OK; }

static HRESULT WINAPI override_activated(object *self, object *arguments)
{
	fail(30);
	return S_OK;
}

static HRESULT WINAPI on_size(object *self, object *sender, object *arguments);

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

static void *size_table[] = {delegate_query, delegate_add, delegate_release, on_size};
static struct delegate size_handler = {size_table, 1};

static HRESULT WINAPI on_size(object *self, object *sender, object *arguments)
{
	if (sender != window_seen || !arguments)
		fail(31);
	++sized;
	return S_OK;
}

static HRESULT WINAPI on_rendering(object *self, object *sender, object *arguments);
static void *rendering_table[] = {delegate_query, delegate_add, delegate_release, on_rendering};
static struct delegate rendering_handler = {rendering_table, 1};
static void end_app(void);

/* Each frame comes on the view's thread, with a null sender and a later RenderingTime; the third ends the app. */
static HRESULT WINAPI on_rendering(object *self, object *sender, object *arguments)
{
	object *rendering = NULL;
	INT64 time = -1;
	if (GetCurrentThreadId() != view_thread || sender || !arguments ||
		METHOD(arguments, 0, query_method)(arguments, &rendering_arguments, (void **)&rendering) != S_OK ||
		METHOD(rendering, 6, HRESULT (WINAPI *)(object *, INT64 *))(rendering, &time) != S_OK || time < 0 || time <= last_time)
		fail(50);
	last_time = time;
	if (++frames == 3) {
		if (METHOD(targets, 7, HRESULT (WINAPI *)(object *, INT64))(targets, rendering_token) != S_OK)
			fail(51);
		end_app();
	}
	return S_OK;
}

/* The native interface of a swap chain panel belongs to its thread. */
static DWORD WINAPI native_thread(void *native)
{
	return METHOD(native, 3, HRESULT (WINAPI *)(object *, object *))((object *)native, NULL) == RPC_E_WRONG_THREAD ? 0 : 1;
}

/* Window.Current on another thread is null, and the window's content is refused there. */
static DWORD WINAPI other_thread(void *window)
{
	object *found = (object *)1, *content = NULL;
	if (METHOD(windows, 6, object_method)(windows, &found) != S_OK || found)
		return 1;
	if (METHOD(window, 8, object_method)((object *)window, &content) != RPC_E_WRONG_THREAD)
		return 2;
	return 0;
}

/* Ends the app, so that a failed check is reported by Start returning rather than by the app waiting forever. */
static void end_app(void)
{
	object *app = NULL;
	if (METHOD(statics, 6, object_method)(statics, &app) == S_OK && app)
		METHOD(app, 17, plain_method)(app);
}

static HRESULT WINAPI on_launched(object *self, object *arguments)
{
	object *launch = NULL, *activated = NULL, *window = NULL, *core = NULL, *core_statics, *for_thread = NULL, *interop = NULL;
	object *content = NULL;
	INT32 kind = -1, theme = -1;
	INT64 token;
	if (launched++ || !initialized)
		fail(20);
	if (GetCurrentThreadId() != view_thread)
		fail(21);
	/* The arguments of a launch. */
	if (!arguments || METHOD(arguments, 0, query_method)(arguments, &launch_arguments, (void **)&launch) != S_OK ||
		METHOD(arguments, 0, query_method)(arguments, &activated_arguments, (void **)&activated) != S_OK ||
		METHOD(activated, 6, number_method)(activated, &kind) != S_OK || kind != 0)
		fail(22);
	/* The window of this thread, over the core window of the view. */
	if (METHOD(windows, 6, object_method)(windows, &window) != S_OK || !window) {
		fail(23);
		end_app();
		return S_OK;
	}
	window_seen = window;
	core_statics = class_statics(L"Windows.UI.Core.CoreWindow", &core_window_static);
	if (METHOD(window, 10, object_method)(window, &core) != S_OK || !core || !core_statics ||
		METHOD(core_statics, 6, object_method)(core_statics, &for_thread) != S_OK || identity(for_thread) != identity(core))
		fail(24);
	/* Content is kept as it is given. */
	if (METHOD(window, 8, object_method)(window, &content) != S_OK || content)
		fail(25);
	if (METHOD(window, 9, put_method)(window, (object *)&size_handler) != S_OK ||
		METHOD(window, 8, object_method)(window, &content) != S_OK || content != (object *)&size_handler)
		fail(26);
	if (METHOD(window, 16, event_method)(window, (object *)&size_handler, &token) != S_OK || METHOD(window, 20, plain_method)(window) != S_OK)
		fail(27);
	/* The theme is fixed once the app runs. */
	object *app = NULL;
	METHOD(statics, 6, object_method)(statics, &app);
	if (!app || METHOD(app, 10, set_number_method)(app, LIGHT) != NOT_SUPPORTED || METHOD(app, 9, number_method)(app, &theme) != S_OK ||
		theme != DARK)
		fail(28);
	/* Other threads have no window. */
	HANDLE thread = CreateThread(NULL, 0, other_thread, window, 0, NULL);
	DWORD code = 99;
	if (!thread || WaitForSingleObject(thread, 5000) != WAIT_OBJECT_0 || !GetExitCodeThread(thread, &code) || code)
		fail(40 + (int)code);
	/* A resize reaches the window's SizeChanged handlers, with the window as sender. */
	HWND handle = NULL;
	if (core && METHOD(core, 0, query_method)(core, &core_window_interop, (void **)&interop) == S_OK)
		METHOD(interop, 3, HRESULT (WINAPI *)(object *, HWND *))(interop, &handle);
	if (!handle || !SetWindowPos(handle, NULL, 0, 0, 500, 400, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
		fail(29);
	/* A swap chain panel as the window's content: its native interface takes a swap chain, or none, on this thread only. */
	void *panel_name = NULL;
	object *panel = NULL, *panel_ui = NULL, *native = NULL;
	WindowsCreateString(L"Windows.UI.Xaml.Controls.SwapChainBackgroundPanel", 49, &panel_name);
	if (RoActivateInstance(panel_name, &panel) != S_OK || !panel || METHOD(panel, 0, query_method)(panel, &ui_element, (void **)&panel_ui) != S_OK ||
		METHOD(window, 9, put_method)(window, panel_ui) != S_OK || METHOD(panel, 0, query_method)(panel, &swap_chain_native, (void **)&native) != S_OK ||
		METHOD(native, 3, HRESULT (WINAPI *)(object *, object *))(native, NULL) != S_OK)
		fail(52);
	thread = native ? CreateThread(NULL, 0, native_thread, native, 0, NULL) : NULL;
	code = 99;
	if (!thread || WaitForSingleObject(thread, 5000) != WAIT_OBJECT_0 || !GetExitCodeThread(thread, &code) || code)
		fail(53);
	/* The frames end the app, through Application.Exit. */
	targets = class_statics(L"Windows.UI.Xaml.Media.CompositionTarget", &composition_target_statics);
	if (!targets || METHOD(targets, 6, event_method)(targets, (object *)&rendering_handler, &rendering_token) != S_OK) {
		fail(54);
		if (METHOD(app, 17, plain_method)(app) != S_OK)
			fail(32);
	}
	return S_OK;
}

static void *overrides_table[] = {app_query, app_add, app_release, no_iids, app_name, base_trust, override_activated, on_launched,
	override_ignored, override_ignored, override_ignored, override_ignored, override_ignored, override_ignored, override_ignored};

/* The initialization callback, on the view's thread: the app makes its application. */
static HRESULT WINAPI on_initialize(object *self, object *parameters)
{
	object *factory, *instance = NULL, *current = NULL, *checked = NULL;
	INT32 theme = -1;
	if (initialized++ || launched)
		fail(10);
	if (GetCurrentThreadId() != view_thread)
		fail(11);
	if (!parameters || METHOD(parameters, 0, query_method)(parameters, &initialization_parameters, (void **)&checked) != S_OK)
		fail(12);
	factory = class_statics(L"Windows.UI.Xaml.Application", &application_factory);
	the_app.table = app_table;
	the_app.overrides_table = overrides_table;
	the_app.refs = 1;
	if (!factory ||
		METHOD(factory, 6, HRESULT (WINAPI *)(object *, object *, object **, object **))(factory, (object *)&the_app, &the_app.inner,
			&instance) != S_OK || !the_app.inner || !instance) {
		fail(13);
		return S_OK;
	}
	/* The instance and Application.Current are the app's object. */
	if (identity(instance) != (object *)&the_app.table || METHOD(statics, 6, object_method)(statics, &current) != S_OK ||
		identity(current) != (object *)&the_app.table)
		fail(14);
	/* The class name of the whole is the app's. */
	void *name = NULL;
	if (METHOD(instance, 4, HRESULT (WINAPI *)(object *, void **))(instance, &name) != S_OK || named != 1)
		fail(17);
	/* The inner object answers IApplication itself. */
	object *own = NULL;
	if (METHOD(the_app.inner, 0, query_method)(the_app.inner, &application, (void **)&own) != S_OK || !own)
		fail(15);
	/* Dark, until the app chooses another while it starts. */
	if (METHOD(instance, 9, number_method)(instance, &theme) != S_OK || theme != DARK ||
		METHOD(instance, 10, set_number_method)(instance, LIGHT) != S_OK || METHOD(instance, 9, number_method)(instance, &theme) != S_OK ||
		theme != LIGHT || METHOD(instance, 10, set_number_method)(instance, DARK) != S_OK)
		fail(16);
	return S_OK;
}

static void *initialize_table[] = {delegate_query, delegate_add, delegate_release, on_initialize};
static struct delegate initialize_handler = {initialize_table, 1};

int raven_entry(void)
{
	object *current = (object *)1, *window = (object *)1;
	if (FAILED(RoInitialize(0)))
		return 1;
	statics = class_statics(L"Windows.UI.Xaml.Application", &application_statics);
	windows = class_statics(L"Windows.UI.Xaml.Window", &window_statics);
	if (!statics || !windows)
		return 2;
	/* Before Start there is neither an application nor a window. */
	if (METHOD(statics, 6, object_method)(statics, &current) != S_OK || current ||
		METHOD(windows, 6, object_method)(windows, &window) != S_OK || window)
		return 3;
	if (METHOD(statics, 7, put_method)(statics, NULL) != E_INVALIDARG)
		return 4;
	view_thread = GetCurrentThreadId();
	if (METHOD(statics, 7, put_method)(statics, (object *)&initialize_handler) != S_OK)
		return 5;
	if (failed)
		return failed;
	if (initialized != 1 || launched != 1)
		return 6;
	if (!sized)
		return 7;
	if (frames != 3)
		return 55;
	/* The window went with the view; the application stays. */
	window = (object *)1;
	if (METHOD(windows, 6, object_method)(windows, &window) != S_OK || window)
		return 8;
	if (METHOD(statics, 6, object_method)(statics, &current) != S_OK || identity(current) != (object *)&the_app.table)
		return 9;
	return 0;
}
