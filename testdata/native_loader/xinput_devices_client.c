#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>

/* The opt-in backend still exposes the same ABI and rejects out-of-range slots in every supported library. The disconnected test
 * also works on a machine with controllers: it checks an empty slot when one exists and validates real results otherwise. */
int raven_entry(void)
{
	const WCHAR *libraries[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll", L"xinputuap.dll"};
	for (unsigned dll = 0; dll < ARRAYSIZE(libraries); ++dll) {
		HMODULE module = LoadLibraryW(libraries[dll]);
		DWORD (WINAPI *state)(DWORD, XINPUT_STATE *) = module ? (void *)GetProcAddress(module, "XInputGetState") : NULL;
		DWORD (WINAPI *caps)(DWORD, DWORD, XINPUT_CAPABILITIES *) = module ? (void *)GetProcAddress(module, "XInputGetCapabilities") : NULL;
		DWORD (WINAPI *rumble)(DWORD, XINPUT_VIBRATION *) = module ? (void *)GetProcAddress(module, "XInputSetState") : NULL;
		if (!state || !caps || !rumble)
			return 1 + dll;
		struct { XINPUT_STATE state; DWORD guard; } out = {{0}, 0x12345678};
		struct { XINPUT_CAPABILITIES caps; DWORD guard; } found = {{0}, 0xa5a5a5a5};
		XINPUT_VIBRATION vibration = {0};
		if (state(4, &out.state) != ERROR_BAD_ARGUMENTS || caps(4, 0, &found.caps) != ERROR_BAD_ARGUMENTS ||
			rumble(4, &vibration) != ERROR_BAD_ARGUMENTS)
			return 5 + dll;
		for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
			const DWORD result = state(i, &out.state);
			if (result && result != ERROR_DEVICE_NOT_CONNECTED)
				return 9 + dll;
			if (caps(i, XINPUT_FLAG_GAMEPAD, &found.caps) != result || rumble(i, &vibration) != result ||
				out.guard != 0x12345678 || found.guard != 0xa5a5a5a5)
				return 13 + dll;
			if (!result && (!out.state.dwPacketNumber || found.caps.Type != XINPUT_DEVTYPE_GAMEPAD))
				return 17 + dll;
		}
		FreeLibrary(module);
	}
	return 0;
}
