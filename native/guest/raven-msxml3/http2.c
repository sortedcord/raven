/* SPDX-License-Identifier: MIT */
#define COBJMACROS
#include <msxml6.h>
#include "mx.h"
#include <wininet.h>
#include <shlwapi.h>

/* Older MinGW uuid archives don't export the SDK's IXMLHTTPRequest2 IID. */
static const IID xhr2_iid = {0xe5d37dc0, 0x552a, 0x4d52, {0x9c, 0xc0, 0xa1, 0x4d, 0x54, 0x6f, 0xbd, 0x04}};

/* WinINet's synchronous calls run only on the worker. Configuration is frozen between Send and the
 * terminal callback; the worker owns a COM reference and never calls client code with the lock held. */
struct mx_http2
{
	IXMLHTTPRequest2 iface;
	IUnknown *owner;
	CRITICAL_SECTION lock;
	BOOL running, aborted, no_defaults, no_auth, report_redirect;
	DWORD timeout, threshold;
	BSTR method, url, user, password;
	IXMLHTTPRequest2Callback *callback;
	ISequentialStream *custom, *upload;
	DWORD length;
	WCHAR *headers, *response;
};

typedef struct
{
	ISequentialStream iface;
	LONG refs;
	CRITICAL_SECTION lock;
	BYTE *bytes;
	SIZE_T begin, end, capacity;
} response_stream;

static ULONG WINAPI stream_addref(ISequentialStream *iface)
{
	return InterlockedIncrement(&((response_stream *)iface)->refs);
}

static HRESULT WINAPI stream_query(ISequentialStream *iface, REFIID iid, void **out)
{
	if (!out) return E_POINTER;
	*out = NULL;
	if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &IID_ISequentialStream)) return E_NOINTERFACE;
	*out = iface;
	stream_addref(iface);
	return S_OK;
}

static ULONG WINAPI stream_release(ISequentialStream *iface)
{
	response_stream *stream = (response_stream *)iface;
	ULONG left = InterlockedDecrement(&stream->refs);
	if (!left)
	{
		DeleteCriticalSection(&stream->lock);
		mx_free(stream->bytes);
		mx_free(stream);
	}
	return left;
}

static HRESULT WINAPI stream_read(ISequentialStream *iface, void *bytes, ULONG count, ULONG *read)
{
	response_stream *stream = (response_stream *)iface;
	ULONG size;
	if (read) *read = 0;
	if (count && !bytes) return STG_E_INVALIDPOINTER;
	EnterCriticalSection(&stream->lock);
	size = (ULONG)min((SIZE_T)count, stream->end - stream->begin);
	if (size) memcpy(bytes, stream->bytes + stream->begin, size);
	stream->begin += size;
	if (stream->begin == stream->end) stream->begin = stream->end = 0;
	LeaveCriticalSection(&stream->lock);
	if (read) *read = size;
	return size == count ? S_OK : S_FALSE;
}

static HRESULT WINAPI stream_write(ISequentialStream *iface, const void *bytes, ULONG count, ULONG *written)
{
	response_stream *stream = (response_stream *)iface;
	HRESULT hr = S_OK;
	if (written) *written = 0;
	if (!count) return S_OK;
	if (!bytes) return STG_E_INVALIDPOINTER;
	EnterCriticalSection(&stream->lock);
	if (count > stream->capacity - stream->end && stream->begin)
	{
		stream->end -= stream->begin;
		memmove(stream->bytes, stream->bytes + stream->begin, stream->end);
		stream->begin = 0;
	}
	if (count > stream->capacity - stream->end)
	{
		SIZE_T capacity = max(stream->capacity, (SIZE_T)4096);
		BYTE *grown = NULL;
		if (count <= SIZE_MAX - stream->end)
		{
			SIZE_T needed = stream->end + count;
			while (capacity < needed && capacity <= SIZE_MAX / 2) capacity *= 2;
			capacity = max(capacity, needed);
			grown = mx_realloc(stream->bytes, capacity);
		}
		if (!grown) hr = E_OUTOFMEMORY;
		else
		{
			stream->bytes = grown;
			stream->capacity = capacity;
		}
	}
	if (SUCCEEDED(hr))
	{
		memcpy(stream->bytes + stream->end, bytes, count);
		stream->end += count;
		if (written) *written = count;
	}
	LeaveCriticalSection(&stream->lock);
	return hr;
}

static const ISequentialStreamVtbl stream_table = {stream_query, stream_addref, stream_release, stream_read, stream_write};

static ISequentialStream *new_stream(void)
{
	response_stream *stream = mx_zalloc(sizeof(*stream));
	if (!stream) return NULL;
	stream->iface.lpVtbl = &stream_table;
	stream->refs = 1;
	InitializeCriticalSection(&stream->lock);
	return &stream->iface;
}

static mx_http2 *from_iface(IXMLHTTPRequest2 *iface) { return (mx_http2 *)iface; }

