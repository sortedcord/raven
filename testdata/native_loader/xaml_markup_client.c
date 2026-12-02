/* A packaged app loading loose XAML through IApplicationStatics, on its view thread. */
#define COBJMACROS
#include <windows.foundation.h>
#include <roapi.h>
#include <winstring.h>

typedef HRESULT (WINAPI *get_object)(IUnknown *, IUnknown **);
typedef HRESULT (WINAPI *load_method)(IUnknown *, IUnknown *, IUnknown *);
#define SLOT(p, n, type) ((type)(*(void ***)(p))[n])
static const IID application_statics = {0x06499997,0xf7b4,0x45fe,{0xb7,0x63,0x75,0x77,0xd1,0xd3,0xcb,0x4a}};
static const IID user_control = {0xa7a69ec9,0xea35,0x4679,{0xbf,0x29,0xf4,0xf0,0x92,0x86,0xd3,0x14}};
static const IID panel = {0xa50a4bbd,0x8361,0x469c,{0x90,0xda,0xe9,0xa4,0x0c,0x74,0x74,0xdf}};
static const IID ui_element = {0x676d0be9,0xb65c,0x41c6,{0xba,0x40,0x58,0xcf,0x87,0xf2,0x01,0xc1}};
static const IID framework = {0xa391d09b,0x4a99,0x4b7c,{0x9d,0x8d,0x6f,0xa5,0xd0,0x1f,0x6f,0xbf}};
static const IID uri_factory = {0x44a9796f,0x723e,0x4fdf,{0xa2,0x18,0x03,0x3e,0x75,0xb0,0xc0,0x84}};
static IUnknown *application;
static int checked = 1;

static HSTRING text(const WCHAR *value)
{
	HSTRING made = NULL;
	WindowsCreateString(value, lstrlenW(value), &made);
	return made;
}

typedef HRESULT (WINAPI *find_method)(IUnknown *, HSTRING, IUnknown **);
typedef HRESULT (WINAPI *name_method)(IUnknown *, HSTRING);
typedef HRESULT (WINAPI *append_method)(IUnknown *, IUnknown *);

static BOOL finds(IUnknown *caller, const WCHAR *name, IUnknown *expected)
{
	IUnknown *face = NULL, *found = (IUnknown *)1, *identity = NULL, *wanted = NULL;
	if (FAILED(IUnknown_QueryInterface(caller, &framework, (void **)&face))) return FALSE;
	HSTRING key = text(name);
	HRESULT hr = SLOT(face, 51, find_method)(face, key, &found);
	IUnknown_Release(face);
	WindowsDeleteString(key);
	if (hr != S_OK || found == (IUnknown *)1) return FALSE;
	if (!found) return !expected;
	if (expected) IUnknown_QueryInterface(expected, &IID_IUnknown, (void **)&wanted);
	IUnknown_QueryInterface(found, &IID_IUnknown, (void **)&identity);
	BOOL match = identity && identity == wanted;
	if (identity) IUnknown_Release(identity);
	if (wanted) IUnknown_Release(wanted);
	IUnknown_Release(found);
	return match;
}

