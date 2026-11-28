/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Application: the start of a XAML app and its application object.
 *
 * - Application.Start runs the app as Windows.UI.Xaml.dll does, through CoreApplication.Run of raven-twinapi with a view of this
 *   component's own. The view's window becomes the XAML Window of the app's thread; Run calls the app's initialization callback on that
 *   thread, as Start's documentation says, and then processes the window's events until it closes, when Start returns.
 * - The app makes its application object in the callback by composition: the app's own object is the outer one and this component's the
 *   inner. The inner object answers QueryInterface for itself; its other interfaces pass their reference counts and queries to the outer
 *   object, which answers for the whole, so calls of the IApplicationOverrides the app overrides go to the app. Without an outer object the
 *   application stands alone. The first application made is Application.Current.
 * - The view's Activated event calls OnLaunched for a launch and OnActivated for any other kind of activation, through the outer object.
 *   The overrides of this component, which an app reaches when it does not override one, do nothing.
 * - RequestedTheme is Dark, the theme of Windows 8 apps that ask for none, and can be changed until the app is first activated, as the
 *   theme can only be set while the app starts.
 * - Exit ends the app through CoreApplication.Exit.
 * - Resources, DebugSettings and LoadComponent are not served yet. UnhandledException, Suspending and Resuming keep their handlers and are
 *   not raised. */
#include "xaml.h"

static const IID iid_application = {0x74b861a1, 0x7487, 0x46a9, {0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5}};
static const IID iid_application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const IID iid_application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const IID iid_application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const IID iid_initialization_parameters = {0x751b792e, 0x5772, 0x4488, {0x8b, 0x87, 0xf5, 0x47, 0xfa, 0xa6, 0x44, 0x74}};
static const IID iid_framework_view = {0xfaab5cd0, 0x8924, 0x45ac, {0xad, 0x0f, 0xa0, 0x8f, 0xae, 0x5d, 0x03, 0x24}};
static const IID iid_framework_view_source = {0xcd770614, 0x65c4, 0x426c, {0x94, 0x94, 0x34, 0xfc, 0x43, 0x55, 0x48, 0x62}};
/* TypedEventHandler<CoreApplicationView, IActivatedEventArgs>:
 * pinterface({9de1c534-6ae1-11e0-84e1-18a905bcc53f};rc(Windows.ApplicationModel.Core.CoreApplicationView;
 * {638bb2db-451d-4661-b099-414f34ffb9f1});{cf651713-cd08-4fd8-b697-a281b6544e2e}) */
static const IID iid_view_activated_handler = {0xcf193a96, 0xeb13, 0x5e3b, {0x8b, 0xdf, 0x87, 0xb6, 0xef, 0xae, 0x83, 0x39}};

/* What .NET code sees as NotSupportedException, which setting the theme of a running app throws. */
#define NOT_SUPPORTED ((HRESULT)0x80131515)

/* The places of the methods of other components' interfaces this file calls. */
enum {
	CORE_APPLICATION_RUN = 13,
	CORE_APPLICATION_EXIT = 6,
	VIEW_ADD_ACTIVATED = 7,
	VIEW_REMOVE_ACTIVATED = 8,
	CORE_WINDOW_DISPATCHER = 9,
	DISPATCHER_PROCESS_EVENTS = 7,
	ACTIVATED_KIND = 6,
	OVERRIDE_ACTIVATED = 6,
	OVERRIDE_LAUNCHED = 7,
};

struct application {
	struct object base;
	/* The app's object when the application is composed, which is not held: it holds this one. */
	IUnknown *outer;
	INT32 theme;
	BOOL activated;
	struct handlers unhandled, suspending, resuming;
};

/* The first application made, held for the rest of the process, and the callback of the running Start. */
static struct application *current;
static IUnknown *initialization;

static struct application *application_of(void *iface) { return (struct application *)owner(iface); }

/* The object that answers for the application: the app's when it is composed, the application's own inner one when not. */
static IUnknown *controlling(struct application *self) { return self->outer ? self->outer : (IUnknown *)face_of(&self->base, 0); }

static HRESULT WINAPI outer_query(void *iface, REFIID iid, void **out)
{
	IUnknown *whole = controlling(application_of(iface));
	return whole->lpVtbl->QueryInterface(whole, iid, out);
}

