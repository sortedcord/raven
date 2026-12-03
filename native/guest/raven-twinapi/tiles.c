/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Aditya Gupta
 * See LICENSES/MIT.txt.
 */
/* Primary tile content is kept per user and AUMID, independently of whether a desktop shows a tile for the app. */
#include "object.h"
#include <appmodel.h>

static const IID iid_tile_statics = {0xda159e5d, 0x3ea9, 0x4986, {0x8d, 0x84, 0xb0, 0x9d, 0x5e, 0x12, 0x27, 0x6d}};
static const IID iid_tile_updater = {0x0942a48b, 0x1d91, 0x44ec, {0x92, 0x43, 0xc1, 0xe8, 0x21, 0xc2, 0x9a, 0x20}};
static const IID iid_tile_factory = {0xc6abdd6e, 0x4928, 0x46c8, {0xbd, 0xbf, 0x81, 0xa0, 0x47, 0xde, 0xa0, 0xd4}};
static const IID iid_tile = {0xebaec8fa, 0x50ec, 0x4c18, {0xb4, 0xd0, 0x3a, 0xf0, 0x2e, 0x55, 0x40, 0xab}};
static const IID iid_document = {0xf7f3a506, 0x1e87, 0x42d6, {0xbc, 0xfb, 0xb8, 0xc8, 0x09, 0xfa, 0x54, 0x94}};
static const IID iid_serializer = {0x5cc5b382, 0xe6dd, 0x4991, {0xab, 0xef, 0x06, 0xd8, 0xd2, 0xe7, 0xbd, 0x0c}};
static const IID iid_date_reference = {0x5541d8a7, 0x497c, 0x5aa4, {0x86, 0xfc, 0x77, 0x13, 0xad, 0xbf, 0x2a, 0x2c}};
static const WCHAR tile_key[] = L"Software\\Raven\\Tiles";

struct tile {
	struct object base;
	IUnknown *content, *expiration;
	HSTRING tag;
	SRWLOCK lock;
};

struct updater {
	struct object base;
	WCHAR aumid[MAX_PATH];
};

#define MAX_TILE_RECORDS 5
#define MAX_TILE_BYTES (1024 * 1024)

/* One bounded binary registry value per AUMID: queue settings followed by its oldest-to-newest records. */
struct tile_header { DWORD enabled, count; };
struct tile_record { INT64 expires; DWORD xml_bytes, tag_bytes; };
struct tile_entry { struct tile_record record; const BYTE *data; };

enum tile_operation { TILE_UPDATE, TILE_CLEAR, TILE_QUEUE };

static INT64 current_time(void)
{
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	const ULARGE_INTEGER time = {{now.dwLowDateTime, now.dwHighDateTime}};
	return (INT64)time.QuadPart;
}

static LONG read_tiles(const WCHAR *aumid, struct tile_header *header, struct tile_entry *entries, BYTE **storage)
{
	DWORD bytes = 0;
	LONG error = RegGetValueW(HKEY_CURRENT_USER, tile_key, aumid, RRF_RT_REG_BINARY, NULL, NULL, &bytes);
	if (error == ERROR_FILE_NOT_FOUND)
		return ERROR_SUCCESS;
	if (error)
		return error;
	if (bytes < sizeof *header || bytes > sizeof *header + MAX_TILE_RECORDS * (sizeof(struct tile_record) + MAX_TILE_BYTES))
		return ERROR_INVALID_DATA;
	*storage = ALLOC(bytes);
	if (!*storage)
		return ERROR_OUTOFMEMORY;
	error = RegGetValueW(HKEY_CURRENT_USER, tile_key, aumid, RRF_RT_REG_BINARY, NULL, *storage, &bytes);
	if (error)
		return error;
	if (bytes < sizeof *header)
		return ERROR_INVALID_DATA;
	CopyMemory(header, *storage, sizeof *header);
	if (header->enabled > 1 || header->count > (header->enabled ? MAX_TILE_RECORDS : 1))
		return ERROR_INVALID_DATA;
	DWORD at = sizeof *header;
	const INT64 now = current_time();
	DWORD kept = 0;
	for (DWORD i = 0; i < header->count; ++i) {
		struct tile_record record;
		if (sizeof record > bytes - at)
			return ERROR_INVALID_DATA;
		CopyMemory(&record, *storage + at, sizeof record);
		at += sizeof record;
		if (record.xml_bytes < sizeof(WCHAR) || ((record.xml_bytes | record.tag_bytes) & 1) ||
			record.xml_bytes > MAX_TILE_BYTES || record.tag_bytes > MAX_TILE_BYTES - record.xml_bytes ||
			record.xml_bytes + record.tag_bytes > bytes - at)
			return ERROR_INVALID_DATA;
		if (!record.expires || record.expires > now)
			entries[kept++] = (struct tile_entry){record, *storage + at};
		at += record.xml_bytes + record.tag_bytes;
	}
	header->count = kept;
	return at == bytes ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}

