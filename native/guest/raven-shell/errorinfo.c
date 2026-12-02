/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Mirko Brombin
 * See LICENSES/MIT.txt.
 */
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <oaidl.h>
#include <winstring.h>

/* The error objects of automation: CreateErrorInfo makes one, SetErrorInfo hands it to the thread, GetErrorInfo takes it back
 * and leaves the thread without one. */

typedef struct
{
	IErrorInfo error;
	ICreateErrorInfo create;
	LONG refs;
	GUID guid;
	BSTR source, description, help_file;
	DWORD help_context;
} error_object;

static BOOL same_iid(REFIID left, REFIID right)
{
	return !memcmp(left, right, sizeof(IID));
}

static error_object *from_error(IErrorInfo *iface)
{
	return CONTAINING_RECORD(iface, error_object, error);
}

static error_object *from_create(ICreateErrorInfo *iface)
{
	return CONTAINING_RECORD(iface, error_object, create);
}

static HRESULT query(error_object *object, REFIID riid, void **out)
{
	if (!out)
		return E_POINTER;
	if (same_iid(riid, &IID_IUnknown) || same_iid(riid, &IID_IErrorInfo))
		*out = &object->error;
	else if (same_iid(riid, &IID_ICreateErrorInfo))
		*out = &object->create;
	else {
		*out = NULL;
		return E_NOINTERFACE;
	}
	InterlockedIncrement(&object->refs);
	return S_OK;
}

static ULONG release(error_object *object)
{
	LONG refs = InterlockedDecrement(&object->refs);
	if (!refs) {
		SysFreeString(object->source);
		SysFreeString(object->description);
		SysFreeString(object->help_file);
		HeapFree(GetProcessHeap(), 0, object);
	}
	return refs;
}

// A copy the caller owns, or NULL with E_OUTOFMEMORY when there is text and no room for it.
static HRESULT give_text(BSTR text, BSTR *out)
{
	if (!out)
		return E_INVALIDARG;
	*out = text ? SysAllocStringLen(text, SysStringLen(text)) : NULL;
	return text && !*out ? E_OUTOFMEMORY : S_OK;
}

static HRESULT keep_text(BSTR *field, LPOLESTR text)
{
	BSTR copy = text ? SysAllocString(text) : NULL;
	if (text && !copy)
		return E_OUTOFMEMORY;
	SysFreeString(*field);
	*field = copy;
	return S_OK;
}

static HRESULT WINAPI error_QueryInterface(IErrorInfo *iface, REFIID riid, void **out) { return query(from_error(iface), riid, out); }
static ULONG WINAPI error_AddRef(IErrorInfo *iface) { return InterlockedIncrement(&from_error(iface)->refs); }
static ULONG WINAPI error_Release(IErrorInfo *iface) { return release(from_error(iface)); }

static HRESULT WINAPI error_GetGUID(IErrorInfo *iface, GUID *guid)
{
	if (!guid)
		return E_INVALIDARG;
	*guid = from_error(iface)->guid;
	return S_OK;
}

static HRESULT WINAPI error_GetSource(IErrorInfo *iface, BSTR *out) { return give_text(from_error(iface)->source, out); }
static HRESULT WINAPI error_GetDescription(IErrorInfo *iface, BSTR *out) { return give_text(from_error(iface)->description, out); }
static HRESULT WINAPI error_GetHelpFile(IErrorInfo *iface, BSTR *out) { return give_text(from_error(iface)->help_file, out); }

static HRESULT WINAPI error_GetHelpContext(IErrorInfo *iface, DWORD *out)
{
	if (!out)
		return E_INVALIDARG;
	*out = from_error(iface)->help_context;
	return S_OK;
}

static const IErrorInfoVtbl error_vtbl = {
	error_QueryInterface, error_AddRef, error_Release, error_GetGUID, error_GetSource, error_GetDescription, error_GetHelpFile,
	error_GetHelpContext,
};

static HRESULT WINAPI create_QueryInterface(ICreateErrorInfo *iface, REFIID riid, void **out) { return query(from_create(iface), riid, out); }
static ULONG WINAPI create_AddRef(ICreateErrorInfo *iface) { return InterlockedIncrement(&from_create(iface)->refs); }
static ULONG WINAPI create_Release(ICreateErrorInfo *iface) { return release(from_create(iface)); }