static ULONG WINAPI outer_reference(void *iface)
{
	IUnknown *whole = controlling(application_of(iface));
	return whole->lpVtbl->AddRef(whole);
}

static ULONG WINAPI outer_release(void *iface)
{
	IUnknown *whole = controlling(application_of(iface));
	return whole->lpVtbl->Release(whole);
}

/* The IInspectable methods of the whole, which the outer object answers: the app's class is its own. */
static HRESULT inspect_whole(void *iface, IInspectable **out)
{
	IUnknown *whole = controlling(application_of(iface));
	return whole->lpVtbl->QueryInterface(whole, &iid_inspectable, (void **)out);
}

static HRESULT WINAPI outer_iids(void *iface, ULONG *count, IID **iids)
{
	IInspectable *whole = NULL;
	if (!application_of(iface)->outer)
		return object_iids(iface, count, iids);
	HRESULT result = inspect_whole(iface, &whole);
	if (SUCCEEDED(result)) {
		result = whole->lpVtbl->GetIids(whole, count, iids);
		whole->lpVtbl->Release(whole);
	}
	return result;
}

static HRESULT WINAPI outer_name(void *iface, HSTRING *name)
{
	IInspectable *whole = NULL;
	if (!application_of(iface)->outer)
		return object_name(iface, name);
	HRESULT result = inspect_whole(iface, &whole);
	if (SUCCEEDED(result)) {
		result = whole->lpVtbl->GetRuntimeClassName(whole, name);
		whole->lpVtbl->Release(whole);
	}
	return result;
}

static HRESULT WINAPI outer_trust(void *iface, TrustLevel *level)
{
	IInspectable *whole = NULL;
	if (!application_of(iface)->outer)
		return object_trust(iface, level);
	HRESULT result = inspect_whole(iface, &whole);
	if (SUCCEEDED(result)) {
		result = whole->lpVtbl->GetTrustLevel(whole, level);
		whole->lpVtbl->Release(whole);
	}
	return result;
}

#define COMPOSED (const void *)outer_query, (const void *)outer_reference, (const void *)outer_release, (const void *)outer_iids, \
	(const void *)outer_name, (const void *)outer_trust

/* QueryInterface of the inner object, which answers for itself: an interface other than its own is counted on the outer object, as each of
 * those interfaces counts its references there. */
static HRESULT WINAPI inner_query(void *iface, REFIID iid, void **out)
{
	struct application *self = application_of(iface);
	HRESULT result = object_query(iface, iid, out);
	if (SUCCEEDED(result) && self->outer && *out != face_of(&self->base, 0)) {
		InterlockedDecrement(&self->base.refs);
		self->outer->lpVtbl->AddRef(self->outer);
	}
	return result;
}

static void destroy_application(struct object *base)
{
	struct application *self = (struct application *)base;
	handlers_clear(&self->unhandled);
	handlers_clear(&self->suspending);
	handlers_clear(&self->resuming);
}

static HRESULT WINAPI application_resources(void *iface, void **out)
{
	answer_null(out);
	return missing("Application.Resources");
}

static HRESULT WINAPI application_set_resources(void *iface, void *value) { return missing("Application.Resources"); }

static HRESULT WINAPI application_debug_settings(void *iface, void **out)
{
	answer_null(out);
	return missing("Application.DebugSettings");
}

static HRESULT WINAPI application_theme(void *iface, INT32 *out)
{
	if (!out)
		return E_POINTER;
	*out = application_of(iface)->theme;
	return S_OK;
}

static HRESULT WINAPI application_set_theme(void *iface, INT32 value)
{
	struct application *self = application_of(iface);
	if (self->activated)
		return NOT_SUPPORTED;
	if (value != 0 && value != THEME_DARK)
		return E_INVALIDARG;
	self->theme = value;
	return S_OK;
}