static HRESULT WINAPI query(IXMLHTTPRequest2 *iface, REFIID iid, void **out)
{
	return IUnknown_QueryInterface(from_iface(iface)->owner, iid, out);
}

static ULONG WINAPI addref(IXMLHTTPRequest2 *iface) { return IUnknown_AddRef(from_iface(iface)->owner); }
static ULONG WINAPI release(IXMLHTTPRequest2 *iface) { return IUnknown_Release(from_iface(iface)->owner); }

static HRESULT internet_error(void)
{
	DWORD error = GetLastError();
	return error ? HRESULT_FROM_WIN32(error) : INET_E_DOWNLOAD_FAILURE;
}

static WCHAR *task_string(const WCHAR *text, SIZE_T len)
{
	WCHAR *copy = CoTaskMemAlloc((len + 1) * sizeof(WCHAR));
	if (copy)
	{
		memcpy(copy, text, len * sizeof(WCHAR));
		copy[len] = 0;
	}
	return copy;
}

static BOOL valid_token(const WCHAR *str)
{
	if (!str || !*str) return FALSE;
	for (; *str; ++str)
		if (*str < 33 || *str > 126 || wcschr(L"()<>@,;:\\\"/[]?={}", *str)) return FALSE;
	return TRUE;
}

static BOOL valid_line(const WCHAR *str)
{
	for (; *str; ++str)
		if ((*str < 32 && *str != '\t') || *str == 127) return FALSE;
	return TRUE;
}

static HRESULT parse_url(const WCHAR *url, URL_COMPONENTSW *parts)
{
	memset(parts, 0, sizeof(*parts));
	parts->dwStructSize = sizeof(*parts);
	parts->dwHostNameLength = parts->dwUrlPathLength = parts->dwExtraInfoLength = 1;
	if (!InternetCrackUrlW(url, lstrlenW(url), 0, parts)) return internet_error();
	if (parts->nScheme != INTERNET_SCHEME_HTTP && parts->nScheme != INTERNET_SCHEME_HTTPS)
		return INET_E_UNKNOWN_PROTOCOL;
	if (!parts->dwHostNameLength || !valid_line(url)) return INET_E_INVALID_URL;
	return S_OK;
}

static HRESULT WINAPI open_request(IXMLHTTPRequest2 *iface, const WCHAR *method, const WCHAR *url,
	IXMLHTTPRequest2Callback *callback, const WCHAR *user, const WCHAR *password, const WCHAR *proxy_user, const WCHAR *proxy_password)
{
	mx_http2 *self = from_iface(iface);
	IXMLHTTPRequest2Callback *old_callback = NULL;
	ISequentialStream *old_custom = NULL;
	BSTR args[4] = {NULL};
	URL_COMPONENTSW parts;
	HRESULT hr;
	unsigned i;
	const WCHAR *inputs[] = {method, url, user, password};
	if (!valid_token(method) || !url || !callback) return E_INVALIDARG;
	if ((proxy_user && *proxy_user) || (proxy_password && *proxy_password)) return E_NOTIMPL;
	if (FAILED(hr = parse_url(url, &parts))) return hr;
	for (i = 0; i < ARRAYSIZE(args); ++i)
		if (inputs[i] && !(args[i] = SysAllocString(inputs[i]))) goto nomem;
	IXMLHTTPRequest2Callback_AddRef(callback);
	EnterCriticalSection(&self->lock);
	if (self->running) hr = E_PENDING;
	else
	{
		BSTR old[] = {self->method, self->url, self->user, self->password};
		self->method = args[0]; self->url = args[1]; self->user = args[2]; self->password = args[3];
		memcpy(args, old, sizeof(args));
		old_callback = self->callback;
		self->callback = callback;
		callback = NULL;
		old_custom = self->custom;
		self->custom = NULL;
		mx_free(self->headers); self->headers = NULL;
		mx_free(self->response); self->response = NULL;
		self->aborted = FALSE;
	}
	LeaveCriticalSection(&self->lock);
	if (old_custom) ISequentialStream_Release(old_custom);
	if (old_callback) IXMLHTTPRequest2Callback_Release(old_callback);
	if (callback) IXMLHTTPRequest2Callback_Release(callback);
	goto done;
nomem:
	hr = E_OUTOFMEMORY;
done:
	for (i = 0; i < ARRAYSIZE(args); ++i) SysFreeString(args[i]);
	return hr;
}

static HRESULT WINAPI abort_request(IXMLHTTPRequest2 *iface)
{
	mx_http2 *self = from_iface(iface);
	IXMLHTTPRequest2Callback *callback = NULL;
	ISequentialStream *custom = NULL;
	EnterCriticalSection(&self->lock);
	self->aborted = TRUE;
	if (!self->running)
	{
		callback = self->callback;
		self->callback = NULL;
		custom = self->custom;
		self->custom = NULL;
	}
	LeaveCriticalSection(&self->lock);
	if (custom) ISequentialStream_Release(custom);
	if (callback) IXMLHTTPRequest2Callback_Release(callback);
	return S_OK;
}