static HRESULT WINAPI create_SetGUID(ICreateErrorInfo *iface, REFGUID guid)
{
	from_create(iface)->guid = *guid;
	return S_OK;
}

static HRESULT WINAPI create_SetSource(ICreateErrorInfo *iface, LPOLESTR text) { return keep_text(&from_create(iface)->source, text); }
static HRESULT WINAPI create_SetDescription(ICreateErrorInfo *iface, LPOLESTR text) { return keep_text(&from_create(iface)->description, text); }
static HRESULT WINAPI create_SetHelpFile(ICreateErrorInfo *iface, LPOLESTR text) { return keep_text(&from_create(iface)->help_file, text); }

static HRESULT WINAPI create_SetHelpContext(ICreateErrorInfo *iface, DWORD context)
{
	from_create(iface)->help_context = context;
	return S_OK;
}

static const ICreateErrorInfoVtbl create_vtbl = {
	create_QueryInterface, create_AddRef, create_Release, create_SetGUID, create_SetSource, create_SetDescription, create_SetHelpFile,
	create_SetHelpContext,
};

HRESULT WINAPI CreateErrorInfo(ICreateErrorInfo **out)
{
	if (!out)
		return E_INVALIDARG;
	error_object *object = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *object);
	*out = NULL;
	if (!object)
		return E_OUTOFMEMORY;
	object->error.lpVtbl = &error_vtbl;
	object->create.lpVtbl = &create_vtbl;
	object->refs = 1;
	*out = &object->create;
	return S_OK;
}

static INIT_ONCE slot_once = INIT_ONCE_STATIC_INIT;
static DWORD slot = TLS_OUT_OF_INDEXES;

static BOOL CALLBACK make_slot(INIT_ONCE *once, void *parameter, void **context)
{
	slot = TlsAlloc();
	return slot != TLS_OUT_OF_INDEXES;
}

static BOOL have_slot(void)
{
	return InitOnceExecuteOnce(&slot_once, make_slot, NULL, NULL);
}

HRESULT WINAPI SetErrorInfo(ULONG reserved, IErrorInfo *error)
{
	if (reserved)
		return E_INVALIDARG;
	if (!have_slot())
		return E_OUTOFMEMORY;
	IErrorInfo *old = TlsGetValue(slot);
	if (error)
		IErrorInfo_AddRef(error);
	TlsSetValue(slot, error);
	if (old)
		IErrorInfo_Release(old);
	return S_OK;
}

HRESULT WINAPI GetErrorInfo(ULONG reserved, IErrorInfo **out)
{
	if (!out)
		return E_INVALIDARG;
	*out = NULL;
	if (reserved)
		return E_INVALIDARG;
	if (!have_slot())
		return S_FALSE;
	*out = TlsGetValue(slot);
	if (!*out)
		return S_FALSE;
	TlsSetValue(slot, NULL);
	return S_OK;
}

/* The Windows Runtime's error objects (roerrorapi.h), which share the thread's slot with those of automation, as the documentation of
 * SetRestrictedErrorInfo says: RoOriginateError and its relatives put an IRestrictedErrorInfo there, which is also the IErrorInfo
 * GetErrorInfo gives, with the message as its description. GetRestrictedErrorInfo takes it from the thread, and any other error object
 * there is removed. A success code, or an empty message, originates nothing; no message originates the system's message for the error.
 * A message is read up to its length, its first null or 512 characters. There is no debugger to tell, nor a stack to capture. */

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

static const IID IID_IRestrictedErrorInfo = {0x82ba7092, 0x4c88, 0x427d, {0xa7, 0xbc, 0x16, 0xdd, 0x93, 0xfe, 0xb6, 0x7e}};
static const IID IID_IAgileObject_ = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
#define MESSAGE_LIMIT 512

typedef struct {
	IRestrictedErrorInfo restricted;
	IErrorInfo error;
	LONG refs;
	HRESULT code;
	BSTR message;
} restricted_object;

static restricted_object *from_restricted(IRestrictedErrorInfo *iface) { return CONTAINING_RECORD(iface, restricted_object, restricted); }
static restricted_object *from_restricted_error(IErrorInfo *iface) { return CONTAINING_RECORD(iface, restricted_object, error); }