static LONG write_tiles(const WCHAR *aumid, struct tile_header header, const struct tile_entry *entries)
{
	if (!header.count && !header.enabled) {
		HKEY key;
		LONG error = RegOpenKeyExW(HKEY_CURRENT_USER, tile_key, 0, KEY_SET_VALUE, &key);
		if (!error) {
			error = RegDeleteValueW(key, aumid);
			RegCloseKey(key);
		}
		return error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : error;
	}
	DWORD size = sizeof header;
	for (DWORD i = 0; i < header.count; ++i)
		size += sizeof(struct tile_record) + entries[i].record.xml_bytes + entries[i].record.tag_bytes;
	BYTE *storage = ALLOC(size);
	if (!storage)
		return ERROR_OUTOFMEMORY;
	CopyMemory(storage, &header, sizeof header);
	BYTE *at = storage + sizeof header;
	for (DWORD i = 0; i < header.count; ++i) {
		const struct tile_record record = entries[i].record;
		const DWORD bytes = record.xml_bytes + record.tag_bytes;
		CopyMemory(at, &record, sizeof record);
		CopyMemory(at + sizeof record, entries[i].data, bytes);
		at += sizeof record + bytes;
	}
	const LONG error = RegSetKeyValueW(HKEY_CURRENT_USER, tile_key, aumid, REG_BINARY, storage, size);
	FREE(storage);
	return error;
}

static HRESULT change_tiles(void *iface, enum tile_operation operation, boolean enabled, const struct tile_entry *entry)
{
	const struct updater *self = (const struct updater *)owner(iface);
	WCHAR mutex_name[MAX_PATH + 24] = L"Local\\Raven.Tile.";
	lstrcatW(mutex_name, self->aumid);
	HANDLE mutex = CreateMutexW(NULL, FALSE, mutex_name);
	if (!mutex)
		return HRESULT_FROM_WIN32(GetLastError());
	const DWORD wait = WaitForSingleObject(mutex, INFINITE);
	if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
		const DWORD error = GetLastError();
		CloseHandle(mutex);
		return HRESULT_FROM_WIN32(error);
	}
	struct tile_header header = {0};
	struct tile_entry entries[MAX_TILE_RECORDS];
	BYTE *storage = NULL;
	LONG error = read_tiles(self->aumid, &header, entries, &storage);
	if (!error) {
		if (operation == TILE_CLEAR) {
			header.count = 0;
		} else if (operation == TILE_QUEUE) {
			header.enabled = !!enabled;
			if (!header.enabled && header.count > 1) {
				entries[0] = entries[header.count - 1];
				header.count = 1;
			}
		} else if (!header.enabled) {
			entries[0] = *entry;
			header.count = 1;
		} else {
			DWORD slot = 0;
			for (; slot < header.count; ++slot) {
				const struct tile_entry *prior = &entries[slot];
				if (entry->record.tag_bytes && prior->record.tag_bytes == entry->record.tag_bytes &&
					!memcmp(prior->data + prior->record.xml_bytes, entry->data + entry->record.xml_bytes, entry->record.tag_bytes))
					break;
			}
			if (slot == MAX_TILE_RECORDS) {
				for (DWORD i = 1; i < MAX_TILE_RECORDS; ++i)
					entries[i - 1] = entries[i];
				--slot;
			}
			entries[slot] = *entry;
			if (slot == header.count)
				++header.count;
		}
		error = write_tiles(self->aumid, header, entries);
	}
	FREE(storage);
	ReleaseMutex(mutex);
	CloseHandle(mutex);
	return HRESULT_FROM_WIN32(error);
}

