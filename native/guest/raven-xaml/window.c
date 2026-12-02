/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Window: the window of the thread that runs a XAML app, over the core window of the app's view.
 *
 * - Window.Current is that window on the thread that runs the app, and null on any other thread, as on Windows. The window's methods
 *   answer RPC_E_WRONG_THREAD on another thread, as XAML's objects belong to the thread they were made on.
 * - Bounds, Visible, Dispatcher, Activate and Close are the core window's.
 * - Content is the element the app gives the window, the root of the live tree, whose elements hear Loaded and Unloaded (tree.c):
 *   nothing is laid out or drawn yet.
 * - Activated, Closed, SizeChanged and VisibilityChanged are the core window's events, raised with the window as their sender and the core
 *   window's arguments, which are the types XAML's handlers of these events take.
 * - Media.CompositionTarget.Rendering is raised once a frame on the UI thread while it has handlers, as its documentation says, with a
 *   null sender and a RenderingEventArgs whose RenderingTime is the time since the frames began (frame_render, which the view's run loop
 *   calls, application.c). SurfaceContentsLost keeps its handlers and is never raised: nothing of the device is lost here. */
#include "xaml.h"
#include "xaml_tables.h"

static const IID iid_window = {0x3276167d, 0xc9f6, 0x462d, {0x9d, 0xe2, 0xae, 0x4c, 0x1f, 0xd8, 0xc2, 0xe5}};
static const IID iid_window_statics = {0x93328409, 0x4ea1, 0x4afa, {0x83, 0xdc, 0x0c, 0x4e, 0x73, 0xe8, 0x8b, 0xb1}};
/* The handlers the window gives the core window's events: TypedEventHandler<CoreWindow, T> of each event's arguments. */
/* pinterface({9de1c534-6ae1-11e0-84e1-18a905bcc53f};rc(Windows.UI.Core.CoreWindow;{79b9d5f2-879e-4b89-b798-79e47598030c});
 * rc(Windows.UI.Core.WindowActivatedEventArgs;{179d65e7-4658-4cb6-aa13-41d094ea255e})) */
static const IID iid_core_activated_handler = {0x26a73b35, 0xa7f9, 0x52db, {0x88, 0xd6, 0x15, 0x72, 0x6d, 0xeb, 0x25, 0x23}};
/* ...;rc(Windows.UI.Core.CoreWindowEventArgs;{272b1ef3-c633-4da5-a26c-c6d0f56b29da})) */
static const IID iid_core_closed_handler = {0xd08e4f66, 0x3457, 0x57f2, {0xba, 0x0c, 0xcb, 0x34, 0x71, 0x33, 0xbd, 0x15}};
/* ...;rc(Windows.UI.Core.WindowSizeChangedEventArgs;{5a200ec7-0426-47dc-b86c-6f475915e451})) */
static const IID iid_core_size_handler = {0x318dbb67, 0x4089, 0x5690, {0x90, 0x40, 0x1d, 0x45, 0x4f, 0xb2, 0xf6, 0x86}};
/* ...;rc(Windows.UI.Core.VisibilityChangedEventArgs;{bf9918ea-d801-4564-a495-b1e84f8ad085})) */
static const IID iid_core_visibility_handler = {0x14b7f692, 0x5583, 0x52a1, {0xaa, 0x42, 0xfc, 0x18, 0x43, 0xc0, 0xf7, 0x48}};

/* The places of ICoreWindow's methods this window calls. */
enum {
	CORE_BOUNDS = 7,
	CORE_DISPATCHER = 9,
	CORE_VISIBLE = 17,
	CORE_ACTIVATE = 18,
	CORE_CLOSE = 19,
	CORE_ADD_ACTIVATED = 24,
	CORE_ADD_CLOSED = 30,
	CORE_ADD_SIZE_CHANGED = 54,
	CORE_ADD_VISIBILITY_CHANGED = 56,
};

/* The window's events, in the order of their forwarders. */
enum { EVENT_ACTIVATED, EVENT_CLOSED, EVENT_SIZE_CHANGED, EVENT_VISIBILITY_CHANGED, EVENTS };

static const size_t core_adds[EVENTS] = {CORE_ADD_ACTIVATED, CORE_ADD_CLOSED, CORE_ADD_SIZE_CHANGED, CORE_ADD_VISIBILITY_CHANGED};

