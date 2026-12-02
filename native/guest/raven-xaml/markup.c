/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* LoadComponent reads loose markup from the current package. The caller has already constructed the root (often an app-defined
 * subclass); only nested objects are activated here. Resolve names by XML namespace URI, not by the prefix the document uses. */
#include "xaml.h"
#include "xaml_tables.h"
#include <appmodel.h>
#include <roapi.h>
#include <shlwapi.h>
#include <initguid.h>
#include <xmllite.h>

static const WCHAR presentation[] = L"http://schemas.microsoft.com/winfx/2006/xaml/presentation";
static const WCHAR directives[] = L"http://schemas.microsoft.com/winfx/2006/xaml";
static const IID uri_iid = {0x9e365e57, 0x48b2, 0x4160, {0x95, 0x6f, 0xc7, 0x38, 0x51, 0x20, 0xbb, 0xfc}};

/* Only local ms-appx:/// paths with ordinary, unescaped segments for now. Don't fall back to the current working directory. */
static HRESULT component_stream(IInspectable *locator, IStream **out)
{
	IUnknown *uri = NULL;
	HSTRING raw = NULL;
	HRESULT hr = locator->lpVtbl->QueryInterface(locator, &uri_iid, (void **)&uri);
	if (FAILED(hr))
		return hr;
	/* IUriRuntimeClass.AbsoluteUri */
	hr = ((HRESULT (WINAPI *)(void *, HSTRING *))method(uri, 6))(uri, &raw);
	release(uri);
	if (FAILED(hr))
		return hr;
	UINT32 length, size = MAX_PATH;
	const WCHAR *text = WindowsGetStringRawBuffer(raw, &length);
	static const WCHAR prefix[] = L"ms-appx:///";
	UINT32 start = ARRAYSIZE(prefix) - 1;
	WCHAR path[MAX_PATH];
	if (length <= start || CompareStringOrdinal(text, start, prefix, start, TRUE) != CSTR_EQUAL) {
		hr = E_INVALIDARG;
		goto done;
	}
	LONG error = GetCurrentPackagePath(&size, path);
	if (error) {
		hr = HRESULT_FROM_WIN32(error);
		goto done;
	}
	UINT32 used = (UINT32)lstrlenW(path);
	for (UINT32 i = start; i <= length; ++i) {
		if (i != length && text[i] != L'/') {
			if (text[i] < 32 || text[i] == L'\\' || text[i] == L':' || text[i] == L'%' || text[i] == L'?' || text[i] == L'#') {
				hr = E_INVALIDARG;
				goto done;
			}
			continue;
		}
		UINT32 n = i - start;
		if (!n || text[i-1] == L'.' || text[i-1] == L' ') {
			hr = E_INVALIDARG;
			goto done;
		}
		if (n >= MAX_PATH - used - 1) {
			hr = HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
			goto done;
		}
		path[used++] = L'\\';
		memcpy(path + used, text + start, n * sizeof(WCHAR));
		used += n;
		start = i + 1;
	}
	path[used] = 0;
	hr = SHCreateStreamOnFileW(path, STGM_READ | STGM_SHARE_DENY_WRITE, out);
done:
	WindowsDeleteString(raw);
	return hr;
}

struct markup_type {
	const WCHAR *name, *runtime_name;
	const IID *iid;
};

static const struct markup_type types[] = {
	{L"Grid", L"Windows.UI.Xaml.Controls.Grid", &iid_IGrid},
	{L"Page", L"Windows.UI.Xaml.Controls.Page", &iid_IPage},
	{L"UserControl", L"Windows.UI.Xaml.Controls.UserControl", &iid_IUserControl},
	{L"ContentControl", L"Windows.UI.Xaml.Controls.ContentControl", &iid_IContentControl},
};

static HRESULT make_element(IXmlReader *reader, IUnknown *root, IUnknown **out)
{
	const WCHAR *ns, *name;
	HRESULT hr = IXmlReader_GetNamespaceUri(reader, &ns, NULL);
	if (SUCCEEDED(hr)) hr = IXmlReader_GetLocalName(reader, &name, NULL);
	if (FAILED(hr)) return hr;
	if (lstrcmpW(ns, presentation)) return missing("XAML element namespace");
	for (size_t i = 0; i < ARRAYSIZE(types); ++i) {
		if (lstrcmpW(name, types[i].name)) continue;
		if (root) return root->lpVtbl->QueryInterface(root, types[i].iid, (void **)out);
		HSTRING class_name = NULL;
		hr = WindowsCreateString(types[i].runtime_name, lstrlenW(types[i].runtime_name), &class_name);
		if (SUCCEEDED(hr)) hr = RoActivateInstance(class_name, (IInspectable **)out);
		WindowsDeleteString(class_name);
		return hr;
	}
	return missing("XAML element type");
}