static HRESULT WINAPI set_stream(IXMLHTTPRequest2 *iface, ISequentialStream *stream)
{
	mx_http2 *self = from_iface(iface);
	HRESULT hr = S_OK;
	if (stream) ISequentialStream_AddRef(stream);
	EnterCriticalSection(&self->lock);
	if (!self->callback || self->running) hr = E_UNEXPECTED;
	else
	{
		ISequentialStream *old = self->custom;
		self->custom = stream;
		stream = old;
	}
	LeaveCriticalSection(&self->lock);
	if (stream) ISequentialStream_Release(stream);
	return hr;
}

static HRESULT WINAPI set_property(IXMLHTTPRequest2 *iface, XHR_PROPERTY property, ULONGLONG value)
{
	mx_http2 *self = from_iface(iface);
	HRESULT hr = S_OK;
	EnterCriticalSection(&self->lock);
	if (self->running) hr = E_UNEXPECTED;
	else switch (property)
	{
	case XHR_PROP_TIMEOUT:
		if (value > INT_MAX) hr = E_INVALIDARG;
		else self->timeout = value ? (DWORD)value : 30000;
		break;
	case XHR_PROP_ONDATA_THRESHOLD:
		if (value > MAXDWORD) hr = E_INVALIDARG;
		else self->threshold = value ? (DWORD)value : 1;
		break;
	case XHR_PROP_NO_DEFAULT_HEADERS: self->no_defaults = !!value; break;
	case XHR_PROP_NO_AUTH:
		if (value > XHR_AUTH_PROXY) hr = E_INVALIDARG;
		else self->no_auth = value == XHR_AUTH_NONE;
		break;
	case XHR_PROP_REPORT_REDIRECT_STATUS: self->report_redirect = !!value; break;
	/* This transport already uses UTF-8, doesn't cache, expose credential UI, or mask Win32 errors. */
	case XHR_PROP_NO_CACHE:
	case XHR_PROP_EXTENDED_ERROR:
	case XHR_PROP_NO_CRED_PROMPT:
	case XHR_PROP_QUERY_STRING_UTF8: break;
	default: hr = E_NOTIMPL; break;
	}
	LeaveCriticalSection(&self->lock);
	return hr;
}

/* Add or replace a line. Empty values remove the header, as with WinINet's REPLACE flag. */
static HRESULT put_header(WCHAR **headers, const WCHAR *name, const WCHAR *value)
{
	SIZE_T n = wcslen(name), v = wcslen(value), used = 0;
	WCHAR *text = mx_alloc(((*headers ? wcslen(*headers) : 0) + n + v + 5) * sizeof(WCHAR));
	const WCHAR *line = *headers;
	if (!text) return E_OUTOFMEMORY;
	while (line && *line)
	{
		const WCHAR *end = wcsstr(line, L"\r\n") + 2;
		SIZE_T len = end - line;
		if (len <= n || line[n] != ':' || _wcsnicmp(line, name, n))
		{
			memcpy(text + used, line, len * sizeof(WCHAR));
			used += len;
		}
		line = end;
	}
	if (v)
	{
		memcpy(text + used, name, n * sizeof(WCHAR)); used += n;
		text[used++] = ':'; text[used++] = ' ';
		memcpy(text + used, value, v * sizeof(WCHAR)); used += v;
		text[used++] = '\r'; text[used++] = '\n';
	}
	text[used] = 0;
	mx_free(*headers);
	*headers = text;
	return S_OK;
}

static HRESULT WINAPI set_header(IXMLHTTPRequest2 *iface, const WCHAR *name, const WCHAR *value)
{
	mx_http2 *self = from_iface(iface);
	HRESULT hr;
	if (!valid_token(name) || !value || !valid_line(value)) return E_INVALIDARG;
	EnterCriticalSection(&self->lock);
	hr = self->callback && !self->running ? put_header(&self->headers, name, value) : E_UNEXPECTED;
	LeaveCriticalSection(&self->lock);
	return hr;
}

static HRESULT WINAPI get_all_headers(IXMLHTTPRequest2 *iface, WCHAR **out)
{
	mx_http2 *self = from_iface(iface);
	HRESULT hr = E_PENDING;
	if (!out) return E_POINTER;
	*out = NULL;
	EnterCriticalSection(&self->lock);
	if (self->response) hr = (*out = task_string(self->response, wcslen(self->response))) ? S_OK : E_OUTOFMEMORY;
	LeaveCriticalSection(&self->lock);
	return hr;
}

