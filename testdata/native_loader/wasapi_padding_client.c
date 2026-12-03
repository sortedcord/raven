/* This opt-in integration test writes silence and needs a working PulseAudio-compatible backend. It checks that the app can
 * refill frames already read by the audio engine, even though the playback clock has not reached those frames yet. */
#define WIN32_LEAN_AND_MEAN
#define INITGUID
#define COBJMACROS
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

int raven_entry(void)
{
	IMMDeviceEnumerator *devices = NULL;
	IMMDevice *device = NULL;
	IAudioClient *client = NULL;
	IAudioRenderClient *render = NULL;
	IAudioClock *clock = NULL;
	WAVEFORMATEX *format = NULL;
	UINT32 frames = 0;
	BYTE *data;
	static const GUID enumerator = {0xbcde0395, 0xe52f, 0x467c, {0x8e,0x3d,0xc4,0x57,0x92,0x91,0x69,0x2e}};
	if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)) ||
		FAILED(CoCreateInstance(&enumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator, (void **)&devices)) ||
		FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices, eRender, eConsole, &device)) ||
		FAILED(IMMDevice_Activate(device, &IID_IAudioClient, CLSCTX_INPROC_SERVER, NULL, (void **)&client)) ||
		FAILED(IAudioClient_GetMixFormat(client, &format)) || FAILED(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, 0, 4000000, 0, format, NULL)) ||
		FAILED(IAudioClient_GetBufferSize(client, &frames)) ||
		FAILED(IAudioClient_GetService(client, &IID_IAudioRenderClient, (void **)&render)) ||
		FAILED(IAudioClient_GetService(client, &IID_IAudioClock, (void **)&clock)))
		return 1;
	if (FAILED(IAudioRenderClient_GetBuffer(render, frames, &data)) ||
		FAILED(IAudioRenderClient_ReleaseBuffer(render, frames, AUDCLNT_BUFFERFLAGS_SILENT)) || FAILED(IAudioClient_Start(client)))
		return 2;
	int result = 3;
	for (unsigned attempt = 0; attempt < 120; ++attempt) {
		UINT32 padding;
		UINT64 played;
		if (FAILED(IAudioClient_GetCurrentPadding(client, &padding)) || FAILED(IAudioClock_GetPosition(clock, &played, NULL)))
			break;
		played /= format->nBlockAlign;
		if (padding <= frames && frames - padding > played + 10) {
			if (FAILED(IAudioRenderClient_GetBuffer(render, frames - padding, &data)))
				return 4;
			IAudioRenderClient_ReleaseBuffer(render, 0, 0);
			char line[100];
			wsprintfA(line, "engine consumed %lu frames; playback clock %lu frames\r\n", (DWORD)(frames - padding), (DWORD)played);
			DWORD written;
			WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, lstrlenA(line), &written, NULL);
			result = 0;
			break;
		}
		Sleep(2);
	}
	IAudioClient_Stop(client);
	IAudioClock_Release(clock);
	IAudioRenderClient_Release(render);
	IAudioClient_Release(client);
	IMMDevice_Release(device);
	IMMDeviceEnumerator_Release(devices);
	CoTaskMemFree(format);
	CoUninitialize();
	return result;
}