struct window;

/* A handler of one of the core window's events, which raises the window's own. It does not hold the window: the window takes it off the
 * core window, and clears it, before it goes. */
struct forwarder {
	struct object base;
	struct window *window;
	size_t event;
};

struct window {
	struct object base;
	IUnknown *core;
	IUnknown *content;
	DWORD thread;
	struct handlers events[EVENTS];
	struct forwarder *forwarders[EVENTS];
	INT64 core_tokens[EVENTS];
};

struct rect {
	FLOAT x, y, width, height;
};

static struct window *current_window;

static void destroy_forwarder(struct object *base) {}

static HRESULT WINAPI forwarder_invoke(void *iface, IInspectable *sender, IInspectable *arguments)
{
	struct forwarder *self = (struct forwarder *)owner(iface);
	if (self->window)
		handlers_raise(&self->window->events[self->event], face_of(&self->window->base, 0), arguments);
	return S_OK;
}

TABLE(forwarder_table, 0, UNKNOWN, (const void *)forwarder_invoke);
static const struct face_iid activated_iids[] = {{&iid_core_activated_handler, 0}, {NULL, 0}};
static const struct face_iid closed_iids[] = {{&iid_core_closed_handler, 0}, {NULL, 0}};
static const struct face_iid size_iids[] = {{&iid_core_size_handler, 0}, {NULL, 0}};
static const struct face_iid visibility_iids[] = {{&iid_core_visibility_handler, 0}, {NULL, 0}};
static const struct kind forwarder_kinds[EVENTS] = {
	{"Window.Activated handler", L"", activated_iids, destroy_forwarder},
	{"Window.Closed handler", L"", closed_iids, destroy_forwarder},
	{"Window.SizeChanged handler", L"", size_iids, destroy_forwarder},
	{"Window.VisibilityChanged handler", L"", visibility_iids, destroy_forwarder},
};

static struct window *window_of(void *iface) { return (struct window *)owner(iface); }

static void destroy_window(struct object *base)
{
	struct window *self = (struct window *)base;
	for (size_t event = 0; event < EVENTS; ++event)
		handlers_clear(&self->events[event]);
	release(self->content);
	release(self->core);
}

static HRESULT WINAPI window_bounds(void *iface, struct rect *out)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return ((HRESULT (WINAPI *)(void *, struct rect *))method(self->core, CORE_BOUNDS))(self->core, out);
}

static HRESULT WINAPI window_visible(void *iface, boolean *out)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return ((HRESULT (WINAPI *)(void *, boolean *))method(self->core, CORE_VISIBLE))(self->core, out);
}

static HRESULT WINAPI window_content(void *iface, IUnknown **out)
{
	struct window *self = window_of(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	reference(*out = self->content);
	return S_OK;
}

static HRESULT WINAPI window_set_content(void *iface, IUnknown *content)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	IUnknown *old = self->content;
	reference(self->content = content);
	element_root(old ? element_from(old) : NULL, content ? element_from(content) : NULL);
	release(old);
	return S_OK;
}

static HRESULT WINAPI window_core_window(void *iface, IUnknown **out)
{
	struct window *self = window_of(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	reference(*out = self->core);
	return S_OK;
}

static HRESULT WINAPI window_dispatcher_method(void *iface, void **out)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return ((HRESULT (WINAPI *)(void *, void **))method(self->core, CORE_DISPATCHER))(self->core, out);
}

static HRESULT add_handler(void *iface, size_t event, void *handler, INT64 *token)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return handlers_add(&self->events[event], handler, token);
}

static HRESULT remove_handler(void *iface, size_t event, INT64 token)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return handlers_remove(&self->events[event], token);
}