static HRESULT WINAPI application_add_unhandled(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&application_of(iface)->unhandled, handler, token);
}
static HRESULT WINAPI application_remove_unhandled(void *iface, INT64 token) { return handlers_remove(&application_of(iface)->unhandled, token); }
static HRESULT WINAPI application_add_suspending(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&application_of(iface)->suspending, handler, token);
}
static HRESULT WINAPI application_remove_suspending(void *iface, INT64 token) { return handlers_remove(&application_of(iface)->suspending, token); }
static HRESULT WINAPI application_add_resuming(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&application_of(iface)->resuming, handler, token);
}
static HRESULT WINAPI application_remove_resuming(void *iface, INT64 token) { return handlers_remove(&application_of(iface)->resuming, token); }

static HRESULT WINAPI application_end(void *iface)
{
	IUnknown *core = NULL;
	HRESULT result = system_class(L"Windows.ApplicationModel.Core.CoreApplication", &iid_core_application_exit, (void **)&core);
	if (FAILED(result))
		return result;
	result = ((HRESULT (WINAPI *)(void *))method(core, CORE_APPLICATION_EXIT))(core);
	release(core);
	return result;
}

/* The overrides an app reaches when it does not override one: OnActivated, OnLaunched, OnFileActivated, OnSearchActivated,
 * OnShareTargetActivated, OnFileOpenPickerActivated, OnFileSavePickerActivated, OnCachedFileUpdaterActivated and OnWindowCreated. */
static HRESULT WINAPI application_override(void *iface, IInspectable *arguments) { return S_OK; }

TABLE(application_inner_table, 0, (const void *)inner_query, (const void *)object_reference, (const void *)object_release,
	(const void *)object_iids, (const void *)object_name, (const void *)object_trust);
TABLE(application_table, 1, COMPOSED, (const void *)application_resources, (const void *)application_set_resources,
	(const void *)application_debug_settings, (const void *)application_theme, (const void *)application_set_theme,
	(const void *)application_add_unhandled, (const void *)application_remove_unhandled, (const void *)application_add_suspending,
	(const void *)application_remove_suspending, (const void *)application_add_resuming, (const void *)application_remove_resuming,
	(const void *)application_end);
TABLE(application_overrides_table, 2, COMPOSED, (const void *)application_override, (const void *)application_override,
	(const void *)application_override, (const void *)application_override, (const void *)application_override,
	(const void *)application_override, (const void *)application_override, (const void *)application_override,
	(const void *)application_override);
static const struct face_iid application_iids[] = {{&iid_application, 1}, {&iid_application_overrides, 2}, {NULL, 0}};
static const struct kind application_kind = {"Application", L"Windows.UI.Xaml.Application", application_iids, destroy_application};

/* IApplicationFactory.CreateInstance: the inner object goes to the app, which holds it, and the instance is the application's
 * IApplication, counted on the outer object. */
static HRESULT WINAPI application_create(void *iface, IInspectable *outer, IInspectable **inner, void **instance)
{
	static const void *const *const tables[] = {application_inner_table.slots, application_table.slots, application_overrides_table.slots};
	if (!instance || (outer && !inner))
		return E_INVALIDARG;
	*instance = NULL;
	if (inner)
		*inner = NULL;
	struct application *self = make(sizeof *self, &application_kind, tables, 3);
	if (!self)
		return E_OUTOFMEMORY;
	self->outer = (IUnknown *)outer;
	self->theme = THEME_DARK;
	if (outer) {
		*inner = (IInspectable *)face_of(&self->base, 0);
		outer->lpVtbl->AddRef(outer);
	}
	/* Alone, the one reference make gave is the instance's. */
	*instance = face_of(&self->base, 1);
	if (!current) {
		current = self;
		reference(face_of(&self->base, 1));
	}
	return S_OK;
}

/* IActivationFactory.ActivateInstance makes an application that stands alone. */
static HRESULT WINAPI application_activate(void *iface, IInspectable **out)
{
	return application_create(iface, NULL, NULL, (void **)out);
}

/* The view's Activated event: OnLaunched for a launch, OnActivated for any other activation. */
struct activation {
	struct object base;
};

static void destroy_activation(struct object *base) {}

