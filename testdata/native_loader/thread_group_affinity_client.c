/* GROUP_AFFINITY uses a guest-sized mask followed by four words. Verify the layout and the current one-group contract. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static BOOL plain_group(const GROUP_AFFINITY *group, DWORD_PTR mask)
{
	return group->Mask == mask && !group->Group && !group->Reserved[0] && !group->Reserved[1] && !group->Reserved[2];
}

int raven_entry(void)
{
	const HANDLE thread = GetCurrentThread();
	SYSTEM_INFO system, native;
	GetSystemInfo(&system);
	GetNativeSystemInfo(&native);
#ifdef _WIN64
	const WORD expected_arch = PROCESSOR_ARCHITECTURE_AMD64;
#else
	const WORD expected_arch = PROCESSOR_ARCHITECTURE_INTEL;
#endif
	if (system.wProcessorArchitecture != expected_arch || native.wProcessorArchitecture != PROCESSOR_ARCHITECTURE_AMD64 ||
		native.dwActiveProcessorMask != system.dwActiveProcessorMask)
		return 7;
	struct { GROUP_AFFINITY group; DWORD guard; } previous = {{0}, 0xa5a5a5a5};
	const DWORD_PTR mask = system.dwActiveProcessorMask;
	DWORD_PTR process_mask = 0, system_mask = 0;
	if (!mask || !GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask) || process_mask != mask || system_mask != mask)
		return 1;
	if (!GetThreadGroupAffinity(thread, &previous.group))
		return 5;
	if (!plain_group(&previous.group, mask) || previous.guard != 0xa5a5a5a5)
		return 6;
	GROUP_AFFINITY wanted = {mask};
	previous.group = (GROUP_AFFINITY){0, 0xffff, {1, 2, 3}};
	if (!SetThreadGroupAffinity(thread, &wanted, &previous.group) || !plain_group(&previous.group, mask) || previous.guard != 0xa5a5a5a5 ||
		!SetThreadGroupAffinity(thread, &wanted, NULL))
		return 2;
	wanted.Group = 1;
	if (SetThreadGroupAffinity(thread, &wanted, NULL) || GetLastError() != ERROR_INVALID_PARAMETER)
		return 3;
	wanted.Group = 0;
	wanted.Mask = 0;
	if (SetThreadGroupAffinity(thread, &wanted, NULL) || GetLastError() != ERROR_INVALID_PARAMETER)
		return 4;
	return 0;
}