static void destroy_tile(struct object *base)
{
	struct tile *self = (struct tile *)base;
	release(self->content);
	release(self->expiration);
	WindowsDeleteString(self->tag);
}

static HRESULT WINAPI tile_content(void *iface, void **out)
{
	if (!out)
		return E_POINTER;
	struct tile *self = (struct tile *)owner(iface);
	reference(*out = self->content);
	return S_OK;
}

static HRESULT WINAPI tile_set_expiration(void *iface, IUnknown *value)
{
	IUnknown *copy = NULL;
	if (value && FAILED(IUnknown_QueryInterface(value, &iid_date_reference, (void **)&copy)))
		return E_INVALIDARG;
	struct tile *self = (struct tile *)owner(iface);
	AcquireSRWLockExclusive(&self->lock);
	IUnknown *old = self->expiration;
	self->expiration = copy;
	ReleaseSRWLockExclusive(&self->lock);
	release(old);
	return S_OK;
}

static HRESULT WINAPI tile_expiration(void *iface, void **out)
{
	if (!out)
		return E_POINTER;
	struct tile *self = (struct tile *)owner(iface);
	AcquireSRWLockShared(&self->lock);
	reference(*out = self->expiration);
	ReleaseSRWLockShared(&self->lock);
	return S_OK;
}

static HRESULT WINAPI tile_set_tag(void *iface, HSTRING tag)
{
	HSTRING copy = NULL;
	HRESULT result = WindowsDuplicateString(tag, &copy);
	if (FAILED(result))
		return result;
	struct tile *self = (struct tile *)owner(iface);
	AcquireSRWLockExclusive(&self->lock);
	HSTRING old = self->tag;
	self->tag = copy;
	ReleaseSRWLockExclusive(&self->lock);
	WindowsDeleteString(old);
	return S_OK;
}

static HRESULT WINAPI tile_tag(void *iface, HSTRING *out)
{
	if (!out)
		return E_POINTER;
	struct tile *self = (struct tile *)owner(iface);
	AcquireSRWLockShared(&self->lock);
	const HRESULT result = WindowsDuplicateString(self->tag, out);
	ReleaseSRWLockShared(&self->lock);
	return result;
}

TABLE(tile_table, 0, INSPECTABLE, (const void *)tile_content, (const void *)tile_set_expiration, (const void *)tile_expiration,
	(const void *)tile_set_tag, (const void *)tile_tag);
static const struct face_iid tile_iids[] = {{&iid_tile, 0}, {NULL, 0}};
static const struct kind tile_kind = {"TileNotification", L"Windows.UI.Notifications.TileNotification", tile_iids, destroy_tile};

static HRESULT WINAPI tile_create(void *iface, IUnknown *content, void **out)
{
	static const void *const *const tables[] = {tile_table.slots};
	if (!out)
		return E_POINTER;
	*out = NULL;
	IUnknown *document = NULL;
	if (!content || FAILED(IUnknown_QueryInterface(content, &iid_document, (void **)&document)))
		return E_INVALIDARG;
	struct tile *self = make(sizeof *self, &tile_kind, tables, 1);
	if (!self) {
		release(document);
		return E_OUTOFMEMORY;
	}
	InitializeSRWLock(&self->lock);
	self->content = document;
	*out = face_of(&self->base, 0);
	return S_OK;
}

TABLE(tile_class_table, 0, FACTORY);
TABLE(tile_factory_table, 1, INSPECTABLE, (const void *)tile_create);
static const struct face_iid tile_class_iids[] = {{&iid_factory, 0}, {&iid_tile_factory, 1}, {NULL, 0}};
static const struct kind tile_class_kind = {"TileNotification", L"Windows.UI.Notifications.TileNotification", tile_class_iids, NULL};
struct object tile_notification_class = {{tile_class_table.slots, tile_factory_table.slots}, &tile_class_kind, 1};

