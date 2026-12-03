/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Aditya Gupta
 * See LICENSES/MIT.txt.
 */
#include "object.h"
#include "../raven-winrt/winrt.h"
#include <appmodel.h>

/* The packaged view can save state before closing. This delivers its close-time suspension notification; it does not freeze the
 * process or infer a background transition from a desktop focus change. */
#define SUSPEND_MS 5000

static const IID iid_suspending = {0x96061c05, 0x2dba, 0x4d08, {0xb0, 0xbd, 0x2b, 0x30, 0xa1, 0x31, 0xc6, 0xaa}};
static const IID iid_operation = {0x9da4ca41, 0x20e1, 0x4e9b, {0x9f, 0x65, 0xa9, 0xf4, 0x35, 0x34, 0x0c, 0x3a}};
static const IID iid_deferral = {0x59140509, 0x8bc9, 0x4eb4, {0xb6, 0x36, 0xda, 0xbd, 0xc4, 0xf4, 0x6f, 0x66}};

struct subscription {
	struct subscription *next;
	IUnknown *handler;
	LONG refs;
	INT64 token;
};

static SRWLOCK subscriptions_lock = SRWLOCK_INIT;
static struct subscription *subscriptions;
static INT64 next_token;

static void release_subscription(struct subscription *entry)
{
	if (!InterlockedDecrement(&entry->refs)) {
		release(entry->handler);
		FREE(entry);
	}
}

HRESULT WINAPI application_suspending_add(void *iface, IUnknown *handler, INT64 *token)
{
	if (!handler || !token)
		return E_INVALIDARG;
	struct subscription *entry = ALLOC(sizeof *entry);
	if (!entry)
		return E_OUTOFMEMORY;
	reference(entry->handler = handler);
	entry->refs = 1;
	entry->next = NULL;
	AcquireSRWLockExclusive(&subscriptions_lock);
	*token = entry->token = ++next_token;
	struct subscription **at = &subscriptions;
	while (*at)
		at = &(*at)->next;
	*at = entry;
	ReleaseSRWLockExclusive(&subscriptions_lock);
	return S_OK;
}

HRESULT WINAPI application_suspending_remove(void *iface, INT64 token)
{
	AcquireSRWLockExclusive(&subscriptions_lock);
	struct subscription **at = &subscriptions;
	while (*at && (*at)->token != token)
		at = &(*at)->next;
	struct subscription *entry = *at;
	if (entry)
		*at = entry->next;
	ReleaseSRWLockExclusive(&subscriptions_lock);
	if (entry)
		release_subscription(entry);
	return S_OK;
}

struct suspension {
	struct object base;
	SRWLOCK lock;
	ULONGLONG timeout;
	INT64 deadline;
	UINT32 pending;
	BOOL ended;
};

struct deferral {
	struct object base;
	struct suspension *suspension;
	LONG completed;
};

static BOOL expired(struct suspension *self) { return GetTickCount64() >= self->timeout; }

static HRESULT WINAPI complete(void *iface)
{
	struct deferral *self = (struct deferral *)owner(iface);
	if (InterlockedExchange(&self->completed, 1))
		return E_ILLEGAL_METHOD_CALL;
	AcquireSRWLockExclusive(&self->suspension->lock);
	--self->suspension->pending;
	ReleaseSRWLockExclusive(&self->suspension->lock);
	return S_OK;
}

static void destroy_deferral(struct object *base)
{
	struct deferral *self = (struct deferral *)base;
	release(face_of(&self->suspension->base, 0));
}

TABLE(deferral_table, 0, INSPECTABLE, (const void *)complete);
static const struct face_iid deferral_iids[] = {{&iid_deferral, 0}, {NULL, 0}};
static const struct kind deferral_kind = {"SuspendingDeferral", L"Windows.ApplicationModel.SuspendingDeferral", deferral_iids, destroy_deferral};

static HRESULT WINAPI get_deferral(void *iface, void **out)
{
	static const void *const *const tables[] = {deferral_table.slots};
	if (!out)
		return E_POINTER;
	*out = NULL;
	struct suspension *self = (struct suspension *)owner(iface);
	AcquireSRWLockExclusive(&self->lock);
	if (self->ended || expired(self)) {
		ReleaseSRWLockExclusive(&self->lock);
		return E_ILLEGAL_METHOD_CALL;
	}
	struct deferral *deferral = make(sizeof *deferral, &deferral_kind, tables, 1);
	if (!deferral) {
		ReleaseSRWLockExclusive(&self->lock);
		return E_OUTOFMEMORY;
	}
	++self->pending;
	deferral->suspension = self;
	reference(face_of(&self->base, 0));
	ReleaseSRWLockExclusive(&self->lock);
	*out = face_of(&deferral->base, 0);
	return S_OK;
}

