/* An object stub with an NDR32 syntax-table entry. The channel gives it an in-memory buffer so no RPC listener is needed. */
#define WIN32_LEAN_AND_MEAN
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <objbase.h>
#include <rpc.h>
#include <rpcndr.h>
#include <rpcproxy.h>

static LONG received, reply;

static LONG WINAPI method(void *server, LONG value)
{
	received = value;
	return value + 3;
}

static ULONG WINAPI reference(IRpcChannelBuffer *channel) { return 1; }
static HRESULT WINAPI destination(IRpcChannelBuffer *channel, DWORD *context, void **data)
{
	*context = MSHCTX_LOCAL;
	*data = NULL;
	return S_OK;
}
static HRESULT WINAPI give_buffer(IRpcChannelBuffer *channel, RPCOLEMESSAGE *message, REFIID iid)
{
	if (message->cbBuffer != sizeof reply)
		return E_FAIL;
	message->Buffer = &reply;
	return S_OK;
}
static IRpcChannelBufferVtbl channel_table = {.AddRef = reference, .Release = reference, .GetBuffer = give_buffer, .GetDestCtx = destination};
static IRpcChannelBuffer channel = {&channel_table};

int raven_entry(void)
{
	LONG (WINAPI *stub3)(IRpcStubBuffer *, IRpcChannelBuffer *, RPC_MESSAGE *, DWORD *) =
		(void *)GetProcAddress(LoadLibraryW(L"rpcrt4.dll"), "NdrStubCall3");
	if (!stub3)
		return 1;
	/* Interpreted object proc 3, an in LONG and a returned LONG. The offsets are guest stack offsets from the object pointer. */
	static const BYTE ndr32_proc[] = {
		0x33, 0x04, 3, 0, 3 * sizeof(void *), 0, 4, 0, 4, 0, 0, 2,
		0x48, 0, sizeof(void *), 0, 0x08, 0, 0x70, 0, 2 * sizeof(void *), 0, 0x08, 0
	};
	static const USHORT offsets[] = {0, 0, 0, 0};
	static const IID object_iid = {0x0d3c0eb7, 0x3741, 0x49e3, {0x8b, 0xf4, 0xf8, 0x2a, 0x12, 0x29, 0x47, 0xc8}};
	static RPC_SYNTAX_IDENTIFIER ndr64 = {{0x71710533, 0xbeba, 0x4937, {0x83, 0x19, 0xb5, 0xdb, 0xef, 0x9c, 0xcc, 0x36}}, {1, 0}};
	static MIDL_SYNTAX_INFO syntax = {
		{{0x8a885d04, 0x1ceb, 0x11c9, {0x9f, 0xe8, 0x08, 0x00, 0x2b, 0x10, 0x48, 0x60}}, {2, 0}},
		NULL, (PFORMAT_STRING)ndr32_proc, offsets,
	};
	static const MIDL_STUB_DESC description = {0};
	static const MIDL_SERVER_INFO server = {.pStubDesc = &description, .nCount = 1, .pSyntaxInfo = &syntax};
	static CInterfaceStubVtbl header = {{&object_iid, &server, ARRAYSIZE(offsets), NULL}};
	static void *const object_table[] = {NULL, NULL, NULL, method};
	const void *const object = object_table;
	CStdStubBuffer stub = {(IRpcStubBufferVtbl *)&header.Vtbl, 1, (IUnknown *)&object};
	LONG input = 7;
	RPC_MESSAGE message = {0};
	message.DataRepresentation = 0x10;
	message.ProcNum = 3;
	message.Buffer = &input;
	message.BufferLength = sizeof input;
	message.TransferSyntax = &ndr64;
	DWORD phase;
	if (stub3((IRpcStubBuffer *)&stub, &channel, &message, &phase) != HRESULT_FROM_WIN32(RPC_S_UNSUPPORTED_TRANS_SYN) || received)
		return 2;
	message.TransferSyntax = &syntax.TransferSyntax;
	if (stub3((IRpcStubBuffer *)&stub, &channel, &message, &phase) != S_OK || received != 7 || reply != 10 ||
		message.BufferLength != sizeof reply || phase != STUB_UNMARSHAL)
		return 3;
	return 0;
}