static HRESULT WINAPI get_header(IXMLHTTPRequest2 *iface, const WCHAR *name, WCHAR **out)
{
	mx_http2 *self = from_iface(iface);
	HRESULT hr = E_PENDING;
	const WCHAR *line;
	SIZE_T n;
	if (!out) return E_POINTER;
	*out = NULL;
	if (!valid_token(name)) return E_INVALIDARG;
	n = wcslen(name);
	EnterCriticalSection(&self->lock);
	if (self->response) hr = HRESULT_FROM_WIN32(ERROR_HTTP_HEADER_NOT_FOUND);
	for (line = self->response; line && *line;)
	{
		const WCHAR *end = wcsstr(line, L"\r\n"), *value;
		if (!end) end = line + wcslen(line);
		if ((SIZE_T)(end - line) > n && line[n] == ':' && !_wcsnicmp(line, name, n))
		{
			value = line + n + 1;
			while (value < end && (*value == ' ' || *value == '\t')) ++value;
			hr = (*out = task_string(value, end - value)) ? S_OK : E_OUTOFMEMORY;
			break;
		}
		line = *end ? end + 2 : end;
	}
	LeaveCriticalSection(&self->lock);
	return hr;
}

/* Raven's WinINet has no cookie jar. Keep explicit XHR cookies for the process, scoped to
 * the given HTTP origin and URL path. No persistence or third-party policy is applied. */
#define COOKIE_SECURE   0x0001
#define COOKIE_SESSION  0x0002
#define COOKIE_HTTPONLY 0x2000

typedef struct cookie_entry
{
	struct cookie_entry *next;
	XHR_COOKIE cookie;
	URL_COMPONENTSW url;
} cookie_entry;

static SRWLOCK cookie_lock = SRWLOCK_INIT;
static cookie_entry *cookie_jar;

static BOOL same_origin(const URL_COMPONENTSW *a, const URL_COMPONENTSW *b)
{
	return a->nScheme == b->nScheme && a->nPort == b->nPort && a->dwHostNameLength == b->dwHostNameLength &&
		!_wcsnicmp(a->lpszHostName, b->lpszHostName, a->dwHostNameLength);
}

static BOOL cookie_match(const cookie_entry *entry, const URL_COMPONENTSW *url, const WCHAR *name, DWORD flags, const FILETIME *now)
{
	const XHR_COOKIE *cookie = &entry->cookie;
	DWORD n = entry->url.dwUrlPathLength;
	return same_origin(&entry->url, url) && (!name || !wcscmp(cookie->pwszName, name)) &&
		(!(cookie->dwFlags & COOKIE_SECURE) || url->nScheme == INTERNET_SCHEME_HTTPS) &&
		(!(cookie->dwFlags & COOKIE_HTTPONLY) || (flags & COOKIE_HTTPONLY)) &&
		(!(cookie->ftExpires.dwHighDateTime || cookie->ftExpires.dwLowDateTime) || CompareFileTime(&cookie->ftExpires, now) > 0) &&
		(!n || (url->dwUrlPathLength >= n && !wcsncmp(entry->url.lpszUrlPath, url->lpszUrlPath, n) &&
			(url->dwUrlPathLength == n || entry->url.lpszUrlPath[n - 1] == '/' || url->lpszUrlPath[n] == '/')));
}

static void free_cookie_entry(cookie_entry *entry)
{
	SysFreeString(entry->cookie.pwszUrl);
	SysFreeString(entry->cookie.pwszName);
	SysFreeString(entry->cookie.pwszValue);
	SysFreeString(entry->cookie.pwszP3PPolicy);
	mx_free(entry);
}