/* Store a snapshot of the tile XML, expiration and optional tag. */
static HRESULT WINAPI updater_update(void *iface, void *notification)
{
	if (!notification || method(notification, 0) != (void *)object_query || owner(notification)->kind != &tile_kind)
		return E_INVALIDARG;
	struct tile *tile = (struct tile *)owner(notification);
	IUnknown *expiration = NULL;
	tile_expiration(notification, (void **)&expiration);
	INT64 expires = 0;
	HRESULT result = expiration ? ((HRESULT (WINAPI *)(void *, INT64 *))method(expiration, 6))(expiration, &expires) : S_OK;
	release(expiration);
	if (FAILED(result))
		return result;
	if (expires && expires <= current_time())
		return S_OK;
	BSTR binding = NULL;
	UINT32 count = 0;
	result = xml_selected_texts(tile->content, L"/tile/visual/binding", &binding, 1, &count);
	SysFreeString(binding);
	if (FAILED(result) || !count)
		return E_INVALIDARG;
	IUnknown *serializer = NULL;
	result = IUnknown_QueryInterface(tile->content, &iid_serializer, (void **)&serializer);
	if (FAILED(result))
		return result;
	HSTRING xml = NULL;
	result = ((HRESULT (WINAPI *)(void *, HSTRING *))method(serializer, 6))(serializer, &xml);
	release(serializer);
	if (FAILED(result))
		return result;
	HSTRING tag = NULL;
	result = tile_tag(notification, &tag);
	if (FAILED(result)) {
		WindowsDeleteString(xml);
		return result;
	}
	UINT32 length = 0, tag_length = 0;
	const WCHAR *text = WindowsGetStringRawBuffer(xml, &length);
	const WCHAR *tag_text = WindowsGetStringRawBuffer(tag, &tag_length);
	if (length >= MAX_TILE_BYTES / sizeof(WCHAR) || tag_length > MAX_TILE_BYTES / sizeof(WCHAR) - length - 1) {
		WindowsDeleteString(tag);
		WindowsDeleteString(xml);
		return E_INVALIDARG;
	}
	const DWORD xml_bytes = (length + 1) * sizeof(WCHAR), tag_bytes = tag_length * sizeof(WCHAR);
	BYTE *data = ALLOC(xml_bytes + tag_bytes);
	if (!data) {
		WindowsDeleteString(tag);
		WindowsDeleteString(xml);
		return E_OUTOFMEMORY;
	}
	CopyMemory(data, text, xml_bytes);
	CopyMemory(data + xml_bytes, tag_text, tag_bytes);
	const struct tile_entry entry = {{expires, xml_bytes, tag_bytes}, data};
	result = change_tiles(iface, TILE_UPDATE, FALSE, &entry);
	FREE(data);
	WindowsDeleteString(tag);
	WindowsDeleteString(xml);
	return result;
}

static HRESULT WINAPI updater_clear(void *iface)
{
	return change_tiles(iface, TILE_CLEAR, FALSE, NULL);
}

static HRESULT WINAPI updater_setting(void *iface, INT32 *out)
{
	if (!out)
		return E_POINTER;
	*out = 0; /* NotificationSetting.Enabled: Raven accepts local tile content. */
	return S_OK;
}

static HRESULT WINAPI updater_queue(void *iface, boolean enable) { return change_tiles(iface, TILE_QUEUE, enable, NULL); }
static HRESULT WINAPI updater_add(void *iface, void *tile) { return missing("TileUpdater.AddToSchedule"); }
static HRESULT WINAPI updater_remove(void *iface, void *tile) { return missing("TileUpdater.RemoveFromSchedule"); }
static HRESULT WINAPI updater_scheduled(void *iface, void **out) { if (out) *out = NULL; return missing("TileUpdater.GetScheduledTileNotifications"); }
static HRESULT WINAPI updater_start(void *iface, void *uri, INT32 recurrence) { return missing("TileUpdater.StartPeriodicUpdate"); }
static HRESULT WINAPI updater_start_at(void *iface, void *uri, INT64 start, INT32 recurrence) { return missing("TileUpdater.StartPeriodicUpdateAtTime"); }
static HRESULT WINAPI updater_stop(void *iface) { return missing("TileUpdater.StopPeriodicUpdate"); }
static HRESULT WINAPI updater_batch(void *iface, void *uris, INT32 recurrence) { return missing("TileUpdater.StartPeriodicUpdateBatch"); }
static HRESULT WINAPI updater_batch_at(void *iface, void *uris, INT64 start, INT32 recurrence) { return missing("TileUpdater.StartPeriodicUpdateBatchAtTime"); }