static int check(void)
{
	IUnknown *factory, *uri, *page, *user, *grid, *container, *items, *child, *element;
	UINT32 count = 0;
	HSTRING name = NULL;
	if (FAILED(RoGetActivationFactory(text(L"Windows.Foundation.Uri"), &uri_factory, (void **)&factory)) ||
		FAILED(SLOT(factory, 6, HRESULT (WINAPI *)(IUnknown *, HSTRING, IUnknown **))(factory, text(L"ms-appx:///markup_page.xaml"), &uri)) ||
		FAILED(RoActivateInstance(text(L"Windows.UI.Xaml.Controls.Page"), (IInspectable **)&page))) return 2;
	if (SLOT(application, 8, load_method)(application, page, uri) != S_OK) return 3;
	if (FAILED(IUnknown_QueryInterface(page, &user_control, (void **)&user)) || FAILED(SLOT(user, 6, get_object)(user, &grid)) || !grid ||
		FAILED(IUnknown_QueryInterface(grid, &panel, (void **)&container)) || FAILED(SLOT(container, 6, get_object)(container, &items))) return 4;
	if (FAILED(SLOT(items, 7, HRESULT (WINAPI *)(IUnknown *, UINT32 *))(items, &count)) || count != 2 ||
		FAILED(SLOT(items, 6, HRESULT (WINAPI *)(IUnknown *, UINT32, IUnknown **))(items, 0, &child)) ||
		FAILED(IUnknown_QueryInterface(child, &framework, (void **)&element)) ||
		FAILED(SLOT(element, 33, HRESULT (WINAPI *)(IUnknown *, HSTRING *))(element, &name)) || lstrcmpW(WindowsGetStringRawBuffer(name,NULL), L"First")) return 5;
	/* A Page document cannot populate a Grid. */
	if (SUCCEEDED(SLOT(application, 8, load_method)(application, grid, uri))) return 6;
	/* An XML error inside an unfinished child is not a successful end of the document. */
	IUnknown *incomplete = NULL;
	if (FAILED(SLOT(factory, 6, HRESULT (WINAPI *)(IUnknown *, HSTRING, IUnknown **))(factory, text(L"ms-appx:///markup_incomplete.xaml"), &incomplete)) ||
		SUCCEEDED(SLOT(application, 8, load_method)(application, page, incomplete))) return 7;
	/* Name and x:Name share one case-sensitive scope, including children inside an inline UserControl. */
	IUnknown *second, *nested_user, *leaf;
	if (FAILED(SLOT(items, 6, HRESULT (WINAPI *)(IUnknown *, UINT32, IUnknown **))(items, 1, &second)) ||
		FAILED(IUnknown_QueryInterface(second, &user_control, (void **)&nested_user)) || FAILED(SLOT(nested_user, 6, get_object)(nested_user, &leaf)) ||
		!finds(page, L"First", child) || !finds(child, L"Leaf", leaf) || !finds(leaf, L"Second", second) || !finds(leaf, L"first", NULL)) return 8;
	/* Renaming to an occupied name fails without losing the old name. */
	if (SUCCEEDED(SLOT(element, 34, name_method)(element, text(L"Second"))) || !finds(grid, L"First", child) ||
		FAILED(SLOT(element, 34, name_method)(element, text(L"Renamed"))) || !finds(leaf, L"Renamed", child) || !finds(page, L"First", NULL)) return 9;
	/* Attaching a second instance of the same document must not merge the two pages' scopes. */
	IUnknown *other, *other_ui, *other_user, *other_grid, *other_panel, *other_items, *other_child;
	if (FAILED(RoActivateInstance(text(L"Windows.UI.Xaml.Controls.Page"), (IInspectable **)&other)) ||
		FAILED(SLOT(application, 8, load_method)(application, other, uri)) || FAILED(IUnknown_QueryInterface(other, &user_control, (void **)&other_user)) ||
		FAILED(SLOT(other_user, 6, get_object)(other_user, &other_grid)) || FAILED(IUnknown_QueryInterface(other_grid, &panel, (void **)&other_panel)) ||
		FAILED(SLOT(other_panel, 6, get_object)(other_panel, &other_items)) ||
		FAILED(SLOT(other_items, 6, HRESULT (WINAPI *)(IUnknown *, UINT32, IUnknown **))(other_items, 0, &other_child)) ||
		FAILED(IUnknown_QueryInterface(other, &ui_element, (void **)&other_ui)) || FAILED(SLOT(items, 13, append_method)(items, other_ui)) || !finds(other, L"First", other_child) || !finds(other, L"Renamed", NULL) ||
		!finds(page, L"First", NULL)) return 10;
	if (FAILED(SLOT(items, 12, HRESULT (WINAPI *)(IUnknown *, UINT32))(items, 0)) || !finds(page, L"Renamed", NULL) ||
		!finds(child, L"Second", NULL) || FAILED(SLOT(items, 13, append_method)(items, child)) || !finds(page, L"Renamed", child)) return 11;
	IUnknown *duplicate;
	if (FAILED(SLOT(factory, 6, HRESULT (WINAPI *)(IUnknown *, HSTRING, IUnknown **))(factory, text(L"ms-appx:///markup_duplicate.xaml"), &duplicate)) ||
		SLOT(application, 8, load_method)(application, page, duplicate) != E_INVALIDARG || !finds(page, L"Renamed", child)) return 12;
	return 0;
}

