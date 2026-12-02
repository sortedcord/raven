/* The Windows Runtime's error objects, reached through api-ms-win-core-winrt-error-l1-1-0.dll as apps of the Windows Runtime import them:
 * what RoOriginateErrorW records and how much of the message, what GetRestrictedErrorInfo takes from the thread and leaves, the slot it
 * shares with the error objects of automation, RoTransformErrorW, RoGetMatchingRestrictedErrorInfo, and one thread's object against
 * another's. */
#define CINTERFACE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <oaidl.h>
#include <oleauto.h>

typedef struct IRestrictedErrorInfo IRestrictedErrorInfo;
typedef struct {
	HRESULT (WINAPI *QueryInterface)(IRestrictedErrorInfo *, REFIID, void **);
	ULONG (WINAPI *AddRef)(IRestrictedErrorInfo *);
	ULONG (WINAPI *Release)(IRestrictedErrorInfo *);
	HRESULT (WINAPI *GetErrorDetails)(IRestrictedErrorInfo *, BSTR *, HRESULT *, BSTR *, BSTR *);
	HRESULT (WINAPI *GetReference)(IRestrictedErrorInfo *, BSTR *);
} IRestrictedErrorInfoVtbl;
struct IRestrictedErrorInfo {
	const IRestrictedErrorInfoVtbl *lpVtbl;
};

static BOOL (WINAPI *originate)(HRESULT, UINT, PCWSTR);
static BOOL (WINAPI *transform)(HRESULT, HRESULT, UINT, PCWSTR);
static HRESULT (WINAPI *get_info)(IRestrictedErrorInfo **);
static HRESULT (WINAPI *set_info)(IRestrictedErrorInfo *);
static HRESULT (WINAPI *matching)(HRESULT, IRestrictedErrorInfo **);
static HRESULT (WINAPI *capture)(HRESULT);
static void (WINAPI *clear)(void);

/* Whether the thread's object has the error and the message, taking it from the thread. */
static BOOL taken(HRESULT expected, const WCHAR *message)
{
	IRestrictedErrorInfo *info = NULL;
	BSTR description = NULL, restricted = NULL, sid = NULL;
	HRESULT code = S_OK;
	if (get_info(&info) != S_OK || !info || FAILED(info->lpVtbl->GetErrorDetails(info, &description, &code, &restricted, &sid)))
		return FALSE;
	BOOL same = code == expected && description && restricted && !lstrcmpW(description, message) && !lstrcmpW(restricted, message) && !sid;
	SysFreeString(description);
	SysFreeString(restricted);
	info->lpVtbl->Release(info);
	return same;
}

static BOOL empty(void)
{
	IRestrictedErrorInfo *info = (void *)1;
	return get_info(&info) == S_FALSE && !info;
}

static DWORD WINAPI other_thread(void *parameter)
{
	return originate(E_UNEXPECTED, 0, L"elsewhere") && taken(E_UNEXPECTED, L"elsewhere") ? 0 : 1;
}

int raven_entry(void)
{
	HMODULE library = LoadLibraryW(L"api-ms-win-core-winrt-error-l1-1-0.dll");
	if (!library)
		return 1;
	originate = (void *)GetProcAddress(library, "RoOriginateErrorW");
	transform = (void *)GetProcAddress(library, "RoTransformErrorW");
	get_info = (void *)GetProcAddress(library, "GetRestrictedErrorInfo");
	set_info = (void *)GetProcAddress(library, "SetRestrictedErrorInfo");
	matching = (void *)GetProcAddress(library, "RoGetMatchingRestrictedErrorInfo");
	capture = (void *)GetProcAddress(library, "RoCaptureErrorContext");
	clear = (void *)GetProcAddress(library, "RoClearError");
	if (!originate || !transform || !get_info || !set_info || !matching || !capture || !clear)
		return 2;
	/* A success code or an empty message originates nothing. */
	if (originate(S_OK, 0, L"fine") || originate(E_FAIL, 0, L"") || !empty())
		return 3;
	/* An error is the thread's until it is taken; the length counts, as do the first null and the limit of 512 characters. */
	if (!originate(E_INVALIDARG, 0, L"bad argument") || !taken(E_INVALIDARG, L"bad argument") || !empty())
		return 4;
	if (!originate(E_INVALIDARG, 3, L"bad argument") || !taken(E_INVALIDARG, L"bad"))
		return 5;
	static WCHAR long_message[700];
	for (int at = 0; at < 699; ++at)
		long_message[at] = L'a';
	if (!originate(E_FAIL, 0, long_message) || !originate(E_FAIL, 600, long_message))
		return 6;
	long_message[512] = 0;
	if (!taken(E_FAIL, long_message))
		return 7;
	/* The slot is that of automation: the description is the message, and GetErrorInfo takes it as well. */
	IErrorInfo *error = NULL;
	BSTR description = NULL;
	if (!originate(E_ACCESSDENIED, 0, L"no access") || GetErrorInfo(0, &error) != S_OK || !error ||
		FAILED(IErrorInfo_GetDescription(error, &description)) || !description || lstrcmpW(description, L"no access") || !empty())
		return 8;
	IErrorInfo_Release(error);
	ICreateErrorInfo *create = NULL;
	if (FAILED(CreateErrorInfo(&create)) || FAILED(ICreateErrorInfo_QueryInterface(create, &IID_IErrorInfo, (void **)&error)) ||
		FAILED(SetErrorInfo(0, error)) || !empty() || GetErrorInfo(0, &error) != S_FALSE)
		return 9;
	/* SetRestrictedErrorInfo gives the thread an object, which GetRestrictedErrorInfo gives back. */
	IRestrictedErrorInfo *info = NULL, *again = NULL;
	if (!originate(E_POINTER, 0, L"null") || get_info(&info) != S_OK || FAILED(set_info(info)) || get_info(&again) != S_OK || again != info)
		return 10;
	again->lpVtbl->Release(again);
	if (FAILED(set_info(info)) || FAILED(set_info(NULL)) || !empty())
		return 11;
	/* A transformation to the same error, or between successes, does nothing. */
	if (transform(E_FAIL, E_FAIL, 0, L"same") || transform(S_OK, S_FALSE, 0, L"fine") || !empty() ||
		!transform(E_FAIL, E_ABORT, 0, L"aborted") || !taken(E_ABORT, L"aborted"))
		return 12;
	/* The thread's object when it matches, which the thread keeps; else a new one of the error. */
	IRestrictedErrorInfo *found = NULL;
	if (!originate(E_NOTIMPL, 0, L"not here") || FAILED(matching(E_NOTIMPL, &found)) || !found || !taken(E_NOTIMPL, L"not here"))
		return 13;
	found->lpVtbl->Release(found);
	HRESULT code = S_OK;
	BSTR text = NULL, restricted = NULL, sid = NULL;
	if (FAILED(matching(E_OUTOFMEMORY, &found)) || !found || FAILED(found->lpVtbl->GetErrorDetails(found, &text, &code, &restricted, &sid)) ||
		code != E_OUTOFMEMORY || !text || !text[0])
		return 14;
	found->lpVtbl->Release(found);
	if (capture(E_OUTOFMEMORY) != S_OK)
		return 15;
	clear();
	if (!empty())
		return 16;
	/* Each thread has its own. */
	HANDLE thread = CreateThread(NULL, 0, other_thread, NULL, 0, NULL);
	DWORD status = 1;
	if (!thread || WaitForSingleObject(thread, 10000) != WAIT_OBJECT_0 || !GetExitCodeThread(thread, &status) || status || !empty())
		return 17;
	return 0;
}