static HRESULT restricted_query(restricted_object *object, REFIID riid, void **out)
{
	if (!out)
		return E_POINTER;
	if (same_iid(riid, &IID_IUnknown) || same_iid(riid, &IID_IRestrictedErrorInfo) || same_iid(riid, &IID_IAgileObject_))
		*out = &object->restricted;
	else if (same_iid(riid, &IID_IErrorInfo))
		*out = &object->error;
	else {
		*out = NULL;
		return E_NOINTERFACE;
	}
	InterlockedIncrement(&object->refs);
	return S_OK;
}

static ULONG restricted_release(restricted_object *object)
{
	LONG refs = InterlockedDecrement(&object->refs);
	if (!refs) {
		SysFreeString(object->message);
		HeapFree(GetProcessHeap(), 0, object);
	}
	return refs;
}

static HRESULT WINAPI restricted_QueryInterface(IRestrictedErrorInfo *iface, REFIID riid, void **out)
{
	return restricted_query(from_restricted(iface), riid, out);
}
static ULONG WINAPI restricted_AddRef(IRestrictedErrorInfo *iface) { return InterlockedIncrement(&from_restricted(iface)->refs); }
static ULONG WINAPI restricted_Release(IRestrictedErrorInfo *iface) { return restricted_release(from_restricted(iface)); }

static HRESULT WINAPI restricted_GetErrorDetails(IRestrictedErrorInfo *iface, BSTR *description, HRESULT *code, BSTR *restricted, BSTR *sid)
{
	restricted_object *object = from_restricted(iface);
	if (!description || !code || !restricted || !sid)
		return E_INVALIDARG;
	*description = *restricted = *sid = NULL;
	*code = object->code;
	if (FAILED(give_text(object->message, description)) || FAILED(give_text(object->message, restricted))) {
		SysFreeString(*description);
		*description = NULL;
		return E_OUTOFMEMORY;
	}
	return S_OK;
}

static HRESULT WINAPI restricted_GetReference(IRestrictedErrorInfo *iface, BSTR *reference)
{
	if (!reference)
		return E_INVALIDARG;
	*reference = NULL;
	return S_OK;
}

static const IRestrictedErrorInfoVtbl restricted_vtbl = {restricted_QueryInterface, restricted_AddRef, restricted_Release,
	restricted_GetErrorDetails, restricted_GetReference};

static HRESULT WINAPI restricted_error_QueryInterface(IErrorInfo *iface, REFIID riid, void **out)
{
	return restricted_query(from_restricted_error(iface), riid, out);
}
static ULONG WINAPI restricted_error_AddRef(IErrorInfo *iface) { return InterlockedIncrement(&from_restricted_error(iface)->refs); }
static ULONG WINAPI restricted_error_Release(IErrorInfo *iface) { return restricted_release(from_restricted_error(iface)); }

static HRESULT WINAPI restricted_error_GetGUID(IErrorInfo *iface, GUID *guid)
{
	if (!guid)
		return E_INVALIDARG;
	memset(guid, 0, sizeof *guid);
	return S_OK;
}

static HRESULT WINAPI restricted_error_GetSource(IErrorInfo *iface, BSTR *out) { return give_text(NULL, out); }
static HRESULT WINAPI restricted_error_GetDescription(IErrorInfo *iface, BSTR *out) { return give_text(from_restricted_error(iface)->message, out); }
static HRESULT WINAPI restricted_error_GetHelpFile(IErrorInfo *iface, BSTR *out) { return give_text(NULL, out); }

static HRESULT WINAPI restricted_error_GetHelpContext(IErrorInfo *iface, DWORD *out)
{
	if (!out)
		return E_INVALIDARG;
	*out = 0;
	return S_OK;
}

static const IErrorInfoVtbl restricted_error_vtbl = {restricted_error_QueryInterface, restricted_error_AddRef, restricted_error_Release,
	restricted_error_GetGUID, restricted_error_GetSource, restricted_error_GetDescription, restricted_error_GetHelpFile,
	restricted_error_GetHelpContext};

/* A new error object of the code and message, which the thread gets. */
static BOOL originate(HRESULT code, const WCHAR *message, UINT length)
{
	restricted_object *object = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *object);
	WCHAR *system = NULL;
	if (!object)
		return FALSE;
	if (!message) {
		length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0,
			(WCHAR *)&system, 0, NULL);
		if (!length)
			length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, E_FAIL,
				0, (WCHAR *)&system, 0, NULL);
		message = system ? system : L"";
	}
	object->restricted.lpVtbl = &restricted_vtbl;
	object->error.lpVtbl = &restricted_error_vtbl;
	object->refs = 1;
	object->code = code;
	object->message = SysAllocStringLen(message, length);
	if (system)
		LocalFree(system);
	if (!object->message) {
		HeapFree(GetProcessHeap(), 0, object);
		return FALSE;
	}
	SetErrorInfo(0, &object->error);
	restricted_release(object);
	return TRUE;
}

