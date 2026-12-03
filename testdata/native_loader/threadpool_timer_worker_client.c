#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define RUNS 24
static HANDLE done;
static DWORD threads[RUNS];
static PTP_TIMER expected;
static unsigned index;

static void CALLBACK fired(PTP_CALLBACK_INSTANCE instance, void *context, PTP_TIMER timer)
{
	if (instance && timer == expected && context == &expected)
		threads[index] = GetCurrentThreadId();
	SetEvent(done);
}

int raven_entry(void)
{
	done = CreateEventW(NULL, FALSE, FALSE, NULL);
	expected = CreateThreadpoolTimer(fired, &expected, NULL);
	if (!done || !expected)
		return 1;
	const FILETIME soon = {(DWORD)-10000, (DWORD)-1};
	for (index = 0; index < RUNS; ++index) {
		SetThreadpoolTimer(expected, &soon, 0, 0);
		if (WaitForSingleObject(done, 5000) != WAIT_OBJECT_0)
			return 2;
		WaitForThreadpoolTimerCallbacks(expected, FALSE);
		if (!threads[index])
			return 3;
	}
	unsigned distinct = 0;
	for (unsigned i = 0; i < RUNS; ++i) {
		unsigned first = 0;
		while (threads[first] != threads[i])
			++first;
		if (first == i)
			++distinct;
	}
	CloseThreadpoolTimer(expected);
	CloseHandle(done);
	/* Sequential callbacks in an otherwise idle pool should reuse workers, not start one thread per firing. */
	return distinct < RUNS ? 0 : 4;
}