static HRESULT WINAPI set_cookie(IXMLHTTPRequest2 *iface, const XHR_COOKIE *cookie, DWORD *state)
{
	cookie_entry *entry, **at;
	FILETIME now;
	HRESULT hr;
	(void)iface;
	if (!state) return E_POINTER;
	*state = 0;
	if (!cookie || !cookie->pwszUrl || !valid_token(cookie->pwszName) || !cookie->pwszValue ||
		!valid_line(cookie->pwszValue) || wcschr(cookie->pwszValue, ';')) return E_INVALIDARG;
	if (cookie->dwFlags & ~(COOKIE_SECURE | COOKIE_SESSION | COOKIE_HTTPONLY)) return E_NOTIMPL;
	entry = mx_zalloc(sizeof(*entry));
	if (!entry) return E_OUTOFMEMORY;
	entry->cookie = *cookie;
	entry->cookie.pwszUrl = SysAllocString(cookie->pwszUrl);
	entry->cookie.pwszName = SysAllocString(cookie->pwszName);
	entry->cookie.pwszValue = SysAllocString(cookie->pwszValue);
	entry->cookie.pwszP3PPolicy = cookie->pwszP3PPolicy ? SysAllocString(cookie->pwszP3PPolicy) : NULL;
	hr = E_OUTOFMEMORY;
	if (!entry->cookie.pwszUrl || !entry->cookie.pwszName || !entry->cookie.pwszValue ||
		(cookie->pwszP3PPolicy && !entry->cookie.pwszP3PPolicy)) goto failed;
	if (FAILED(hr = parse_url(entry->cookie.pwszUrl, &entry->url))) goto failed;
	if ((cookie->dwFlags & COOKIE_SECURE) && entry->url.nScheme != INTERNET_SCHEME_HTTPS)
	{
		hr = E_INVALIDARG;
		goto failed;
	}
	GetSystemTimeAsFileTime(&now);
	AcquireSRWLockExclusive(&cookie_lock);
	for (at = &cookie_jar; *at; at = &(*at)->next)
	{
		cookie_entry *old = *at;
		if (same_origin(&old->url, &entry->url) && !wcscmp(old->cookie.pwszName, entry->cookie.pwszName) &&
			old->url.dwUrlPathLength == entry->url.dwUrlPathLength &&
			(!old->url.dwUrlPathLength || !wcsncmp(old->url.lpszUrlPath, entry->url.lpszUrlPath, old->url.dwUrlPathLength)))
		{
			*at = old->next;
			free_cookie_entry(old);
			break;
		}
	}
	if (cookie_match(entry, &entry->url, NULL, COOKIE_HTTPONLY, &now))
	{
		entry->next = cookie_jar;
		cookie_jar = entry;
		entry = NULL;
	}
	ReleaseSRWLockExclusive(&cookie_lock);
	*state = (cookie->dwFlags & COOKIE_SESSION) ? 1 : 4; /* ACCEPT / DOWNGRADE */
	hr = S_OK;
failed:
	if (entry) free_cookie_entry(entry);
	return hr;
}

static HRESULT WINAPI get_cookie(IXMLHTTPRequest2 *iface, const WCHAR *url, const WCHAR *name, DWORD flags, ULONG *count, XHR_COOKIE **out)
{
	URL_COMPONENTSW parts;
	const cookie_entry *entry;
	FILETIME now;
	XHR_COOKIE *items = NULL;
	ULONG i = 0, n = 0;
	HRESULT hr;
	(void)iface;
	if (!count || !out) return E_POINTER;
	*count = 0; *out = NULL;
	if (!url) return E_INVALIDARG;
	if (FAILED(hr = parse_url(url, &parts))) return hr;
	GetSystemTimeAsFileTime(&now);
	AcquireSRWLockShared(&cookie_lock);
	for (entry = cookie_jar; entry; entry = entry->next)
		if (cookie_match(entry, &parts, name, flags, &now)) ++n;
	if (n)
	{
		items = CoTaskMemAlloc((SIZE_T)n * sizeof(*items));
		if (!items) { hr = E_OUTOFMEMORY; goto done; }
		memset(items, 0, (SIZE_T)n * sizeof(*items));
	}
	for (entry = cookie_jar; entry; entry = entry->next)
	{
		const XHR_COOKIE *cookie = &entry->cookie;
		if (!cookie_match(entry, &parts, name, flags, &now)) continue;
		items[i].pwszUrl = task_string(cookie->pwszUrl, wcslen(cookie->pwszUrl));
		items[i].pwszName = task_string(cookie->pwszName, wcslen(cookie->pwszName));
		items[i].pwszValue = task_string(cookie->pwszValue, wcslen(cookie->pwszValue));
		if (cookie->pwszP3PPolicy) items[i].pwszP3PPolicy = task_string(cookie->pwszP3PPolicy, wcslen(cookie->pwszP3PPolicy));
		if (!items[i].pwszUrl || !items[i].pwszName || !items[i].pwszValue || (cookie->pwszP3PPolicy && !items[i].pwszP3PPolicy))
		{
			hr = E_OUTOFMEMORY;
			break;
		}
		items[i].ftExpires = cookie->ftExpires;
		items[i++].dwFlags = cookie->dwFlags;
	}
	if (SUCCEEDED(hr)) { *count = n; *out = items; }
	else if (items)
	{
		for (ULONG j = 0; j <= i; ++j)
		{
			CoTaskMemFree(items[j].pwszUrl); CoTaskMemFree(items[j].pwszName);
			CoTaskMemFree(items[j].pwszValue); CoTaskMemFree(items[j].pwszP3PPolicy);
		}
		CoTaskMemFree(items);
	}
done:
	ReleaseSRWLockShared(&cookie_lock);
	return hr;
}

