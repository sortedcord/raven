/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The parts of the Raven XAML component that its files share. Its objects are built as raven-twinapi builds its own (object.h, whose
 * object.c this component is compiled with), and it reaches the app model of raven-twinapi only through the classes that component
 * serves, as Windows.UI.Xaml.dll reaches Windows' own. */
#ifndef RAVEN_XAML_H
#define RAVEN_XAML_H

#include "../raven-twinapi/object.h"

/* The values of the Windows Runtime enumerations this component reads or answers. */
#define ACTIVATION_LAUNCH 0
#define THEME_DARK 1
#define PROCESS_UNTIL_QUIT 2

/* The interfaces of raven-twinapi's classes that this component calls, with the identifiers the Windows metadata gives them. */
extern const IID iid_core_application, iid_core_application_exit, iid_core_window, iid_activated_arguments, iid_launch_arguments;

/* A class of raven-twinapi by name, through the interface asked for, with a reference. */
HRESULT system_class(const WCHAR *name, REFIID iid, void **out);

/* window.c: Windows.UI.Xaml.Window. window_open makes the window of the view's core window, which becomes the current one of the
 * thread that runs the app; window_close lets it go when the view ends. window_dispatcher gives the core dispatcher of the calling
 * thread's window, with a reference, or fails with RPC_E_WRONG_THREAD on a thread without one. */
extern struct object window_class;
HRESULT window_open(IUnknown *core_window);
void window_close(void);
HRESULT window_dispatcher(IUnknown **out);

/* composable.c: objects an app's class may derive from. The struct starts each such object, and its face 0 is the inner object. */
struct composable {
	struct object base;
	/* The app's object when the object is composed, which is not held: it holds this one. */
	IUnknown *outer;
};

IUnknown *composable_whole(struct composable *self);
HRESULT WINAPI composable_query(void *iface, REFIID iid, void **out);
ULONG WINAPI composable_reference(void *iface);
ULONG WINAPI composable_release(void *iface);
HRESULT WINAPI composable_iids(void *iface, ULONG *count, IID **iids);
HRESULT WINAPI composable_name(void *iface, HSTRING *name);
HRESULT WINAPI composable_trust(void *iface, TrustLevel *level);
HRESULT WINAPI composable_inner_query(void *iface, REFIID iid, void **out);
/* Completes a factory's CreateInstance for an object make has just made: the inner object goes to the app, which holds it, and the
 * instance is the face asked for, counted on the outer object; alone, the instance holds the object. */
HRESULT composable_hand_out(struct composable *self, IInspectable *outer, IInspectable **inner, void **instance, size_t face);

/* The IInspectable part of the tables of a composable object: COMPOSED for its interfaces, COMPOSED_INNER for its face 0. */
#define COMPOSED (const void *)composable_query, (const void *)composable_reference, (const void *)composable_release, \
	(const void *)composable_iids, (const void *)composable_name, (const void *)composable_trust
#define COMPOSED_INNER (const void *)composable_inner_query, (const void *)object_reference, (const void *)object_release, \
	(const void *)object_iids, (const void *)object_name, (const void *)object_trust

/* dependency.c: the dependency property system, which every XAML object derives from.
 *
 * A struct dependency_object starts every DependencyObject; the IDependencyObject face of any of them is DEPENDENCY_OBJECT's methods.
 * dependency_open must succeed on a new one before it is handed out, and dependency_close goes in its kind's destroy. */
struct property;
struct slot;

struct dependency_object {
	struct composable base;
	DWORD thread;
	IUnknown *dispatcher;
	struct slot *slots;
	UINT32 count, capacity;
};

HRESULT dependency_open(struct dependency_object *self);
void dependency_close(struct dependency_object *self);
HRESULT WINAPI dependency_get(void *iface, IUnknown *property, IInspectable **out);
HRESULT WINAPI dependency_set(void *iface, IUnknown *property, IInspectable *value);
HRESULT WINAPI dependency_clear(void *iface, IUnknown *property);
HRESULT WINAPI dependency_read_local(void *iface, IUnknown *property, IInspectable **out);
HRESULT WINAPI dependency_animation_base(void *iface, IUnknown *property, IInspectable **out);
HRESULT WINAPI dependency_get_dispatcher(void *iface, IUnknown **out);

#define DEPENDENCY_OBJECT COMPOSED, (const void *)dependency_get, (const void *)dependency_set, (const void *)dependency_clear, \
	(const void *)dependency_read_local, (const void *)dependency_animation_base, (const void *)dependency_get_dispatcher

extern const IID iid_dependency_object;
extern struct object dependency_object_class, dependency_property_class, property_metadata_class;

/* application.c: Windows.UI.Xaml.Application. */
extern struct object application_class;

#endif