static HRESULT WINAPI window_add_activated(void *iface, void *handler, INT64 *token) { return add_handler(iface, EVENT_ACTIVATED, handler, token); }
static HRESULT WINAPI window_remove_activated(void *iface, INT64 token) { return remove_handler(iface, EVENT_ACTIVATED, token); }
static HRESULT WINAPI window_add_closed(void *iface, void *handler, INT64 *token) { return add_handler(iface, EVENT_CLOSED, handler, token); }
static HRESULT WINAPI window_remove_closed(void *iface, INT64 token) { return remove_handler(iface, EVENT_CLOSED, token); }
static HRESULT WINAPI window_add_size_changed(void *iface, void *handler, INT64 *token)
{
	return add_handler(iface, EVENT_SIZE_CHANGED, handler, token);
}
static HRESULT WINAPI window_remove_size_changed(void *iface, INT64 token) { return remove_handler(iface, EVENT_SIZE_CHANGED, token); }
static HRESULT WINAPI window_add_visibility_changed(void *iface, void *handler, INT64 *token)
{
	return add_handler(iface, EVENT_VISIBILITY_CHANGED, handler, token);
}
static HRESULT WINAPI window_remove_visibility_changed(void *iface, INT64 token) { return remove_handler(iface, EVENT_VISIBILITY_CHANGED, token); }

static HRESULT WINAPI window_activate(void *iface)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return ((HRESULT (WINAPI *)(void *))method(self->core, CORE_ACTIVATE))(self->core);
}

static HRESULT WINAPI window_close_method(void *iface)
{
	struct window *self = window_of(iface);
	if (GetCurrentThreadId() != self->thread)
		return RPC_E_WRONG_THREAD;
	return ((HRESULT (WINAPI *)(void *))method(self->core, CORE_CLOSE))(self->core);
}

TABLE(window_table, 0, INSPECTABLE, (const void *)window_bounds, (const void *)window_visible, (const void *)window_content,
	(const void *)window_set_content, (const void *)window_core_window, (const void *)window_dispatcher_method, (const void *)window_add_activated,
	(const void *)window_remove_activated, (const void *)window_add_closed, (const void *)window_remove_closed,
	(const void *)window_add_size_changed, (const void *)window_remove_size_changed, (const void *)window_add_visibility_changed,
	(const void *)window_remove_visibility_changed, (const void *)window_activate, (const void *)window_close_method);
static const struct face_iid window_iids[] = {{&iid_window, 0}, {NULL, 0}};
static const struct kind window_kind = {"Window", L"Windows.UI.Xaml.Window", window_iids, destroy_window};

HRESULT window_open(IUnknown *core_window)
{
	static const void *const *const tables[] = {window_table.slots};
	static const void *const *const forwarder_tables[] = {forwarder_table.slots};
	if (!core_window)
		return E_INVALIDARG;
	if (current_window)
		return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
	IUnknown *core = NULL;
	HRESULT result = core_window->lpVtbl->QueryInterface(core_window, &iid_core_window, (void **)&core);
	if (FAILED(result))
		return result;
	struct window *self = make(sizeof *self, &window_kind, tables, 1);
	if (!self) {
		release(core);
		return E_OUTOFMEMORY;
	}
	self->core = core;
	self->thread = GetCurrentThreadId();
	for (size_t event = 0; event < EVENTS; ++event) {
		struct forwarder *forwarder = make(sizeof *forwarder, &forwarder_kinds[event], forwarder_tables, 1);
		if (!forwarder)
			continue;
		forwarder->window = self;
		forwarder->event = event;
		void *handler = face_of(&forwarder->base, 0);
		if (SUCCEEDED(((HRESULT (WINAPI *)(void *, void *, INT64 *))method(core, core_adds[event]))(core, handler, &self->core_tokens[event])))
			self->forwarders[event] = forwarder;
		else
			release(handler);
	}
	current_window = self;
	return S_OK;
}

void window_close(void)
{
	struct window *self = current_window;
	if (!self)
		return;
	current_window = NULL;
	for (size_t event = 0; event < EVENTS; ++event) {
		struct forwarder *forwarder = self->forwarders[event];
		if (!forwarder)
			continue;
		/* Each remove is the method after its add. */
		((HRESULT (WINAPI *)(void *, INT64))method(self->core, core_adds[event] + 1))(self->core, self->core_tokens[event]);
		forwarder->window = NULL;
		self->forwarders[event] = NULL;
		release(face_of(&forwarder->base, 0));
	}
	release(face_of(&self->base, 0));
}

HRESULT window_dispatcher(IUnknown **out)
{
	*out = NULL;
	if (!current_window || GetCurrentThreadId() != current_window->thread)
		return RPC_E_WRONG_THREAD;
	return ((HRESULT (WINAPI *)(void *, IUnknown **))method(current_window->core, CORE_DISPATCHER))(current_window->core, out);
}

