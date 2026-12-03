/* The ANSI extended search returns ANSI records and a normal search handle on both architectures. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int raven_entry(void)
{
	char directory[MAX_PATH], path[MAX_PATH];
	DWORD length = GetTempPathA(MAX_PATH - 32, directory);
	if (!length || length >= MAX_PATH - 32)
		return 1;
	lstrcpyA(directory + length, "raven-find-first-file-ex");
	if (!CreateDirectoryA(directory, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
		return 2;
	char *name = lstrcpyA(path, directory) + lstrlenA(directory);
	const char *files[] = {"\\one.txt", "\\two.txt"};
	for (unsigned i = 0; i < ARRAYSIZE(files); ++i) {
		lstrcpyA(name, files[i]);
		HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		DWORD written;
		if (file == INVALID_HANDLE_VALUE || !WriteFile(file, "ab", i + 1, &written, NULL) || written != i + 1 || !CloseHandle(file))
			return 3;
	}

	WIN32_FIND_DATAA found;
	HANDLE search = FindFirstFileExA(path, FindExInfoStandard, &found, FindExSearchNameMatch, NULL, 0);
	if (search == INVALID_HANDLE_VALUE || lstrcmpA(found.cFileName, "two.txt") || found.nFileSizeLow != 2 || !FindClose(search))
		return 4;
	lstrcpyA(name, "\\*.txt");
	search = FindFirstFileExA(path, FindExInfoBasic, &found, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
	if (search == INVALID_HANDLE_VALUE || found.cAlternateFileName[0])
		return 5;
	const BOOL first_is_one = lstrcmpA(found.cFileName, "one.txt") == 0;
	if (lstrcmpA(found.cFileName, first_is_one ? "one.txt" : "two.txt") || !FindNextFileA(search, &found) ||
		lstrcmpA(found.cFileName, first_is_one ? "two.txt" : "one.txt") || found.cAlternateFileName[0] ||
		FindNextFileA(search, &found) || GetLastError() != ERROR_NO_MORE_FILES || !FindClose(search))
		return 6;

	if (FindFirstFileExA(path, FindExInfoMaxInfoLevel, &found, FindExSearchNameMatch, NULL, 0) != INVALID_HANDLE_VALUE ||
		GetLastError() != ERROR_INVALID_PARAMETER)
		return 7;
	lstrcpyA(name, "\\missing.txt");
	if (FindFirstFileExA(path, FindExInfoBasic, &found, FindExSearchNameMatch, NULL, 0) != INVALID_HANDLE_VALUE ||
		GetLastError() != ERROR_FILE_NOT_FOUND)
		return 8;
	for (unsigned i = 0; i < ARRAYSIZE(files); ++i) {
		lstrcpyA(name, files[i]);
		if (!DeleteFileA(path))
			return 9;
	}
	return RemoveDirectoryA(directory) ? 0 : 10;
}