static HRESULT attributes(IXmlReader *reader, IUnknown *object, BOOL root)
{
	BOOL named = FALSE;
	HRESULT hr = IXmlReader_MoveToFirstAttribute(reader);
	while (hr == S_OK) {
		const WCHAR *ns, *name, *value;
		if (FAILED(hr = IXmlReader_GetNamespaceUri(reader, &ns, NULL)) || FAILED(hr = IXmlReader_GetLocalName(reader, &name, NULL)) ||
			FAILED(hr = IXmlReader_GetValue(reader, &value, NULL))) return hr;
		if (lstrcmpW(ns, L"http://www.w3.org/2000/xmlns/") && !(root && !lstrcmpW(ns, directives) && !lstrcmpW(name, L"Class"))) {
			UINT32 slot;
			if ((!*ns || !lstrcmpW(ns, directives)) && !lstrcmpW(name, L"Name")) {
				if (named || !*value) return E_INVALIDARG;
				named = TRUE;
				slot = IFrameworkElement_put_Name;
			} else if (!*ns && !lstrcmpW(name, L"Language")) slot = IFrameworkElement_put_Language;
			else return missing("XAML attribute");
			IUnknown *framework = NULL;
			HSTRING string = NULL;
			hr = object->lpVtbl->QueryInterface(object, &iid_IFrameworkElement, (void **)&framework);
			if (SUCCEEDED(hr)) hr = WindowsCreateString(value, lstrlenW(value), &string);
			if (SUCCEEDED(hr)) hr = ((HRESULT (WINAPI *)(void *, HSTRING))method(framework, slot))(framework, string);
			WindowsDeleteString(string);
			release(framework);
			if (FAILED(hr)) return hr;
		}
		hr = IXmlReader_MoveToNextAttribute(reader);
	}
	if (FAILED(hr)) return hr;
	IXmlReader_MoveToElement(reader);
	return S_OK;
}

typedef HRESULT (WINAPI *put_object)(void *, IUnknown *);
static HRESULT attach(IUnknown *parent, IUnknown *child, BOOL first)
{
	IUnknown *container = NULL, *items = NULL, *ui = NULL;
	HRESULT hr = child->lpVtbl->QueryInterface(child, &iid_IUIElement, (void **)&ui);
	if (FAILED(hr)) return hr;
	if (SUCCEEDED(parent->lpVtbl->QueryInterface(parent, &iid_IPanel, (void **)&container))) {
		hr = ((HRESULT (WINAPI *)(void *, IUnknown **))method(container, IPanel_get_Children))(container, &items);
		if (SUCCEEDED(hr)) hr = ((put_object)method(items, IVector_UIElement_Append))(items, ui);
	} else if (!first) hr = E_INVALIDARG;
	else if (SUCCEEDED(parent->lpVtbl->QueryInterface(parent, &iid_IUserControl, (void **)&container)))
		hr = ((put_object)method(container, IUserControl_put_Content))(container, ui);
	else if (SUCCEEDED(hr = parent->lpVtbl->QueryInterface(parent, &iid_IContentControl, (void **)&container)))
		hr = ((put_object)method(container, IContentControl_put_Content))(container, ui);
	release(items);
	release(container);
	release(ui);
	return hr;
}

static BOOL trivia(XmlNodeType type)
{
	return type == XmlNodeType_Whitespace || type == XmlNodeType_Comment || type == XmlNodeType_ProcessingInstruction;
}

/* Entered on a start tag. Returns on its matching end tag, or on the same tag for an empty element. */
static HRESULT read_element(IXmlReader *reader, IUnknown *root, UINT32 depth, IUnknown **out)
{
	IUnknown *object = NULL;
	BOOL empty = IXmlReader_IsEmptyElement(reader), first = TRUE;
	HRESULT hr = make_element(reader, root, &object);
	if (SUCCEEDED(hr) && root) element_from(root)->document_root = TRUE;
	if (SUCCEEDED(hr)) hr = attributes(reader, object, !depth);
	while (SUCCEEDED(hr) && !empty) {
		XmlNodeType type;
		hr = IXmlReader_Read(reader, &type);
		if (hr != S_OK) { if (hr == S_FALSE) hr = E_INVALIDARG; break; }
		if (type == XmlNodeType_EndElement) break;
		if (trivia(type)) continue;
		if (type != XmlNodeType_Element || depth >= 64) { hr = E_INVALIDARG; break; }
		IUnknown *child = NULL;
		hr = read_element(reader, NULL, depth + 1, &child);
		if (SUCCEEDED(hr)) hr = attach(object, child, first);
		release(child);
		first = FALSE;
	}
	if (FAILED(hr)) release(object);
	else *out = object;
	return hr;
}

HRESULT markup_load(IInspectable *component, IInspectable *locator)
{
	if (!component || !locator) return E_INVALIDARG;
	struct element *element = element_from((IUnknown *)component);
	if (!element) return missing("LoadComponent for a non-element root");
	if (element->base.thread != GetCurrentThreadId()) return RPC_E_WRONG_THREAD;
	IStream *stream = NULL;
	IXmlReader *reader = NULL;
	IUnknown *root = NULL;
	HRESULT hr = component_stream(locator, &stream);
	if (SUCCEEDED(hr)) hr = CreateXmlReader(&IID_IXmlReader, (void **)&reader, NULL);
	if (SUCCEEDED(hr)) hr = IXmlReader_SetInput(reader, (IUnknown *)stream);
	while (hr == S_OK) {
		XmlNodeType type;
		hr = IXmlReader_Read(reader, &type);
		if (hr != S_OK) break;
		if (trivia(type) || type == XmlNodeType_XmlDeclaration) continue;
		if (root || type != XmlNodeType_Element) { hr = E_INVALIDARG; break; }
		hr = read_element(reader, (IUnknown *)component, 0, &root);
	}
	if (hr == S_FALSE) hr = root ? S_OK : E_INVALIDARG;
	release(root);
	release(reader);
	release(stream);
	return hr;
}