static HRESULT WINAPI activation_invoke(void *iface, IInspectable *view, IInspectable *arguments)
{
	struct application *app = current;
	IUnknown *activated = NULL, *overrides = NULL, *launch = NULL;
	INT32 kind = -1;
	if (!app) {
		trace("Application", ": the app was activated before it made its application");
		return S_OK;
	}
	if (!arguments || FAILED(arguments->lpVtbl->QueryInterface(arguments, &iid_activated_arguments, (void **)&activated)))
		return E_INVALIDARG;
	((HRESULT (WINAPI *)(void *, INT32 *))method(activated, ACTIVATED_KIND))(activated, &kind);
	app->activated = TRUE;
	IUnknown *whole = controlling(app);
	HRESULT result = whole->lpVtbl->QueryInterface(whole, &iid_application_overrides, (void **)&overrides);
	if (SUCCEEDED(result) && kind == ACTIVATION_LAUNCH &&
		SUCCEEDED(result = activated->lpVtbl->QueryInterface(activated, &iid_launch_arguments, (void **)&launch)))
		result = ((HRESULT (WINAPI *)(void *, void *))method(overrides, OVERRIDE_LAUNCHED))(overrides, launch);
	else if (SUCCEEDED(result))
		result = ((HRESULT (WINAPI *)(void *, void *))method(overrides, OVERRIDE_ACTIVATED))(overrides, activated);
	if (FAILED(result))
		trace("Application", kind == ACTIVATION_LAUNCH ? ": OnLaunched failed" : ": OnActivated failed");
	release(launch);
	release(overrides);
	release(activated);
	return S_OK;
}

TABLE(activation_table, 0, UNKNOWN, (const void *)activation_invoke);
static const struct face_iid activation_iids[] = {{&iid_view_activated_handler, 0}, {NULL, 0}};
static const struct kind activation_kind = {"CoreApplicationView.Activated handler", L"", activation_iids, destroy_activation};

/* The parameters of the initialization callback, which have no members. */
TABLE(parameters_table, 0, INSPECTABLE);
static const struct face_iid parameters_iids[] = {{&iid_initialization_parameters, 0}, {NULL, 0}};
static const struct kind parameters_kind = {"ApplicationInitializationCallbackParams",
	L"Windows.UI.Xaml.ApplicationInitializationCallbackParams", parameters_iids, destroy_activation};

/* The view of a XAML app, which CoreApplication.Run runs. */
struct view {
	struct object base;
	IUnknown *application_view, *core_window;
	INT64 activated_token;
};

static struct view *view_of(void *iface) { return (struct view *)owner(iface); }

static void destroy_view(struct object *base)
{
	struct view *self = (struct view *)base;
	release(self->application_view);
	release(self->core_window);
}

static HRESULT WINAPI view_initialize(void *iface, IUnknown *application_view)
{
	static const void *const *const tables[] = {activation_table.slots};
	struct view *self = view_of(iface);
	if (!application_view)
		return E_INVALIDARG;
	struct activation *handler = make(sizeof *handler, &activation_kind, tables, 1);
	if (!handler)
		return E_OUTOFMEMORY;
	HRESULT result = ((HRESULT (WINAPI *)(void *, void *, INT64 *))method(application_view, VIEW_ADD_ACTIVATED))(application_view,
		face_of(&handler->base, 0), &self->activated_token);
	release(face_of(&handler->base, 0));
	if (SUCCEEDED(result))
		reference(self->application_view = application_view);
	return result;
}

static HRESULT WINAPI view_set_window(void *iface, IUnknown *core_window)
{
	struct view *self = view_of(iface);
	HRESULT result = window_open(core_window);
	if (SUCCEEDED(result))
		reference(self->core_window = core_window);
	return result;
}

static HRESULT WINAPI view_load(void *iface, HSTRING entry_point) { return S_OK; }

static HRESULT WINAPI view_run(void *iface)
{
	static const void *const *const tables[] = {parameters_table.slots};
	struct view *self = view_of(iface);
	if (!self->core_window)
		return E_UNEXPECTED;
	struct object *parameters = make(sizeof *parameters, &parameters_kind, tables, 1);
	if (!parameters)
		return E_OUTOFMEMORY;
	HRESULT result = ((HRESULT (WINAPI *)(void *, void *))method(initialization, 3))(initialization, face_of(parameters, 0));
	release(face_of(parameters, 0));
	if (FAILED(result))
		return result;
	IUnknown *dispatcher = NULL;
	result = ((HRESULT (WINAPI *)(void *, IUnknown **))method(self->core_window, CORE_WINDOW_DISPATCHER))(self->core_window, &dispatcher);
	if (FAILED(result))
		return result;
	result = ((HRESULT (WINAPI *)(void *, INT32))method(dispatcher, DISPATCHER_PROCESS_EVENTS))(dispatcher, PROCESS_UNTIL_QUIT);
	release(dispatcher);
	return result;
}