static HRESULT add_cookies(HINTERNET request, const URL_COMPONENTSW *url)
{
	const cookie_entry *entry;
	FILETIME now;
	HRESULT hr = S_OK;
	SIZE_T size = 9, used = 8;
	WCHAR *line = NULL;
	GetSystemTimeAsFileTime(&now);
	AcquireSRWLockShared(&cookie_lock);
	for (entry = cookie_jar; entry; entry = entry->next)
		if (cookie_match(entry, url, NULL, COOKIE_HTTPONLY, &now))
			size += wcslen(entry->cookie.pwszName) + wcslen(entry->cookie.pwszValue) + 3;
	if (size > 9)
	{
		line = mx_alloc(size * sizeof(*line));
		if (!line) hr = E_OUTOFMEMORY;
		else
		{
			wcscpy(line, L"Cookie: ");
			for (entry = cookie_jar; entry; entry = entry->next)
			{
				const XHR_COOKIE *cookie = &entry->cookie;
				if (!cookie_match(entry, url, NULL, COOKIE_HTTPONLY, &now)) continue;
				if (used != 8) { line[used++] = ';'; line[used++] = ' '; }
				wcscpy(line + used, cookie->pwszName);
				used += wcslen(cookie->pwszName);
				line[used++] = '=';
				wcscpy(line + used, cookie->pwszValue);
				used += wcslen(cookie->pwszValue);
			}
		}
	}
	ReleaseSRWLockShared(&cookie_lock);
	if (line && !HttpAddRequestHeadersW(request, line, (DWORD)-1, HTTP_ADDREQ_FLAG_ADD | HTTP_ADDREQ_FLAG_ADD_IF_NEW))
	{
		/* An explicit Cookie request header takes precedence over the jar. */
		if (GetLastError() != ERROR_HTTP_HEADER_ALREADY_EXISTS) hr = internet_error();
	}
	mx_free(line);
	return hr;
}

static BOOL aborted(mx_http2 *self)
{
	BOOL stopped;
	EnterCriticalSection(&self->lock);
	stopped = self->aborted;
	LeaveCriticalSection(&self->lock);
	return stopped;
}

static HRESULT query_text(HINTERNET request, DWORD level, WCHAR **out)
{
	DWORD bytes = 0;
	*out = NULL;
	if (HttpQueryInfoW(request, level, NULL, &bytes, NULL) || GetLastError() != ERROR_INSUFFICIENT_BUFFER)
		return internet_error();
	if (!(*out = mx_alloc(bytes))) return E_OUTOFMEMORY;
	if (!HttpQueryInfoW(request, level, *out, &bytes, NULL))
	{
		HRESULT hr = internet_error();
		mx_free(*out);
		*out = NULL;
		return hr;
	}
	return S_OK;
}

static HRESULT publish_headers(mx_http2 *self, HINTERNET request, DWORD status)
{
	WCHAR *raw, *reason, *headers;
	HRESULT hr = query_text(request, HTTP_QUERY_RAW_HEADERS_CRLF, &raw);
	if (FAILED(hr)) return hr;
	headers = wcsstr(raw, L"\r\n");
	if (headers) memmove(raw, headers + 2, (wcslen(headers + 2) + 1) * sizeof(WCHAR));
	else *raw = 0;
	hr = query_text(request, HTTP_QUERY_STATUS_TEXT, &reason);
	if (FAILED(hr)) { mx_free(raw); return hr; }
	EnterCriticalSection(&self->lock);
	mx_free(self->response);
	self->response = raw;
	LeaveCriticalSection(&self->lock);
	hr = aborted(self) ? E_ABORT : IXMLHTTPRequest2Callback_OnHeadersAvailable(self->callback, &self->iface, status, reason);
	mx_free(reason);
	return hr;
}

static HRESULT receive_body(mx_http2 *self, HINTERNET request, ISequentialStream *stream)
{
	BYTE bytes[8192];
	ULONGLONG pending = 0;
	HRESULT hr;
	while (!aborted(self))
	{
		DWORD got;
		ULONG written;
		if (!InternetReadFile(request, bytes, sizeof(bytes), &got)) return internet_error();
		if (aborted(self)) return E_ABORT;
		if (got)
		{
			hr = ISequentialStream_Write(stream, bytes, got, &written);
			if (FAILED(hr)) return hr;
			if (written != got) return STG_E_MEDIUMFULL;
			pending += got;
		}
		if (pending && (!got || pending >= self->threshold))
		{
			if (aborted(self)) return E_ABORT;
			hr = IXMLHTTPRequest2Callback_OnDataAvailable(self->callback, &self->iface, stream);
			if (FAILED(hr)) return hr;
			pending = 0;
		}
		if (!got)
		{
			if (aborted(self)) return E_ABORT;
			return self->custom ? ISequentialStream_Write(stream, bytes, 0, &written) : S_OK;
		}
	}
	return E_ABORT;
}

