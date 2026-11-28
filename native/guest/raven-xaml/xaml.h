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
 * thread that runs the app; window_close lets it go when the view ends. */
extern struct object window_class;
HRESULT window_open(IUnknown *core_window);
void window_close(void);

/* application.c: Windows.UI.Xaml.Application. */
extern struct object application_class;

#endif