HWND window_handle(void)
{
	static const IID iid_core_window_interop = {0x45d64a29, 0xa63e, 0x4cb6, {0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f}};
	IUnknown *interop = NULL;
	HWND handle = NULL;
	if (!current_window || GetCurrentThreadId() != current_window->thread ||
		FAILED(current_window->core->lpVtbl->QueryInterface(current_window->core, &iid_core_window_interop, (void **)&interop)))
		return NULL;
	/* ICoreWindowInterop.get_WindowHandle, its first method after IUnknown's. */
	((HRESULT (WINAPI *)(void *, HWND *))method(interop, 3))(interop, &handle);
	release(interop);
	return handle;
}

/* CompositionTarget */
static struct handlers rendering, contents_lost;
static const IID iid_rendering_arguments = {0x5bf7d30d, 0x9748, 0x4aed, {0x83, 0x80, 0xd7, 0x89, 0x0e, 0xb7, 0x76, 0xa0}};

static HRESULT WINAPI add_rendering(void *iface, void *handler, INT64 *token) { return handlers_add(&rendering, handler, token); }
static HRESULT WINAPI remove_rendering(void *iface, INT64 token) { return handlers_remove(&rendering, token); }
static HRESULT WINAPI add_contents_lost(void *iface, void *handler, INT64 *token) { return handlers_add(&contents_lost, handler, token); }
static HRESULT WINAPI remove_contents_lost(void *iface, INT64 token) { return handlers_remove(&contents_lost, token); }

struct rendering_arguments {
	struct object base;
	INT64 time;
};

static HRESULT WINAPI rendering_time(void *iface, INT64 *out)
{
	if (!out)
		return E_POINTER;
	*out = ((struct rendering_arguments *)owner(iface))->time;
	return S_OK;
}

static void destroy_rendering_arguments(struct object *base) {}

TABLE(rendering_arguments_table, 0, INSPECTABLE, (const void *)rendering_time);
static const struct face_iid rendering_arguments_iids[] = {{&iid_rendering_arguments, 0}, {NULL, 0}};
static const struct kind rendering_arguments_kind = {"RenderingEventArgs", L"Windows.UI.Xaml.Media.RenderingEventArgs",
	rendering_arguments_iids, destroy_rendering_arguments};

BOOL frame_wanted(void) { return rendering.count != 0; }

void frame_render(INT64 time)
{
	static const void *const *const tables[] = {rendering_arguments_table.slots};
	struct rendering_arguments *arguments = make(sizeof *arguments, &rendering_arguments_kind, tables, 1);
	if (!arguments)
		return;
	arguments->time = time;
	handlers_raise(&rendering, NULL, face_of(&arguments->base, 0));
	release(face_of(&arguments->base, 0));
}

TABLE(target_factory_table, 0, FACTORY);
TABLE(target_statics_table, 1, INSPECTABLE, (const void *)add_rendering, (const void *)remove_rendering, (const void *)add_contents_lost,
	(const void *)remove_contents_lost);
static const struct face_iid target_class_iids[] = {{&iid_factory, 0}, {&iid_ICompositionTargetStatics, 1}, {NULL, 0}};
static const struct kind target_class_kind = {"CompositionTarget", L"Windows.UI.Xaml.Media.CompositionTarget", target_class_iids, NULL};
struct object composition_target_class = {{target_factory_table.slots, target_statics_table.slots}, &target_class_kind, 1};

/* Window.Current */
static HRESULT WINAPI window_current(void *iface, void **out)
{
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (current_window && GetCurrentThreadId() == current_window->thread)
		reference(*out = face_of(&current_window->base, 0));
	return S_OK;
}

TABLE(window_factory_table, 0, FACTORY);
TABLE(window_statics_table, 1, INSPECTABLE, (const void *)window_current);
static const struct face_iid window_class_iids[] = {{&iid_factory, 0}, {&iid_window_statics, 1}, {NULL, 0}};
static const struct kind window_class_kind = {"Window", L"Windows.UI.Xaml.Window", window_class_iids, NULL};
struct object window_class = {{window_factory_table.slots, window_statics_table.slots}, &window_class_kind, 1};