static HRESULT issue(mx_http2 *self, HINTERNET session, HINTERNET *connection, HINTERNET *request,
	const WCHAR *method, const WCHAR *url, const BYTE *body, DWORD length, BOOL first_origin)
{
	URL_COMPONENTSW parts;
	WCHAR *host, *target;
	DWORD path_len, extra_len, flags;
	const WCHAR *hash;
	HRESULT hr = parse_url(url, &parts);
	if (FAILED(hr)) return hr;
	path_len = parts.dwUrlPathLength;
	extra_len = parts.dwExtraInfoLength;
	if (extra_len && (hash = wcschr(parts.lpszExtraInfo, '#'))) extra_len = hash - parts.lpszExtraInfo;
	host = SysAllocStringLen(parts.lpszHostName, parts.dwHostNameLength);
	target = mx_alloc((max(path_len, 1) + extra_len + 1) * sizeof(WCHAR));
	if (!host || !target) { hr = E_OUTOFMEMORY; goto done; }
	if (path_len) memcpy(target, parts.lpszUrlPath, path_len * sizeof(WCHAR));
	else { target[0] = '/'; path_len = 1; }
	if (extra_len) memcpy(target + path_len, parts.lpszExtraInfo, extra_len * sizeof(WCHAR));
	target[path_len + extra_len] = 0;
	flags = INTERNET_FLAG_NO_AUTO_REDIRECT | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_RELOAD |
		INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_COOKIES;
	if (!first_origin || self->no_auth) flags |= INTERNET_FLAG_NO_AUTH;
	if (parts.nScheme == INTERNET_SCHEME_HTTPS) flags |= INTERNET_FLAG_SECURE;
	*connection = InternetConnectW(session, host, parts.nPort,
		flags & INTERNET_FLAG_NO_AUTH ? NULL : self->user, flags & INTERNET_FLAG_NO_AUTH ? NULL : self->password,
		INTERNET_SERVICE_HTTP, 0, 0);
	if (!*connection) { hr = internet_error(); goto done; }
	*request = HttpOpenRequestW(*connection, method, target, NULL, NULL, NULL, flags, 0);
	if (!*request) { hr = internet_error(); goto done; }
	/* Don't forward caller headers (which can include credentials) to another origin. */
	if (first_origin && self->headers && *self->headers && !HttpAddRequestHeadersW(*request, self->headers,
		(DWORD)-1, HTTP_ADDREQ_FLAG_ADD | HTTP_ADDREQ_FLAG_REPLACE)) { hr = internet_error(); goto done; }
	hr = add_cookies(*request, &parts);
	if (SUCCEEDED(hr))
	{
		if (aborted(self)) hr = E_ABORT;
		else if (!HttpSendRequestW(*request, NULL, 0, (void *)body, length)) hr = internet_error();
	}
done:
	mx_free(target);
	SysFreeString(host);
	return hr;
}

static HRESULT transfer(mx_http2 *self, ISequentialStream *stream)
{
	HINTERNET session = NULL, connection = NULL, request = NULL;
	WCHAR *redirect = NULL;
	const WCHAR *url = self->url, *method = self->method;
	URL_COMPONENTSW origin;
	DWORD length = self->length;
	BYTE *body = NULL;
	HRESULT hr = parse_url(url, &origin);
	if (FAILED(hr)) return hr;
	if (length)
	{
		if (!(body = mx_alloc(length))) return E_OUTOFMEMORY;
		for (DWORD at = 0; at < length;)
		{
			ULONG got, wanted = min(length - at, (DWORD)65536);
			if (aborted(self)) { hr = E_ABORT; goto done; }
			hr = ISequentialStream_Read(self->upload, body + at, wanted, &got);
			if (FAILED(hr)) goto done;
			if (!got || got > wanted) { hr = STG_E_READFAULT; goto done; }
			at += got;
		}
	}
	session = InternetOpenW(self->no_defaults ? L"" : L"MSXML 6.0", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0);
	if (!session) { hr = internet_error(); goto done; }
	InternetSetOptionW(session, INTERNET_OPTION_CONNECT_TIMEOUT, &self->timeout, sizeof(self->timeout));
	InternetSetOptionW(session, INTERNET_OPTION_SEND_TIMEOUT, &self->timeout, sizeof(self->timeout));
	InternetSetOptionW(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &self->timeout, sizeof(self->timeout));
	for (unsigned count = 0; !aborted(self); ++count)
	{
		DWORD status, size = sizeof(status);
		URL_COMPONENTSW destination;
		WCHAR *location;
		if (FAILED(hr = parse_url(url, &destination))) goto done;
		hr = issue(self, session, &connection, &request, method, url, body, length, same_origin(&origin, &destination));
		if (FAILED(hr)) goto done;
		if (!HttpQueryInfoW(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &size, NULL))
		{
			hr = internet_error();
			goto done;
		}
		if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
		{
			hr = query_text(request, HTTP_QUERY_LOCATION, &location);
			if (SUCCEEDED(hr))
			{
				DWORD room = lstrlenW(url) + lstrlenW(location) + 16;
				WCHAR *next = mx_alloc(room * sizeof(WCHAR));
				hr = next ? UrlCombineW(url, location, next, &room, 0) : E_OUTOFMEMORY;
				mx_free(location);
				if (SUCCEEDED(hr))
				{
					BOOL secure = destination.nScheme == INTERNET_SCHEME_HTTPS;
					hr = parse_url(next, &destination);
					if (SUCCEEDED(hr) && (count >= 10 || (secure && destination.nScheme == INTERNET_SCHEME_HTTP)))
						hr = INET_E_REDIRECT_FAILED;
				}
				if (SUCCEEDED(hr) && self->report_redirect) hr = publish_headers(self, request, status);
				if (SUCCEEDED(hr)) hr = aborted(self) ? E_ABORT : IXMLHTTPRequest2Callback_OnRedirect(self->callback, &self->iface, next);
				if (FAILED(hr)) { mx_free(next); goto done; }
				mx_free(redirect);
				url = redirect = next;
				if ((status == 303 && lstrcmpiW(method, L"HEAD")) ||
					((status == 301 || status == 302) && !lstrcmpiW(method, L"POST")))
				{
					method = L"GET";
					length = 0;
				}
				InternetCloseHandle(request); request = NULL;
				InternetCloseHandle(connection); connection = NULL;
				continue;
			}
			if (hr != HRESULT_FROM_WIN32(ERROR_HTTP_HEADER_NOT_FOUND)) goto done;
		}
		hr = publish_headers(self, request, status);
		if (SUCCEEDED(hr)) hr = receive_body(self, request, stream);
		goto done;
	}
	hr = E_ABORT;
done:
	if (request) InternetCloseHandle(request);
	if (connection) InternetCloseHandle(connection);
	if (session) InternetCloseHandle(session);
	mx_free(body);
	mx_free(redirect);
	return hr;
}

