/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Aditya Gupta
 * See LICENSES/MIT.txt.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* The runtime's performance counter uses 100-nanosecond ticks. */
__declspec(dllexport) BOOL WINAPI RavenQueryPerformanceFrequency(LARGE_INTEGER *out)
{
	out->QuadPart = 10000000;
	return TRUE;
}
