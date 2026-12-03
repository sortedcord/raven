#define CINTERFACE
#define COBJMACROS
#define INITGUID
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <ctxtcall.h>

struct crossing {
	IContextCallback *context;
	DWORD owner, called;
	HRESULT result;
};

static HRESULT WINAPI on_owner(ComCallData *data)
{
	struct crossing *call = data->pUserDefined;
	call->called = GetCurrentThreadId();
	return call->called == call->owner ? S_FALSE : E_FAIL;
}

static DWORD WINAPI from_mta(void *state)
{
	struct crossing *call = state;
	if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
		return 1;
	ComCallData data = {0, 0, call};
	call->result = IContextCallback_ContextCallback(call->context, on_owner, &data, &IID_IUnknown, 3, NULL);
	CoUninitialize();
	return 0;
}

int raven_entry(void)
{
	if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))
		return 1;
	struct crossing call = {NULL, GetCurrentThreadId()};
	if (CoGetObjectContext(&IID_IContextCallback, (void **)&call.context) != S_OK || !call.context)
		return 2;
	HANDLE caller = CreateThread(NULL, 0, from_mta, &call, 0, NULL);
	if (!caller)
		return 3;
	DWORD index = 0;
	if (CoWaitForMultipleHandles(0, 5000, 1, &caller, &index) != S_OK)
		return 4;
	CloseHandle(caller);
	if (call.called != call.owner || call.result != S_FALSE)
		return 5;
	CoUninitialize();
	ComCallData data = {0, 0, &call};
	call.called = 0;
	if (IContextCallback_ContextCallback(call.context, on_owner, &data, &IID_IUnknown, 3, NULL) != RPC_E_DISCONNECTED || call.called)
		return 6;
	IContextCallback_Release(call.context);
	return 0;
}
