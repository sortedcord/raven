/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Raven XAML component: Windows.UI.Xaml for apps written for Windows 8 XAML, served from one library as Windows.UI.Xaml.dll serves it.
 *
 * - Windows.UI.Xaml.Application, in application.c: the app's start, its composed application object and its activation.
 * - Windows.UI.Xaml.Window, in window.c: the window of the thread that runs the app, over the core window raven-twinapi gives the app's
 *   view.
 * - Windows.UI.Xaml.DependencyObject, DependencyProperty and PropertyMetadata, in dependency.c: the dependency property system.
 * - Composition, by which apps derive their classes from XAML's, in composable.c.
 * - Windows.UI.Xaml.UIElement and FrameworkElement, in element.c, and Windows.UI.Xaml.Controls.Panel and Grid, in panel.c: elements, kept
 *   in a tree of parents and children.
 * - Windows.UI.Xaml.Controls.Control, ContentControl, UserControl and Page, in controls.c; TextBox and PasswordBox in text.c; ButtonBase
 *   and Button in buttons.c.
 * - Windows.UI.Xaml.ResourceDictionary, in resources.c.
 * - Windows.UI.Xaml.Media.Brush, SolidColorBrush and FontFamily, in media.c.
 * - Windows.UI.Xaml.Style, Setter and SetterBaseCollection, in style.c.
 * - FrameworkTemplate, ControlTemplate and DataTemplate, in template.c.
 * - The system's theme resources, in theme.c.
 * - The types markup knows, their members and enumerations, in types.c.
 * - Component namescopes and FrameworkElement.FindName, in namescope.c.
 * - The live tree under the window's content, and the Loaded and Unloaded events of its elements, in tree.c.
 * - The interfaces' tables, from the stubs scripts/generate-xaml-tables.py writes (xaml_tables.h), and boxed values, in values.c.
 *
 * Nothing is laid out or drawn yet: a window's content is kept as the app gives it. A method this component does not serve, or an
 * interface it does not have, is named in Raven's trace. */
#include "xaml.h"
#include <roapi.h>

const IID iid_core_application = {0x0aacf7a4, 0x5e1d, 0x49df, {0x80, 0x34, 0xfb, 0x6a, 0x68, 0xbc, 0x5e, 0xd1}};
const IID iid_core_application_exit = {0xcf86461d, 0x261e, 0x4b72, {0x9a, 0xcd, 0x44, 0xed, 0x2a, 0xce, 0x6a, 0x29}};
const IID iid_core_window = {0x79b9d5f2, 0x879e, 0x4b89, {0xb7, 0x98, 0x79, 0xe4, 0x75, 0x98, 0x03, 0x0c}};
const IID iid_activated_arguments = {0xcf651713, 0xcd08, 0x4fd8, {0xb6, 0x97, 0xa2, 0x81, 0xb6, 0x54, 0x4e, 0x2e}};
const IID iid_launch_arguments = {0xfbc93e26, 0xa14a, 0x4b4f, {0x82, 0xb0, 0x33, 0xbe, 0xd9, 0x20, 0xaf, 0x52}};

HRESULT system_class(const WCHAR *name, REFIID iid, void **out)
{
	HSTRING text = NULL;
	HRESULT result = WindowsCreateString(name, (UINT32)lstrlenW(name), &text);
	if (SUCCEEDED(result))
		result = RoGetActivationFactory(text, iid, out);
	WindowsDeleteString(text);
	return result;
}

static struct object *const classes[] = {&application_class, &window_class, &dependency_object_class, &dependency_property_class,
	&property_metadata_class, &ui_element_class, &framework_element_class, &panel_class, &grid_class, &swap_chain_panel_class, &composition_target_class, &control_class,
	&content_control_class, &user_control_class, &page_class, &resource_dictionary_class, &brush_class, &solid_color_brush_class, &font_family_class, &style_class, &setter_class, &control_template_class, &data_template_class,
	&text_box_class, &password_box_class, &button_base_class, &button_class};

/* The tables and properties of the element classes are made once, before the first class is handed out. */
static BOOL CALLBACK start(INIT_ONCE *once, void *parameter, void **context) {
	return collections_start() && elements_start() && panels_start() && controls_start() && resources_start() && media_start() && styles_start() && templates_start() && text_start() &&
		buttons_start();
}

HRESULT own_factory(HSTRING name, IActivationFactory **out)
{
	static INIT_ONCE started = INIT_ONCE_STATIC_INIT;
	*out = NULL;
	if (!InitOnceExecuteOnce(&started, start, NULL, NULL))
		return E_OUTOFMEMORY;
	UINT32 length = 0;
	const WCHAR *text = WindowsGetStringRawBuffer(name, &length);
	for (size_t index = 0; index < ARRAYSIZE(classes); ++index)
		if (same_text(text, (int)length, classes[index]->kind->class_name, -1, FALSE)) {
			*out = (IActivationFactory *)face_of(classes[index], 0);
			return S_OK;
		}
	return CLASS_E_CLASSNOTAVAILABLE;
}

__declspec(dllexport) HRESULT WINAPI DllGetActivationFactory(HSTRING name, IActivationFactory **out)
{
	if (!out)
		return E_POINTER;
	return own_factory(name, out);
}

__declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(void) { return objects ? S_FALSE : S_OK; }

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
	if (reason == DLL_PROCESS_ATTACH)
		DisableThreadLibraryCalls(instance);
	return TRUE;
}