static DWORD WINAPI worker(void *arg)
{
	mx_http2 *self = arg;
	IXMLHTTPRequest2Callback *callback = self->callback;
	ISequentialStream *upload = self->upload;
	HRESULT initialized = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	HRESULT hr = initialized;
	ISequentialStream *stream = self->custom;
	if (!stream) stream = new_stream();
	if (SUCCEEDED(hr)) hr = stream ? transfer(self, stream) : E_OUTOFMEMORY;
	EnterCriticalSection(&self->lock);
	if (self->aborted) hr = E_ABORT;
	self->upload = self->custom = NULL;
	self->callback = NULL;
	self->running = FALSE;
	LeaveCriticalSection(&self->lock);
	if (FAILED(hr)) IXMLHTTPRequest2Callback_OnError(callback, &self->iface, hr);
	else IXMLHTTPRequest2Callback_OnResponseReceived(callback, &self->iface, stream);
	if (stream) ISequentialStream_Release(stream);
	if (upload) ISequentialStream_Release(upload);
	IXMLHTTPRequest2Callback_Release(callback);
	if (SUCCEEDED(initialized)) CoUninitialize();
	release(&self->iface);
	return 0;
}

static HRESULT WINAPI send_request(IXMLHTTPRequest2 *iface, ISequentialStream *body, ULONGLONG length)
{
	mx_http2 *self = from_iface(iface);
	HRESULT hr = S_OK;
	if ((!body && length) || length > MAXDWORD) return E_INVALIDARG;
	if (body) ISequentialStream_AddRef(body);
	addref(iface);
	EnterCriticalSection(&self->lock);
	if (!self->callback || self->running) hr = E_UNEXPECTED;
	else
	{
		HANDLE thread;
		self->running = TRUE;
		self->upload = body;
		self->length = (DWORD)length;
		thread = CreateThread(NULL, 0, worker, self, 0, NULL);
		if (thread) CloseHandle(thread);
		else
		{
			hr = HRESULT_FROM_WIN32(GetLastError());
			self->running = FALSE;
			self->upload = NULL;
		}
	}
	LeaveCriticalSection(&self->lock);
	if (FAILED(hr))
	{
		if (body) ISequentialStream_Release(body);
		release(iface);
	}
	return hr;
}

static const IXMLHTTPRequest2Vtbl table = {
	query, addref, release, open_request, send_request, abort_request, set_cookie, set_stream, set_property,
	set_header, get_all_headers, get_cookie, get_header,
};

mx_http2 *mx_http2_new(IUnknown *owner)
{
	mx_http2 *self = mx_zalloc(sizeof(*self));
	if (!self) return NULL;
	self->iface.lpVtbl = &table;
	self->owner = owner;
	self->timeout = 30000;
	self->threshold = 4096;
	InitializeCriticalSection(&self->lock);
	return self;
}

void *mx_http2_interface(mx_http2 *self, REFIID iid)
{
	return self && IsEqualIID(iid, &xhr2_iid) ? &self->iface : NULL;
}

void mx_http2_free(mx_http2 *self)
{
	if (!self) return;
	if (self->callback) IXMLHTTPRequest2Callback_Release(self->callback);
	if (self->custom) ISequentialStream_Release(self->custom);
	SysFreeString(self->method); SysFreeString(self->url);
	SysFreeString(self->user); SysFreeString(self->password);
	mx_free(self->headers); mx_free(self->response);
	DeleteCriticalSection(&self->lock);
	mx_free(self);
}
