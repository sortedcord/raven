/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Mirko Brombin
 * See LICENSES/MIT.txt.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* Each submission is posted to the completion port with the work item as its key. The runtime lays out both structures. */
struct thread_pool_work {
	void (CALLBACK *callback)(void *instance, void *context, void *work);
	void *context;
	void *handle;
	volatile LONG pending;
};

struct thread_pool_queue {
	BOOL (WINAPI *dequeue)(HANDLE port, DWORD *bytes, ULONG_PTR *key, LPOVERLAPPED *operation, DWORD timeout);
	HANDLE port;
	volatile LONG free;
	volatile LONG queued;
	volatile LONG taken;
};

#ifndef _WIN64
__declspec(dllexport)
#endif
DWORD WINAPI RavenThreadpoolWorker(struct thread_pool_queue *pool)
{
	for (;;) {
		DWORD bytes = 0;
		ULONG_PTR key = 0;
		LPOVERLAPPED operation = NULL;
		ULONG_PTR instance[8] = {0};
		InterlockedIncrement(&pool->free);
		pool->dequeue(pool->port, &bytes, &key, &operation, INFINITE);
		InterlockedDecrement(&pool->free);
		if (!key)
			continue;
		InterlockedDecrement(&pool->queued);
		InterlockedIncrement(&pool->taken);
		struct thread_pool_work *work = (struct thread_pool_work *)key;
		if (bytes == 2) {
			/* A pool timer is either queued (1), running (2), or cancelled before dispatch (3). */
			if (InterlockedCompareExchange(&work->pending, 2, 1) == 1)
				work->callback(instance, work->context, work->handle);
			InterlockedExchange(&work->pending, 0);
			continue;
		}
		/* A timer-queue callback takes only the context and a timeout flag. */
		if (bytes == 1)
			((WAITORTIMERCALLBACK)work->callback)(work->context, TRUE);
		else
			work->callback(instance, work->context, work->handle);
		InterlockedDecrement(&work->pending);
	}
}
