#define CINTERFACE
#define COBJMACROS
#define INITGUID
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>

static const GUID local_class = {0x6f1c9a3e, 0x2b7d, 0x4e15, {0x9c, 0x80, 0x3a, 0x5d, 0x7e, 0x2f, 0x4b, 0x11}};

#ifdef COM_FROM_APP_SERVER
static BOOL equal(REFGUID left, REFGUID right)
{
	for (unsigned i = 0; i < sizeof(GUID); ++i)
		if (((const BYTE *)left)[i] != ((const BYTE *)right)[i])
			return FALSE;
	return TRUE;
}

static HRESULT WINAPI query(IClassFactory *self, REFIID iid, void **out)
{
	*out = NULL;
	if (!equal(iid, &IID_IUnknown) && !equal(iid, &IID_IClassFactory))
		return E_NOINTERFACE;
	*out = self;
	return S_OK;
}
static ULONG WINAPI reference(IClassFactory *self) { return 1; }
static HRESULT WINAPI create(IClassFactory *self, IUnknown *outer, REFIID iid, void **out)
{
	if (outer)
		return CLASS_E_NOAGGREGATION;
	return query(self, iid, out);
}
static HRESULT WINAPI lock(IClassFactory *self, BOOL locked) { return S_OK; }
static IClassFactoryVtbl table = {query, reference, reference, create, lock};
static IClassFactory factory = {&table};

__declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void **out)
{
	*out = NULL;
	return equal(clsid, &local_class) ? query(&factory, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}
#else
int raven_entry(void)
{
	HRESULT (WINAPI *create_from_app)(REFCLSID, IUnknown *, DWORD, void *, DWORD, MULTI_QI *) =
		(void *)GetProcAddress(LoadLibraryW(L"combase.dll"), "CoCreateInstanceFromApp");
	if (!create_from_app || FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
		return 1;
	static const GUID desktop_class = {0x56fdf344, 0xfd6d, 0x11d0, {0x95, 0x8a, 0x00, 0x60, 0x97, 0xc9, 0xa0, 0x90}};
	MULTI_QI results[] = {{&IID_IUnknown}, {&IID_IStream}};
	if (create_from_app(&local_class, NULL, CLSCTX_INPROC_SERVER, (void *)1, 1, results) != E_INVALIDARG ||
		create_from_app(&local_class, NULL, CLSCTX_INPROC_SERVER, NULL, 0, results) != E_INVALIDARG)
		return 2;
	if (create_from_app(&desktop_class, NULL, CLSCTX_INPROC_SERVER, NULL, 1, results) != REGDB_E_CLASSNOTREG || results[0].pItf ||
		results[0].hr != REGDB_E_CLASSNOTREG)
		return 3;
	WCHAR path[MAX_PATH];
	DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
	while (length && path[length - 1] != L'\\')
		--length;
	if (!length || length + 22 >= ARRAYSIZE(path))
		return 4;
	lstrcpyW(path + length, L"com_from_app.manifest");
	ACTCTXW request = {sizeof request};
	request.lpSource = path;
	HANDLE context = CreateActCtxW(&request);
	ULONG_PTR cookie = 0;
	if (context == INVALID_HANDLE_VALUE || !ActivateActCtx(context, &cookie))
		return 5;
	if (create_from_app(&local_class, NULL, CLSCTX_LOCAL_SERVER, NULL, 1, results) != REGDB_E_CLASSNOTREG || results[0].pItf)
		return 6;
	const HRESULT created = create_from_app(&local_class, NULL, CLSCTX_INPROC_SERVER, NULL, ARRAYSIZE(results), results);
	if (created == REGDB_E_CLASSNOTREG)
		return 10;
	if (created == CO_E_DLLNOTFOUND)
		return 11;
	if (created == CO_E_ERRORINDLL)
		return 12;
	if (created != CO_S_NOTALLINTERFACES || results[0].hr != S_OK || !results[0].pItf || results[1].pItf || results[1].hr != E_NOINTERFACE)
		return 7;
	IUnknown_Release(results[0].pItf);
	if (!DeactivateActCtx(0, cookie))
		return 8;
	ReleaseActCtx(context);
	if (create_from_app(&local_class, NULL, CLSCTX_INPROC_SERVER, NULL, 1, results) != REGDB_E_CLASSNOTREG || results[0].pItf)
		return 9;
	CoUninitialize();
	return 0;
}
#endif
