/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The system's theme resources: the brushes, colors, sizes and fonts that markup finds with StaticResource and ThemeResource when neither
 * the objects being read nor the application have them, as the documentation of XAML theme resources describes them.
 *
 * - They are WinUI's (native/upstream/winui/themeresources.xaml, MIT), carried in this library, read once when a lookup first needs them:
 *   a dictionary of three theme dictionaries, Default (the dark theme), Light and HighContrast, of which a lookup takes the app's
 *   (resources.c).
 * - The colors the theme takes from the system are put into the dictionary first, as WinUI's core gives them: SystemAccentColor is the
 *   desktop's accent (DwmGetColorizationColor), and the SystemColor...Color ones are the system's colors of the same names (GetSysColor). */
#include "xaml.h"
#include "xaml_tables.h"
#include "theme_resources.h"

static const struct {
	const WCHAR *name;
	int index;
} system_colors[] = {{L"SystemColorButtonFaceColor", COLOR_BTNFACE}, {L"SystemColorButtonTextColor", COLOR_BTNTEXT},
	{L"SystemColorGrayTextColor", COLOR_GRAYTEXT}, {L"SystemColorHighlightColor", COLOR_HIGHLIGHT},
	{L"SystemColorHighlightTextColor", COLOR_HIGHLIGHTTEXT}, {L"SystemColorHotlightColor", COLOR_HOTLIGHT},
	{L"SystemColorWindowColor", COLOR_WINDOW}, {L"SystemColorWindowTextColor", COLOR_WINDOWTEXT}};

static IUnknown *theme;

static HRESULT put_color(IUnknown *dictionary, const WCHAR *name, UINT32 argb)
{
	BYTE color[4] = {(BYTE)(argb >> 24), (BYTE)(argb >> 16), (BYTE)(argb >> 8), (BYTE)argb};
	HSTRING text = NULL;
	IInspectable *key = NULL, *value = NULL;
	IUnknown *map = NULL;
	boolean replaced;
	HRESULT result = WindowsCreateString(name, (UINT32)lstrlenW(name), &text);
	if (SUCCEEDED(result))
		result = box_string(text, &key);
	if (SUCCEEDED(result))
		result = box_struct(&iid_IReference_Color, color, sizeof color, &value);
	if (SUCCEEDED(result))
		result = dictionary->lpVtbl->QueryInterface(dictionary, &iid_IMap_Object_Object, (void **)&map);
	if (SUCCEEDED(result))
		result = ((HRESULT (WINAPI *)(void *, IInspectable *, IInspectable *, boolean *))method(map, IMap_Object_Object_Insert))(map, key, value,
			&replaced);
	release(map);
	WindowsDeleteString(text);
	release(key);
	release(value);
	return result;
}

static HRESULT make_theme(IUnknown **out)
{
	IUnknown *made = NULL;
	HRESULT result = dictionary_make(&made);
	DWORD accent = 0;
	BOOL opaque;
	HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
	HRESULT (WINAPI *colorization)(DWORD *, BOOL *) = dwm ? (HRESULT (WINAPI *)(DWORD *, BOOL *))GetProcAddress(dwm, "DwmGetColorizationColor") : NULL;
	if (!colorization || FAILED(colorization(&accent, &opaque)))
		accent = 0xff000000 | GetSysColor(COLOR_HIGHLIGHT);
	if (SUCCEEDED(result))
		result = put_color(made, L"SystemAccentColor", accent | 0xff000000);
	for (size_t index = 0; index < ARRAYSIZE(system_colors) && SUCCEEDED(result); ++index) {
		DWORD bgr = GetSysColor(system_colors[index].index);
		result = put_color(made, system_colors[index].name, 0xff000000 | (bgr & 0xff) << 16 | (bgr & 0xff00) | (bgr >> 16 & 0xff));
	}
	if (SUCCEEDED(result))
		result = markup_read_bytes(theme_resources, theme_resources_size, L"ms-appx:///", made);
	if (FAILED(result)) {
		trace("XAML", ": the theme resources could not be read");
		release(made);
		return result;
	}
	*out = made;
	return S_OK;
}

IUnknown *system_theme(void)
{
	static BOOL tried;
	if (!theme && !tried) {
		tried = TRUE;
		make_theme(&theme);
	}
	return theme;
}