/* The message's length as RoOriginateErrorW reads it. */
static UINT message_length(const WCHAR *message, UINT limit)
{
	if (!limit || limit > MESSAGE_LIMIT)
		limit = MESSAGE_LIMIT;
	UINT length = 0;
	while (length < limit && message[length])
		++length;
	return length;
}

BOOL WINAPI RoOriginateErrorW(HRESULT error, UINT limit, PCWSTR message)
{
	if (SUCCEEDED(error))
		return FALSE;
	if (!message) {
		originate(error, NULL, 0);
		return FALSE;
	}
	const UINT length = message_length(message, limit);
	return length ? originate(error, message, length) : FALSE;
}

BOOL WINAPI RoOriginateError(HRESULT error, HSTRING message)
{
	UINT32 length = 0;
	const WCHAR *text = message ? WindowsGetStringRawBuffer(message, &length) : NULL;
	return RoOriginateErrorW(error, length, text);
}

BOOL WINAPI RoOriginateLanguageException(HRESULT error, HSTRING message, IUnknown *exception)
{
	return RoOriginateError(error, message);
}

BOOL WINAPI RoTransformErrorW(HRESULT old_error, HRESULT new_error, UINT limit, PCWSTR message)
{
	if (old_error == new_error || (SUCCEEDED(old_error) && SUCCEEDED(new_error)))
		return FALSE;
	return RoOriginateErrorW(new_error, limit, message);
}

BOOL WINAPI RoTransformError(HRESULT old_error, HRESULT new_error, HSTRING message)
{
	UINT32 length = 0;
	const WCHAR *text = message ? WindowsGetStringRawBuffer(message, &length) : NULL;
	return RoTransformErrorW(old_error, new_error, length, text);
}

HRESULT WINAPI GetRestrictedErrorInfo(IRestrictedErrorInfo **out)
{
	IErrorInfo *error = NULL;
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (GetErrorInfo(0, &error) != S_OK || !error)
		return S_FALSE;
	HRESULT result = IErrorInfo_QueryInterface(error, &IID_IRestrictedErrorInfo, (void **)out);
	IErrorInfo_Release(error);
	return SUCCEEDED(result) ? S_OK : S_FALSE;
}

HRESULT WINAPI SetRestrictedErrorInfo(IRestrictedErrorInfo *info)
{
	IErrorInfo *error = NULL;
	if (info) {
		HRESULT result = info->lpVtbl->QueryInterface(info, &IID_IErrorInfo, (void **)&error);
		if (FAILED(result))
			return result;
	}
	HRESULT result = SetErrorInfo(0, error);
	if (error)
		IErrorInfo_Release(error);
	return result;
}

HRESULT WINAPI RoGetMatchingRestrictedErrorInfo(HRESULT error, IRestrictedErrorInfo **out)
{
	IRestrictedErrorInfo *found = NULL;
	BSTR description = NULL, restricted = NULL, sid = NULL;
	HRESULT code = S_OK;
	if (!out)
		return E_POINTER;
	*out = NULL;
	/* The thread keeps its object: it is given back after the look. */
	if (GetRestrictedErrorInfo(&found) == S_OK) {
		SetRestrictedErrorInfo(found);
		if (SUCCEEDED(found->lpVtbl->GetErrorDetails(found, &description, &code, &restricted, &sid)) && code == error) {
			SysFreeString(description);
			SysFreeString(restricted);
			*out = found;
			return S_OK;
		}
		SysFreeString(description);
		SysFreeString(restricted);
		found->lpVtbl->Release(found);
	}
	if (!originate(error, NULL, 0))
		return E_OUTOFMEMORY;
	if (GetRestrictedErrorInfo(out) != S_OK)
		return E_FAIL;
	SetRestrictedErrorInfo(*out);
	return S_OK;
}

HRESULT WINAPI RoCaptureErrorContext(HRESULT error) { return S_OK; }

void WINAPI RoClearError(void) { SetErrorInfo(0, NULL); }