static HRESULT WINAPI view_uninitialize(void *iface)
{
	struct view *self = view_of(iface);
	if (self->application_view) {
		((HRESULT (WINAPI *)(void *, INT64))method(self->application_view, VIEW_REMOVE_ACTIVATED))(self->application_view,
			self->activated_token);
		release(self->application_view);
		self->application_view = NULL;
	}
	window_close();
	return S_OK;
}

TABLE(view_table, 0, INSPECTABLE, (const void *)view_initialize, (const void *)view_set_window, (const void *)view_load, (const void *)view_run,
	(const void *)view_uninitialize);
static const struct face_iid view_iids[] = {{&iid_framework_view, 0}, {NULL, 0}};
static const struct kind view_kind = {"XAML view", L"", view_iids, destroy_view};

static HRESULT WINAPI source_create_view(void *iface, void **out)
{
	static const void *const *const tables[] = {view_table.slots};
	if (!out)
		return E_POINTER;
	struct view *view = make(sizeof *view, &view_kind, tables, 1);
	*out = view ? face_of(&view->base, 0) : NULL;
	return view ? S_OK : E_OUTOFMEMORY;
}

TABLE(source_table, 0, INSPECTABLE, (const void *)source_create_view);
static const struct face_iid source_iids[] = {{&iid_framework_view_source, 0}, {NULL, 0}};
static const struct kind source_kind = {"XAML view source", L"", source_iids, destroy_activation};

/* Application.Current */
static HRESULT WINAPI application_current(void *iface, void **out)
{
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (current)
		reference(*out = face_of(&current->base, 1));
	return S_OK;
}

/* Application.Start */
static HRESULT WINAPI application_start(void *iface, IUnknown *callback)
{
	static const void *const *const tables[] = {source_table.slots};
	if (!callback)
		return E_INVALIDARG;
	if (initialization)
		return HRESULT_FROM_WIN32(ERROR_INVALID_STATE);
	IUnknown *core = NULL;
	HRESULT result = system_class(L"Windows.ApplicationModel.Core.CoreApplication", &iid_core_application, (void **)&core);
	if (FAILED(result))
		return result;
	struct object *source = make(sizeof *source, &source_kind, tables, 1);
	if (!source) {
		release(core);
		return E_OUTOFMEMORY;
	}
	reference(initialization = callback);
	result = ((HRESULT (WINAPI *)(void *, void *))method(core, CORE_APPLICATION_RUN))(core, face_of(source, 0));
	release(face_of(source, 0));
	release(core);
	release(initialization);
	initialization = NULL;
	return result;
}

static HRESULT WINAPI application_load_component(void *iface, IInspectable *component, IInspectable *locator)
{
	return missing("Application.LoadComponent");
}

static HRESULT WINAPI application_load_component_at(void *iface, IInspectable *component, IInspectable *locator, INT32 location)
{
	return missing("Application.LoadComponent");
}

TABLE(application_factory_table, 0, INSPECTABLE, (const void *)application_activate);
TABLE(application_composer_table, 1, INSPECTABLE, (const void *)application_create);
TABLE(application_statics_table, 2, INSPECTABLE, (const void *)application_current, (const void *)application_start,
	(const void *)application_load_component, (const void *)application_load_component_at);
static const struct face_iid application_class_iids[] = {{&iid_factory, 0}, {&iid_application_factory, 1}, {&iid_application_statics, 2},
	{NULL, 0}};
static const struct kind application_class_kind = {"Application", L"Windows.UI.Xaml.Application", application_class_iids, NULL};
struct object application_class = {{application_factory_table.slots, application_composer_table.slots, application_statics_table.slots},
	&application_class_kind, 1};
