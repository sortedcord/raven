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
	return 0;
}

/* End Start after the test without entering the UI message loop. */
static HRESULT WINAPI invoke(void *self, void *args) { checked = check(); return E_ABORT; }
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
