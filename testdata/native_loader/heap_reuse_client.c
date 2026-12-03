/* Separate same-size chunks with busy guards so coalescing cannot hide the free-list order. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifdef _WIN64
/* The default guest heap keeps its free-list links in the retired payload. Fault-inject a null link and check that the
 * next operation terminates with STATUS_HEAP_CORRUPTION instead of touching an invalid neighbor. */
static int corrupt_free_list(WCHAR operation)
{
	HANDLE heap = HeapCreate(0, 0, 0);
	void *block = heap ? HeapAlloc(heap, 0, 144) : NULL;
	void *guard = block ? HeapAlloc(heap, 0, 32) : NULL;
	void *second = guard ? HeapAlloc(heap, 0, 144) : NULL;
	void *end = second ? HeapAlloc(heap, 0, 32) : NULL;
	if (!end || !HeapFree(heap, 0, block))
		return 7;
	((volatile ULONG_PTR *)block)[operation == L'a' ? 1 : 0] = 0;
	if (operation == L'p')
		HeapAlloc(heap, 0, 144);
	else
		HeapFree(heap, 0, operation == L'a' ? second : guard);
	return 9;
}
#endif

int raven_entry(void)
{
#ifdef _WIN64
	const WCHAR *command = GetCommandLineW();
	const int length = lstrlenW(command);
	if (length >= 11 && !lstrcmpW(command + length - 11, L"--corrupt-p"))
		return corrupt_free_list(L'p');
	if (length >= 11 && !lstrcmpW(command + length - 11, L"--corrupt-a"))
		return corrupt_free_list(L'a');
	if (length >= 11 && !lstrcmpW(command + length - 11, L"--corrupt-c"))
		return corrupt_free_list(L'c');
#endif
	HANDLE heap = HeapCreate(0, 0, 0);
	if (!heap)
		return 1;
	void *first = HeapAlloc(heap, 0, 144);
	void *guard = HeapAlloc(heap, 0, 32);
	void *second = HeapAlloc(heap, 0, 144);
	void *end = HeapAlloc(heap, 0, 32);
	if (!first || !guard || !second || !end || !HeapFree(heap, 0, first) || !HeapFree(heap, 0, second))
		return 2;
	void *a = HeapAlloc(heap, 0, 144), *b = HeapAlloc(heap, 0, 144);
	if (a != first || b != second)
		return 3;
#ifdef _WIN64
	const SIZE_T threshold = 0xfe000;
#else
	const SIZE_T threshold = 0x7f000;
#endif
	void *small = HeapAlloc(heap, 0, threshold - 64);
	void *large = HeapAlloc(heap, 0, threshold);
	if (!small || !large)
		return 4;
	/* Only a dedicated mapping starts within one header of its payload. In x86 the compatibility arena is not registered with
	 * VirtualQuery, so compare offsets within the mapped pages instead. */
#ifdef _WIN64
	MEMORY_BASIC_INFORMATION small_info, large_info;
	if (!VirtualQuery(small, &small_info, sizeof small_info) || !VirtualQuery(large, &large_info, sizeof large_info))
		return 4;
	const ULONG_PTR small_offset = (ULONG_PTR)small - (ULONG_PTR)small_info.AllocationBase;
	const ULONG_PTR large_offset = (ULONG_PTR)large - (ULONG_PTR)large_info.AllocationBase;
	if (small_offset < 64 || large_offset >= 64)
		return 5;
#else
	if (((ULONG_PTR)small & 0xfff) == 16 || ((ULONG_PTR)large & 0xfff) != 16)
		return 5;
#endif
	if (!HeapFree(heap, 0, small) || !HeapFree(heap, 0, large) || !HeapFree(heap, 0, a) || !HeapFree(heap, 0, b) ||
		!HeapFree(heap, 0, guard) || !HeapFree(heap, 0, end) || !HeapDestroy(heap))
		return 6;
	return 0;
}