static HRESULT WINAPI get_deadline(void *iface, INT64 *out)
{
	if (!out)
		return E_POINTER;
	*out = ((struct suspension *)owner(iface))->deadline;
	return S_OK;
}

TABLE(operation_table, 0, INSPECTABLE, (const void *)get_deferral, (const void *)get_deadline);
static const struct face_iid operation_iids[] = {{&iid_operation, 0}, {NULL, 0}};
static const struct kind operation_kind = {"SuspendingOperation", L"Windows.ApplicationModel.SuspendingOperation", operation_iids, NULL};

struct suspending_args { struct object base; IUnknown *operation; };
static void destroy_args(struct object *base) { release(((struct suspending_args *)base)->operation); }
static HRESULT WINAPI get_operation(void *iface, void **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = ((struct suspending_args *)owner(iface))->operation);
	return S_OK;
}

TABLE(args_table, 0, INSPECTABLE, (const void *)get_operation);
static const struct face_iid args_iids[] = {{&iid_suspending, 0}, {NULL, 0}};
static const struct kind args_kind = {"SuspendingEventArgs", L"Windows.ApplicationModel.SuspendingEventArgs", args_iids, destroy_args};

struct suspension *application_suspend_begin(void)
{
	UINT32 length = 0;
	if (GetCurrentApplicationUserModelId(&length, NULL) != ERROR_INSUFFICIENT_BUFFER)
		return NULL;
	AcquireSRWLockShared(&subscriptions_lock);
	size_t count = 0;
	for (const struct subscription *at = subscriptions; at; at = at->next)
		++count;
	struct subscription **snapshot = count ? ALLOC(count * sizeof *snapshot) : NULL;
	if (snapshot) {
		size_t index = 0;
		for (struct subscription *at = subscriptions; at; at = at->next) {
			InterlockedIncrement(&at->refs);
			snapshot[index++] = at;
		}
	}
	ReleaseSRWLockShared(&subscriptions_lock);
	if (!snapshot)
		return NULL;

	static const void *const *const op_tables[] = {operation_table.slots};
	static const void *const *const arg_tables[] = {args_table.slots};
	struct suspension *self = make(sizeof *self, &operation_kind, op_tables, 1);
	struct suspending_args *args = self ? make(sizeof *args, &args_kind, arg_tables, 1) : NULL;
	if (args) {
		FILETIME now;
		GetSystemTimeAsFileTime(&now);
		const ULARGE_INTEGER ticks = {{now.dwLowDateTime, now.dwHighDateTime}};
		InitializeSRWLock(&self->lock);
		self->timeout = GetTickCount64() + SUSPEND_MS;
		self->deadline = (INT64)ticks.QuadPart + SUSPEND_MS * 10000;
		reference(args->operation = face_of(&self->base, 0));
		for (size_t i = 0; i < count; ++i) {
			IUnknown *handler = snapshot[i]->handler;
			((HRESULT (WINAPI *)(void *, void *, void *))method(handler, 3))(handler, NULL, face_of(&args->base, 0));
		}
		release(face_of(&args->base, 0));
	} else if (self) {
		release(face_of(&self->base, 0));
		self = NULL;
	}
	for (size_t i = 0; i < count; ++i)
		release_subscription(snapshot[i]);
	FREE(snapshot);
	return self;
}

BOOL application_suspend_pending(struct suspension *self)
{
	if (!self)
		return FALSE;
	AcquireSRWLockExclusive(&self->lock);
	const BOOL pending = !self->ended && self->pending && !expired(self);
	if (!pending)
		self->ended = TRUE;
	ReleaseSRWLockExclusive(&self->lock);
	return pending;
}

void application_suspend_end(struct suspension *self)
{
	if (self) {
		AcquireSRWLockExclusive(&self->lock);
		self->ended = TRUE;
		ReleaseSRWLockExclusive(&self->lock);
		release(face_of(&self->base, 0));
	}
}