static const IID property_value = {0x4bd682dd,0x7554,0x40e9,{0x9a,0x9b,0x82,0x65,0x4e,0xde,0x7e,0x62}};
static const IID property_value_statics = {0x629bdbc8,0xd932,0x4ff4,{0x96,0xb9,0x8d,0x96,0xc5,0xc1,0xe8,0x58}};
static const IID grid_statics = {0x64fe2e9f,0xf951,0x42b6,{0xa9,0xce,0xbb,0x17,0x9a,0xf1,0x15,0x95}};
static const IID content_control = {0xa26dd1dc,0xcd44,0x435c,{0xbe,0x94,0x01,0xd6,0x24,0x1c,0x23,0x1c}};
static const IID solid_color_brush = {0x9d850850,0x66f3,0x48df,{0x9a,0x8f,0x82,0x4b,0xd5,0xe0,0x70,0xaf}};
static const IID map = {0xf5f69427,0x55ed,0x5512,{0x84,0x29,0xd4,0xf6,0x62,0x6d,0xfc,0xdd}};
static const IID data_template = {0x9910aec7,0x8ab5,0x4118,{0x9b,0xc6,0x09,0xf4,0x5a,0x35,0x07,0x3d}};
static const IID style = {0xc4a9f225,0x9db7,0x4a7d,{0xb6,0xd1,0xf7,0x4e,0xdb,0x92,0x93,0xc2}};
static const IID setter = {0xa73ded29,0xb4ae,0x4a81,{0xbe,0x85,0xe6,0x90,0xba,0x0d,0x3b,0x6e}};

static HRESULT load(IUnknown *component, const WCHAR *address)
{
	IUnknown *factory = NULL, *uri = NULL;
	HRESULT hr = RoGetActivationFactory(text(L"Windows.Foundation.Uri"), &uri_factory, (void **)&factory);
	if (SUCCEEDED(hr))
		hr = SLOT(factory, 6, HRESULT (WINAPI *)(IUnknown *, HSTRING, IUnknown **))(factory, text(address), &uri);
	if (SUCCEEDED(hr))
		hr = SLOT(application, 8, load_method)(application, component, uri);
	return hr;
}

/* An element by name, as its IFrameworkElement. */
static IUnknown *named(IUnknown *scope, const WCHAR *name)
{
	IUnknown *face = NULL, *found = NULL, *element = NULL;
	if (FAILED(IUnknown_QueryInterface(scope, &framework, (void **)&face)) ||
		FAILED(SLOT(face, 51, HRESULT (WINAPI *)(IUnknown *, HSTRING, IUnknown **))(face, text(name), &found)) || !found ||
		FAILED(IUnknown_QueryInterface(found, &framework, (void **)&element)))
		return NULL;
	return element;
}

static BOOL is_text(IUnknown *value, const WCHAR *expected)
{
	IUnknown *box = NULL;
	HSTRING found = NULL;
	return value && SUCCEEDED(IUnknown_QueryInterface(value, &property_value, (void **)&box)) &&
		SUCCEEDED(SLOT(box, 19, HRESULT (WINAPI *)(IUnknown *, HSTRING *))(box, &found)) &&
		!lstrcmpW(WindowsGetStringRawBuffer(found, NULL), expected);
}