TABLE(updater_table, 0, INSPECTABLE, (const void *)updater_update, (const void *)updater_clear, (const void *)updater_queue,
	(const void *)updater_setting, (const void *)updater_add, (const void *)updater_remove, (const void *)updater_scheduled,
	(const void *)updater_start, (const void *)updater_start_at, (const void *)updater_stop, (const void *)updater_batch,
	(const void *)updater_batch_at);
static const struct face_iid updater_iids[] = {{&iid_tile_updater, 0}, {NULL, 0}};
static const struct kind updater_kind = {"TileUpdater", L"Windows.UI.Notifications.TileUpdater", updater_iids, NULL};

static HRESULT create_updater(HSTRING id, BOOL explicit_id, void **out)
{
	static const void *const *const tables[] = {updater_table.slots};
	if (!out)
		return E_POINTER;
	*out = NULL;
	WCHAR aumid[MAX_PATH];
	UINT32 length = ARRAYSIZE(aumid);
	const LONG error = GetCurrentApplicationUserModelId(&length, aumid);
	if (error)
		return HRESULT_FROM_WIN32(error);
	if (explicit_id) {
		UINT32 count;
		const WCHAR *requested = WindowsGetStringRawBuffer(id, &count);
		if (!count || count != (UINT32)lstrlenW(requested))
			return E_INVALIDARG;
		const WCHAR *relative = aumid;
		while (*relative && *relative != L'!')
			++relative;
		/* Other apps in the same package need a package application lookup, not an arbitrary AUMID. */
		if (!*relative || lstrcmpW(relative + 1, requested))
			return missing("TileUpdateManager.CreateTileUpdaterForApplicationWithId (another app)");
	}
	struct updater *self = make(sizeof *self, &updater_kind, tables, 1);
	if (!self)
		return E_OUTOFMEMORY;
	lstrcpyW(self->aumid, aumid);
	*out = face_of(&self->base, 0);
	return S_OK;
}

static HRESULT WINAPI updater_current(void *iface, void **out) { return create_updater(NULL, FALSE, out); }
static HRESULT WINAPI updater_id(void *iface, HSTRING id, void **out) { return create_updater(id, TRUE, out); }
static HRESULT WINAPI updater_secondary(void *iface, HSTRING id, void **out)
{
	if (out)
		*out = NULL;
	return missing("TileUpdateManager.CreateTileUpdaterForSecondaryTile");
}

static HRESULT WINAPI tile_template(void *iface, INT32 type, void **out)
{
	if (!out)
		return E_POINTER;
	*out = NULL;
	switch (type) {
	case 5: return xml_document_from_text(L"<tile><visual><binding template=\"TileSquareText04\"><text id=\"1\"></text></binding></visual></tile>", out);
	case 37: return xml_document_from_text(L"<tile><visual><binding template=\"TileWideText03\"><text id=\"1\"></text></binding></visual></tile>", out);
	default: return missing("TileUpdateManager.GetTemplateContent (template type)");
	}
}

TABLE(manager_class_table, 0, FACTORY);
TABLE(manager_statics_table, 1, INSPECTABLE, (const void *)updater_current, (const void *)updater_id, (const void *)updater_secondary,
	(const void *)tile_template);
static const struct face_iid manager_iids[] = {{&iid_factory, 0}, {&iid_tile_statics, 1}, {NULL, 0}};
static const struct kind manager_kind = {"TileUpdateManager", L"Windows.UI.Notifications.TileUpdateManager", manager_iids, NULL};
struct object tile_manager_class = {{manager_class_table.slots, manager_statics_table.slots}, &manager_kind, 1};