static BOOL has_content(IUnknown *element, const WCHAR *expected)
{
	IUnknown *control = NULL, *content = NULL;
	return SUCCEEDED(IUnknown_QueryInterface(element, &content_control, (void **)&control)) &&
		SUCCEEDED(SLOT(control, 6, get_object)(control, &content)) && is_text(content, expected);
}

static IUnknown *resource(IUnknown *dictionary, const WCHAR *key)
{
	IUnknown *statics = NULL, *boxed = NULL, *found = NULL;
	if (FAILED(RoGetActivationFactory(text(L"Windows.Foundation.PropertyValue"), &property_value_statics, (void **)&statics)) ||
		FAILED(SLOT(statics, 18, HRESULT (WINAPI *)(IUnknown *, HSTRING, IUnknown **))(statics, text(key), &boxed)) ||
		FAILED(SLOT(dictionary, 6, HRESULT (WINAPI *)(IUnknown *, IUnknown *, IUnknown **))(dictionary, boxed, &found)))
		return NULL;
	return found;
}

/* The reader's conversions, resources, styles, templates and markup compatibility, on a document of its own. */
static int features(void)
{
	IUnknown *page = NULL, *holder, *root, *plain;
	if (FAILED(RoActivateInstance(text(L"Windows.UI.Xaml.Controls.Page"), (IInspectable **)&page)) ||
		load(page, L"ms-appx:///markup_features.xaml") != S_OK) return 20;
	if (!(holder = named(page, L"Holder")) || !(root = named(page, L"Root")) || !(plain = named(page, L"Plain"))) return 21;
	DOUBLE margin[4] = {0}, width = 0;
	INT32 alignment = -1, row = -1, span = -1;
	if (FAILED(SLOT(holder, 31, HRESULT (WINAPI *)(IUnknown *, DOUBLE *))(holder, margin)) || margin[0] != 1 || margin[1] != 2 ||
		margin[2] != 3 || margin[3] != 4 || FAILED(SLOT(holder, 27, HRESULT (WINAPI *)(IUnknown *, INT32 *))(holder, &alignment)) ||
		alignment != 1 || FAILED(SLOT(holder, 15, HRESULT (WINAPI *)(IUnknown *, DOUBLE *))(holder, &width)) || width == width) return 22;
	IUnknown *grid = NULL;
	if (FAILED(RoGetActivationFactory(text(L"Windows.UI.Xaml.Controls.Grid"), &grid_statics, (void **)&grid)) ||
		FAILED(SLOT(grid, 7, HRESULT (WINAPI *)(IUnknown *, IUnknown *, INT32 *))(grid, holder, &row)) || row != 2 ||
		FAILED(SLOT(grid, 16, HRESULT (WINAPI *)(IUnknown *, IUnknown *, INT32 *))(grid, holder, &span)) || span != 3) return 23;
	if (!has_content(holder, L"Hello, markup") || !has_content(plain, L"text content")) return 24;
	IUnknown *background = NULL, *brush = NULL, *container = NULL;
	BYTE color[4] = {0};
	if (FAILED(IUnknown_QueryInterface(root, &panel, (void **)&container)) || FAILED(SLOT(container, 7, get_object)(container, &background)) ||
		!background || FAILED(IUnknown_QueryInterface(background, &solid_color_brush, (void **)&brush)) ||
		FAILED(SLOT(brush, 6, HRESULT (WINAPI *)(IUnknown *, BYTE *))(brush, color)) || color[0] != 0xff || color[1] != 0x33 ||
		color[2] != 0x66 || color[3] != 0x99) return 25;
	/* The page's dictionary: its three items, a template made anew each time it is loaded, and a style found in a merged dictionary. */
	IUnknown *page_face = NULL, *resources = NULL, *dictionary = NULL, *row_template, *made = NULL, *again = NULL, *made_face = NULL;
	UINT32 size = 0;
	HSTRING name = NULL;
	if (FAILED(IUnknown_QueryInterface(page, &framework, (void **)&page_face)) || FAILED(SLOT(page_face, 7, get_object)(page_face, &resources)) ||
		FAILED(IUnknown_QueryInterface(resources, &map, (void **)&dictionary)) ||
		FAILED(SLOT(dictionary, 7, HRESULT (WINAPI *)(IUnknown *, UINT32 *))(dictionary, &size)) || size != 3) return 26;
	IUnknown *template_face = NULL;
	if (!(row_template = resource(dictionary, L"Row")) || FAILED(IUnknown_QueryInterface(row_template, &data_template, (void **)&template_face)) ||
		FAILED(SLOT(template_face, 6, get_object)(template_face, &made)) || !made ||
		FAILED(SLOT(template_face, 6, get_object)(template_face, &again)) || !again || made == again ||
		FAILED(IUnknown_QueryInterface(made, &framework, (void **)&made_face)) ||
		FAILED(SLOT(made_face, 33, HRESULT (WINAPI *)(IUnknown *, HSTRING *))(made_face, &name)) ||
		lstrcmpW(WindowsGetStringRawBuffer(name, NULL), L"TemplateRoot")) return 27;
	IUnknown *made_panel = NULL, *made_items = NULL, *inner = NULL;
	if (FAILED(IUnknown_QueryInterface(made, &panel, (void **)&made_panel)) || FAILED(SLOT(made_panel, 6, get_object)(made_panel, &made_items)) ||
		FAILED(SLOT(made_items, 6, HRESULT (WINAPI *)(IUnknown *, UINT32, IUnknown **))(made_items, 0, &inner)) ||
		!has_content(inner, L"{inside}")) return 28;
	IUnknown *base = NULL, *style_face = NULL, *setters = NULL, *first = NULL, *setter_face = NULL, *value = NULL, *box = NULL, *property = NULL;
	INT32 number = -1;
	if (!(base = resource(dictionary, L"BaseControl")) || FAILED(IUnknown_QueryInterface(base, &style, (void **)&style_face)) ||
		FAILED(SLOT(style_face, 7, get_object)(style_face, &setters)) ||
		FAILED(SLOT(setters, 7, HRESULT (WINAPI *)(IUnknown *, UINT32 *))(setters, &size)) || size != 1 ||
		FAILED(SLOT(setters, 6, HRESULT (WINAPI *)(IUnknown *, UINT32, IUnknown **))(setters, 0, &first)) ||
		FAILED(IUnknown_QueryInterface(first, &setter, (void **)&setter_face)) || FAILED(SLOT(setter_face, 6, get_object)(setter_face, &property)) ||
		!property || FAILED(SLOT(setter_face, 8, get_object)(setter_face, &value)) ||
		FAILED(IUnknown_QueryInterface(value, &property_value, (void **)&box)) ||
		FAILED(SLOT(box, 11, HRESULT (WINAPI *)(IUnknown *, INT32 *))(box, &number)) || number != 2) return 29;
	/* A resource found nowhere fails the load. */
	IUnknown *other = NULL;
	if (FAILED(RoActivateInstance(text(L"Windows.UI.Xaml.Controls.Page"), (IInspectable **)&other)) ||
		SUCCEEDED(load(other, L"ms-appx:///markup_missing.xaml"))) return 30;
	return 0;
}

/* End Start after the test without entering the UI message loop. */
static HRESULT WINAPI invoke(void *self, void *args)
{
	checked = check();
	if (!checked)
		checked = features();
	return E_ABORT;
}
static ULONG WINAPI hold(void *self) { return 2; }
static HRESULT WINAPI query(void *self, REFIID iid, void **out) { *out = self; hold(self); return S_OK; }
static const void *const callbacks[] = {query, hold, hold, invoke};
static const void *const *callback = callbacks;

int raven_entry(void)
{
	if (FAILED(RoInitialize(RO_INIT_SINGLETHREADED)) || FAILED(RoGetActivationFactory(text(L"Windows.UI.Xaml.Application"), &application_statics,
		(void **)&application))) return 1;
	SLOT(application, 7, HRESULT (WINAPI *)(IUnknown *, void *))(application, &callback);
	return checked;
}
