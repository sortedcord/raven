/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The XAML reader: loose markup into objects, as the documentation of XAML's syntax, of XAML namespaces and of Application.LoadComponent
 * describes it. It knows the types of Windows.UI.Xaml through their metadata (types.c) and makes them through their activation factories, as
 * any caller does.
 *
 * - LoadComponent reads markup from the current package: an ms-appx:/// address with ordinary, unescaped segments, never the working
 *   directory. The caller has made the root (often an app's class derived from Page, UserControl, ResourceDictionary or Application):
 *   the document's root element must be a type the component is, and only the objects inside it are made. A template's content is read
 *   the same way each time it is loaded (template.c), into a new root.
 * - Elements of the presentation namespace are named by the class's name alone; the XAML namespace gives the directives x:Name, x:Key,
 *   x:Class, x:ConnectionId, x:Uid and x:FieldModifier, and the elements x:String, x:Double, x:Int32 and x:Boolean. Names resolve by namespace
 *   address, not by the prefix a document uses. Elements and attributes of namespaces the markup-compatibility mc:Ignorable names are
 *   skipped, as are those of the designer's namespaces it names.
 * - An attribute sets a member of the object: one of its class or of a class it derives from, or an attached one, Owner.Member. Its text
 *   is converted to the member's type (convert.c), with these the reader converts itself: a TypeName names a type as an element does
 *   (prefix:Name or Name); a Setter's Property names a member of its style's TargetType, and its Value is converted to that member's type;
 *   a Uri is taken relative to the document's address.
 * - Text in braces is a markup extension: {StaticResource key} and {ThemeResource key} find the resource in the dictionaries of the objects
 *   being read, innermost first, then in the application's Resources, then in the system's theme resources (theme.c); {x:Null} is null. "{}" before text escapes the braces. Bindings
 *   and the other extensions are not read yet, and are named in the trace.
 * - A property element, Owner.Member, sets the member to the object it holds, when that object is of the member's type; otherwise the
 *   member is a collection, and each object it holds is added to it. An object's other children go to its content property in the same
 *   way, or, for an object that is itself a collection, to it. A dictionary's items take their x:Key, or their x:Name, and a style
 *   without either takes its TargetType, as an implicit style does. Text content is converted to the content property's type, its white
 *   space collapsed.
 * - An object with x:ConnectionId is given to the root's IComponentConnector.Connect once its attributes are set, as the code XAML's
 *   compiler writes expects; names are registered in the page's scope as the elements are attached (namescope.c).
 * - Anything else in the markup, or a type, member or value the runtime does not have, fails the whole load, with what is missing in the
 *   trace. */
#include "xaml.h"
#include "xaml_tables.h"
#include <appmodel.h>
#include <roapi.h>
#include <shlwapi.h>
#include <initguid.h>
#include <xmllite.h>

static const WCHAR presentation[] = L"http://schemas.microsoft.com/winfx/2006/xaml/presentation";
static const WCHAR directives[] = L"http://schemas.microsoft.com/winfx/2006/xaml";
static const WCHAR compatibility[] = L"http://schemas.openxmlformats.org/markup-compatibility/2006";
static const WCHAR xmlns[] = L"http://www.w3.org/2000/xmlns/";
static const IID uri_iid = {0x9e365e57, 0x48b2, 0x4160, {0x95, 0x6f, 0xc7, 0x38, 0x51, 0x20, 0xbb, 0xfc}};

#define DEPTH_LIMIT 256
#define BINDING_LIMIT 64
#define IGNORED_LIMIT 16
/* Places of IDependencyObject's GetValue and SetValue, IVector<T>.Append and IMap<K, V>.Insert. */
enum { GET_VALUE = 6, SET_VALUE = 7, VECTOR_APPEND = 13, MAP_INSERT = 10 };
#define KIND_METADATA 1
#define KIND_CUSTOM 2

struct binding {
	WCHAR prefix[32];
	WCHAR *uri;
	UINT32 depth;
};

/* An object being read, and the ones around it. */
struct frame {
	IUnknown *object;
	const struct xaml_class *type;
	struct frame *up;
};

struct reader {
	IXmlReader *xml;
	HSTRING document;
	IUnknown *connector;
	struct frame *top;
	UINT32 depth;
	struct binding bindings[BINDING_LIMIT];
	UINT32 bound;
	WCHAR *ignored[IGNORED_LIMIT];
	UINT32 ignorable;
};

static HRESULT unknown_name(const char *what, const WCHAR *name)
{
	char text[192];
	int at = lstrlenA(what);
	if (at > 120)
		at = 120;
	memcpy(text, what, at);
	text[at++] = ' ';
	int written = WideCharToMultiByte(CP_UTF8, 0, name, -1, text + at, (int)sizeof text - at - 1, NULL, NULL);
	text[written > 0 ? at + written - 1 : at] = 0;
	return missing(text);
}

static BOOL starts(const WCHAR *text, const WCHAR *prefix)
{
	const int length = lstrlenW(prefix);
	return lstrlenW(text) >= length && same_text(text, length, prefix, length, FALSE);
}

static WCHAR *copy_text(const WCHAR *text)
{
	const size_t size = (lstrlenW(text) + 1) * sizeof(WCHAR);
	WCHAR *made = ALLOC(size);
	if (made)
		memcpy(made, text, size);
	return made;
}

/* Only local ms-appx:/// paths with ordinary, unescaped segments for now. Don't fall back to the current working directory. */
static HRESULT component_stream(const WCHAR *text, UINT32 length, IStream **out)
{
	UINT32 size = MAX_PATH;
	static const WCHAR prefix[] = L"ms-appx:///";
	UINT32 start = ARRAYSIZE(prefix) - 1;
	WCHAR path[MAX_PATH];
	if (length <= start || CompareStringOrdinal(text, start, prefix, start, TRUE) != CSTR_EQUAL)
		return E_INVALIDARG;
	LONG error = GetCurrentPackagePath(&size, path);
	if (error)
		return HRESULT_FROM_WIN32(error);
	UINT32 used = (UINT32)lstrlenW(path);
	for (UINT32 i = start; i <= length; ++i) {
		if (i != length && text[i] != L'/') {
			if (text[i] < 32 || text[i] == L'\\' || text[i] == L':' || text[i] == L'%' || text[i] == L'?' || text[i] == L'#')
				return E_INVALIDARG;
			continue;
		}
		UINT32 n = i - start;
		if (!n || text[i-1] == L'.' || text[i-1] == L' ')
			return E_INVALIDARG;
		if (n >= MAX_PATH - used - 1)
			return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
		path[used++] = L'\\';
		memcpy(path + used, text + start, n * sizeof(WCHAR));
		used += n;
		start = i + 1;
	}
	path[used] = 0;
	return SHCreateStreamOnFileW(path, STGM_READ | STGM_SHARE_DENY_WRITE, out);
}

/* The absolute address of a Uri, IUriRuntimeClass.AbsoluteUri. */
static HRESULT uri_text(IUnknown *any, HSTRING *out)
{
	IUnknown *uri = NULL;
	*out = NULL;
	HRESULT hr = any->lpVtbl->QueryInterface(any, &uri_iid, (void **)&uri);
	if (SUCCEEDED(hr))
		hr = ((HRESULT (WINAPI *)(void *, HSTRING *))method(uri, 6))(uri, out);
	release(uri);
	return hr;
}

/* Namespaces */
static const WCHAR *namespace_of(struct reader *r, const WCHAR *prefix)
{
	for (UINT32 index = r->bound; index--;)
		if (!lstrcmpW(r->bindings[index].prefix, prefix))
			return r->bindings[index].uri;
	return NULL;
}

static BOOL ignored(struct reader *r, const WCHAR *uri)
{
	if (!lstrcmpW(uri, compatibility))
		return TRUE;
	for (UINT32 index = 0; index < r->ignorable; ++index)
		if (!lstrcmpW(r->ignored[index], uri))
			return TRUE;
	return FALSE;
}

/* The element's namespace declarations, and the namespaces its mc:Ignorable names; the reader stays on the element. */
static HRESULT declare(struct reader *r)
{
	HRESULT hr = IXmlReader_MoveToFirstAttribute(r->xml);
	const WCHAR *ignorable = NULL;
	while (hr == S_OK) {
		const WCHAR *ns, *name, *value;
		if (FAILED(hr = IXmlReader_GetNamespaceUri(r->xml, &ns, NULL)) || FAILED(hr = IXmlReader_GetLocalName(r->xml, &name, NULL)) ||
			FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)))
			return hr;
		if (!lstrcmpW(ns, xmlns)) {
			const WCHAR *prefix = lstrcmpW(name, L"xmlns") ? name : L"";
			if (r->bound == BINDING_LIMIT || lstrlenW(prefix) >= 32)
				return missing("XAML namespace declarations past the reader's limit");
			struct binding *made = &r->bindings[r->bound];
			if (!(made->uri = copy_text(value)))
				return E_OUTOFMEMORY;
			lstrcpyW(made->prefix, prefix);
			made->depth = r->depth;
			++r->bound;
		} else if (!lstrcmpW(ns, compatibility) && !lstrcmpW(name, L"Ignorable"))
			ignorable = value;
		hr = IXmlReader_MoveToNextAttribute(r->xml);
	}
	if (FAILED(hr))
		return hr;
	if (ignorable) {
		WCHAR *list = copy_text(ignorable), *at = list;
		if (!list)
			return E_OUTOFMEMORY;
		while (*at) {
			while (*at == L' ' || *at == L'\t' || *at == L'\r' || *at == L'\n')
				++at;
			WCHAR *start = at;
			while (*at && *at != L' ' && *at != L'\t' && *at != L'\r' && *at != L'\n')
				++at;
			if (start == at)
				break;
			WCHAR saved = *at;
			*at = 0;
			const WCHAR *uri = namespace_of(r, start);
			if (uri && r->ignorable < IGNORED_LIMIT && !(r->ignored[r->ignorable] = copy_text(uri))) {
				FREE(list);
				return E_OUTOFMEMORY;
			}
			if (uri && r->ignorable < IGNORED_LIMIT)
				++r->ignorable;
			*at = saved;
		}
		FREE(list);
	}
	IXmlReader_MoveToElement(r->xml);
	return S_OK;
}

static void undeclare(struct reader *r)
{
	while (r->bound && r->bindings[r->bound - 1].depth >= r->depth)
		FREE(r->bindings[--r->bound].uri);
}

/* Members */
static HRESULT dependency_face(IUnknown *object, IUnknown **out)
{
	return object->lpVtbl->QueryInterface(object, &iid_dependency_object, (void **)out);
}

/* The object as its class's default interface, or as it is when that is not known. */
static HRESULT as_type(IUnknown *value, const WCHAR *type_name, IUnknown **out)
{
	const struct xaml_class *type = type_name ? type_named(type_name, (UINT32)lstrlenW(type_name)) : NULL;
	*out = NULL;
	if (!value)
		return S_OK;
	if (type && type->face)
		return value->lpVtbl->QueryInterface(value, type->face, (void **)out);
	reference(*out = value);
	return S_OK;
}

struct type_name {
	HSTRING name;
	INT32 kind;
};

/* Whether a member's value is an object, passed as an interface pointer: anything but a primitive, an enumeration or a structure. */
static BOOL reference_type(const WCHAR *type)
{
	static const WCHAR *const values[] = {L"Boolean", L"Char16", L"Double", L"Single", L"Int16", L"UInt16", L"Int32", L"UInt32", L"Int64",
		L"UInt64", L"UInt8", L"Guid", L"String", L"Windows.UI.Xaml.Thickness", L"Windows.UI.Xaml.CornerRadius", L"Windows.UI.Xaml.GridLength",
		L"Windows.UI.Color", L"Windows.Foundation.Point", L"Windows.Foundation.Size", L"Windows.Foundation.Rect",
		L"Windows.Foundation.TimeSpan", L"Windows.Foundation.DateTime", L"Windows.UI.Xaml.Duration", L"Windows.UI.Xaml.Media.Matrix",
		L"Windows.UI.Xaml.Media.Animation.KeyTime", L"Windows.UI.Xaml.Media.Animation.RepeatBehavior", L"Windows.UI.Text.FontWeight",
		L"Windows.UI.Xaml.Interop.TypeName"};
	for (size_t index = 0; index < ARRAYSIZE(values); ++index)
		if (!lstrcmpW(type, values[index]))
			return FALSE;
	return !enum_named(type);
}

static HRESULT set_member(IUnknown *object, const struct xaml_class *owner, const struct xaml_member *member, IInspectable *value)
{
	IUnknown *face = NULL, *property = NULL;
	HRESULT hr;
	if (member->statics) {
		if (SUCCEEDED(hr = member_property(owner, member, &property)) && SUCCEEDED(hr = dependency_face(object, &face)))
			hr = ((HRESULT (WINAPI *)(void *, IUnknown *, IInspectable *))method(face, SET_VALUE))(face, property, value);
		release(face);
		release(property);
		return hr;
	}
	if (!member->setter)
		return unknown_name("XAML set of the read-only member", member->name);
	if (FAILED(hr = object->lpVtbl->QueryInterface(object, member->face, (void **)&face)))
		return hr;
	void *setter = method(face, member->setter);
	const WCHAR *type = member->type;
	if (!lstrcmpW(type, L"String")) {
		HSTRING text = NULL;
		if (SUCCEEDED(hr = unbox_string(value, &text)))
			hr = ((HRESULT (WINAPI *)(void *, HSTRING))setter)(face, text);
		WindowsDeleteString(text);
	} else if (!lstrcmpW(type, L"Boolean")) {
		boolean flag = FALSE;
		if (SUCCEEDED(hr = unbox_boolean(value, &flag)))
			hr = ((HRESULT (WINAPI *)(void *, boolean))setter)(face, flag);
	} else if (!lstrcmpW(type, L"Double")) {
		DOUBLE number = 0;
		if (SUCCEEDED(hr = unbox_double(value, &number)))
			hr = ((HRESULT (WINAPI *)(void *, DOUBLE))setter)(face, number);
	} else if (!lstrcmpW(type, L"Int32") || !lstrcmpW(type, L"UInt32") || enum_named(type)) {
		INT32 number = 0;
		if (SUCCEEDED(hr = unbox_enum(value, &number)))
			hr = ((HRESULT (WINAPI *)(void *, INT32))setter)(face, number);
	} else if (!lstrcmpW(type, L"Windows.UI.Xaml.Interop.TypeName")) {
		struct type_name name = {NULL, 0};
		if (SUCCEEDED(hr = unbox_struct(value, &iid_IReference_TypeName, &name)))
			hr = ((HRESULT (WINAPI *)(void *, struct type_name))setter)(face, name);
		WindowsDeleteString(name.name);
	} else if (reference_type(type)) {
		IUnknown *typed = NULL;
		if (SUCCEEDED(hr = as_type((IUnknown *)value, type, &typed)))
			hr = ((HRESULT (WINAPI *)(void *, IUnknown *))setter)(face, typed);
		release(typed);
	} else
		hr = unknown_name("XAML set of a member of the type", type);
	release(face);
	return hr;
}

static HRESULT get_member(IUnknown *object, const struct xaml_class *owner, const struct xaml_member *member, IInspectable **out)
{
	IUnknown *face = NULL, *property = NULL;
	HRESULT hr;
	*out = NULL;
	if (member->statics) {
		if (SUCCEEDED(hr = member_property(owner, member, &property)) && SUCCEEDED(hr = dependency_face(object, &face)))
			hr = ((HRESULT (WINAPI *)(void *, IUnknown *, IInspectable **))method(face, GET_VALUE))(face, property, out);
	} else if (SUCCEEDED(hr = object->lpVtbl->QueryInterface(object, member->face, (void **)&face))) {
		if (!lstrcmpW(member->type, L"Windows.UI.Xaml.Interop.TypeName")) {
			/* A TypeName is returned as a structure: it is boxed here. */
			struct type_name name = {NULL, 0};
			if (SUCCEEDED(hr = ((HRESULT (WINAPI *)(void *, struct type_name *))method(face, member->getter))(face, &name)) &&
				WindowsGetStringLen(name.name))
				hr = box_type_name(name.name, name.kind, &iid_IReference_TypeName, out);
			WindowsDeleteString(name.name);
		} else if (reference_type(member->type))
			hr = ((HRESULT (WINAPI *)(void *, IInspectable **))method(face, member->getter))(face, out);
		else
			hr = unknown_name("XAML read of a member of the type", member->type);
	}
	release(face);
	release(property);
	return hr;
}

static HRESULT add_item(IUnknown *collection, const IID *items, BOOL map, const WCHAR *item_type, IInspectable *key, IInspectable *item)
{
	IUnknown *face = NULL, *typed = NULL;
	if (!collection)
		return E_POINTER;
	HRESULT hr = collection->lpVtbl->QueryInterface(collection, items, (void **)&face);
	if (FAILED(hr))
		return hr;
	if (map) {
		boolean replaced = FALSE;
		if (!key)
			hr = missing("XAML dictionary item with no key");
		else
			hr = ((HRESULT (WINAPI *)(void *, IInspectable *, IInspectable *, boolean *))method(face, MAP_INSERT))(face, key, item, &replaced);
	} else if (SUCCEEDED(hr = as_type((IUnknown *)item, item_type, &typed)))
		hr = ((HRESULT (WINAPI *)(void *, IUnknown *))method(face, VECTOR_APPEND))(face, typed);
	release(typed);
	release(face);
	return hr;
}

/* Types named in markup */
static const struct xaml_class *markup_type(struct reader *r, const WCHAR *ns, const WCHAR *name)
{
	return !lstrcmpW(ns, presentation) ? type_of_markup(name) : NULL;
}

/* A TypeName from its name in markup, prefix:Name or Name. */
static HRESULT type_name_value(struct reader *r, const WCHAR *text, IInspectable **out)
{
	WCHAR prefix[32] = L"";
	const WCHAR *colon = text, *name = text;
	while (*colon && *colon != L':')
		++colon;
	if (*colon) {
		if (colon - text >= 32)
			return E_INVALIDARG;
		memcpy(prefix, text, (colon - text) * sizeof(WCHAR));
		prefix[colon - text] = 0;
		name = colon + 1;
	}
	const WCHAR *ns = namespace_of(r, prefix);
	if (!ns)
		return E_INVALIDARG;
	HSTRING full = NULL;
	HRESULT hr;
	INT32 kind = KIND_METADATA;
	if (starts(ns, L"using:")) {
		WCHAR made[256];
		if (lstrlenW(ns + 6) + lstrlenW(name) + 2 > (int)ARRAYSIZE(made))
			return E_INVALIDARG;
		lstrcpyW(made, ns + 6);
		lstrcatW(made, L".");
		lstrcatW(made, name);
		hr = WindowsCreateString(made, (UINT32)lstrlenW(made), &full);
		kind = KIND_CUSTOM;
	} else {
		const struct xaml_class *type = markup_type(r, ns, name);
		if (!type)
			return unknown_name("XAML type", name);
		hr = WindowsCreateString(type->name, (UINT32)lstrlenW(type->name), &full);
	}
	if (SUCCEEDED(hr))
		hr = box_type_name(full, kind, &iid_IReference_TypeName, out);
	WindowsDeleteString(full);
	return hr;
}

/* The member a setter names: Member of its style's target type, or Owner.Member. */
static HRESULT setter_property(struct reader *r, const WCHAR *text, IUnknown **out)
{
	*out = NULL;
	const struct xaml_class *type = NULL, *owner = NULL;
	const WCHAR *dot = text, *name = text;
	while (*dot && *dot != L'.')
		++dot;
	if (*dot) {
		WCHAR owner_name[96];
		if (dot - text >= (int)ARRAYSIZE(owner_name))
			return E_INVALIDARG;
		memcpy(owner_name, text, (dot - text) * sizeof(WCHAR));
		owner_name[dot - text] = 0;
		type = type_of_markup(owner_name);
		name = dot + 1;
	} else {
		for (struct frame *at = r->top; at && !type; at = at->up)
			if (at->type && type_is(at->type, L"Windows.UI.Xaml.Style")) {
				IInspectable *target = NULL;
				struct type_name value = {NULL, 0};
				const struct xaml_member *member = type_member(at->type, L"TargetType", &owner);
				HRESULT hr = member ? get_member(at->object, owner, member, &target) : E_UNEXPECTED;
				if (SUCCEEDED(hr) && target && SUCCEEDED(hr = unbox_struct(target, &iid_IReference_TypeName, &value))) {
					UINT32 length;
					const WCHAR *raw = WindowsGetStringRawBuffer(value.name, &length);
					type = type_named(raw, length);
					if (!type && length)
						hr = unknown_name("XAML setter for a style of the type", raw);
				}
				WindowsDeleteString(value.name);
				release(target);
				if (FAILED(hr))
					return hr;
				if (!type)
					return E_INVALIDARG;
			}
	}
	if (!type)
		return unknown_name("XAML setter without a target type for", text);
	const struct xaml_member *member = type_member(type, name, &owner);
	if (!member || !member->statics)
		return unknown_name("XAML setter of the member", text);
	return member_property(owner, member, out);
}

/* Resources */
static HRESULT find_in(IUnknown *dictionary, IInspectable *key, IInspectable **out)
{
	struct dictionary *found = dictionary ? dictionary_from(dictionary) : NULL;
	return found ? dictionary_find(found, key, out) : E_FAIL;
}

static HRESULT static_resource(struct reader *r, const WCHAR *key_text, IInspectable **out)
{
	HSTRING text = NULL;
	IInspectable *key = NULL;
	HRESULT hr = WindowsCreateString(key_text, (UINT32)lstrlenW(key_text), &text);
	if (SUCCEEDED(hr))
		hr = box_string(text, &key);
	WindowsDeleteString(text);
	if (FAILED(hr))
		return hr;
	hr = E_FAIL;
	for (struct frame *at = r->top; at && FAILED(hr); at = at->up) {
		if (!at->type)
			continue;
		if (type_is(at->type, L"Windows.UI.Xaml.ResourceDictionary"))
			hr = find_in(at->object, key, out);
		else if (type_is(at->type, L"Windows.UI.Xaml.FrameworkElement")) {
			struct element *element = element_from(at->object);
			if (element && element->resources)
				hr = find_in(element->resources, key, out);
		}
	}
	if (FAILED(hr))
		hr = find_in(application_held_resources(), key, out);
	if (FAILED(hr))
		hr = find_in(system_theme(), key, out);
	release(key);
	return FAILED(hr) ? unknown_name("XAML resource", key_text) : S_OK;
}

static BOOL space(WCHAR c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; }

/* A markup extension: {Name argument}, {Name Key=argument}. */
static HRESULT extension(struct reader *r, const WCHAR *text, IInspectable **out)
{
	WCHAR name[64], argument[256];
	const WCHAR *at = text + 1;
	int length = 0;
	*out = NULL;
	while (space(*at))
		++at;
	while (*at && !space(*at) && *at != L'}' && length < (int)ARRAYSIZE(name) - 1)
		name[length++] = *at++;
	name[length] = 0;
	while (space(*at))
		++at;
	length = 0;
	while (*at && *at != L'}' && length < (int)ARRAYSIZE(argument) - 1)
		argument[length++] = *at++;
	if (*at != L'}' || at[1])
		return E_INVALIDARG;
	while (length && space(argument[length - 1]))
		--length;
	argument[length] = 0;
	const WCHAR *value = argument;
	static const WCHAR resource_key[] = L"ResourceKey=";
	if (starts(value, resource_key))
		value += ARRAYSIZE(resource_key) - 1;
	WCHAR *colon = name;
	while (*colon && *colon != L':')
		++colon;
	const BOOL prefixed = *colon != 0;
	const WCHAR *local = prefixed ? colon + 1 : name;
	if (prefixed)
		*colon = 0;
	const WCHAR *ns = namespace_of(r, prefixed ? name : L"");
	if (!ns)
		ns = L"";
	if (!lstrcmpW(ns, directives) && !lstrcmpW(local, L"Null"))
		return S_OK;
	if (!lstrcmpW(ns, presentation) && (!lstrcmpW(local, L"StaticResource") || !lstrcmpW(local, L"ThemeResource")) && *value)
		return static_resource(r, value, out);
	return unknown_name("XAML markup extension", local);
}

/* The value of a member from an attribute's text. */
static HRESULT attribute_value(struct reader *r, const struct xaml_member *member, IUnknown *object, const struct xaml_class *type,
	const WCHAR *text, IInspectable **out)
{
	*out = NULL;
	if (text[0] == L'{' && text[1] == L'}')
		text += 2;
	else if (text[0] == L'{')
		return extension(r, text, out);
	const WCHAR *kind = member->type;
	if (!lstrcmpW(kind, L"Windows.UI.Xaml.Interop.TypeName"))
		return type_name_value(r, text, out);
	if (!lstrcmpW(kind, L"Windows.UI.Xaml.DependencyProperty"))
		return setter_property(r, text, (IUnknown **)out);
	if (!lstrcmpW(kind, L"Windows.Foundation.Uri")) {
		/* Relative to the document: its address up to its last '/'. */
		BOOL absolute = FALSE;
		for (const WCHAR *at = text; *at && *at != L'/'; ++at)
			if (*at == L':')
				absolute = TRUE;
		UINT32 base_length = 0;
		const WCHAR *base = WindowsGetStringRawBuffer(r->document, &base_length);
		if (!absolute && text[0] == L'/')
			base_length = lstrlenW(L"ms-appx://");
		else if (!absolute)
			while (base_length && base[base_length - 1] != L'/')
				--base_length;
		else
			base_length = 0;
		WCHAR made[1024];
		if (base_length + lstrlenW(text) + 1 > ARRAYSIZE(made))
			return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);
		memcpy(made, base, base_length * sizeof(WCHAR));
		lstrcpyW(made + base_length, text);
		return uri_make(made, (UINT32)lstrlenW(made), (void **)out);
	}
	if (type && type_is(type, L"Windows.UI.Xaml.Setter") && !lstrcmpW(member->name, L"Value")) {
		IInspectable *property = NULL;
		const struct xaml_class *owner;
		const struct xaml_member *target = type_member(type, L"Property", &owner);
		HRESULT hr = target ? get_member(object, owner, target, &property) : E_UNEXPECTED;
		const WCHAR *property_type = SUCCEEDED(hr) && property ? property_type_name((IUnknown *)property) : NULL;
		release(property);
		if (FAILED(hr))
			return hr;
		if (!property_type)
			return missing("XAML setter value before its property");
		kind = property_type;
	}
	return convert_text(kind, text, out);
}

static HRESULT set_attribute(struct reader *r, IUnknown *object, const struct xaml_class *type, const WCHAR *name, const WCHAR *text)
{
	const struct xaml_class *owner = NULL, *in = type;
	const WCHAR *member_name = name;
	WCHAR owner_name[96];
	for (const WCHAR *dot = name; *dot; ++dot)
		if (*dot == L'.') {
			if (dot - name >= (int)ARRAYSIZE(owner_name))
				return E_INVALIDARG;
			memcpy(owner_name, name, (dot - name) * sizeof(WCHAR));
			owner_name[dot - name] = 0;
			if (!(in = type_of_markup(owner_name)))
				return unknown_name("XAML type", owner_name);
			member_name = dot + 1;
			break;
		}
	const struct xaml_member *member = type_member(in, member_name, &owner);
	if (!member)
		return unknown_name("XAML member", name);
	IInspectable *value = NULL;
	HRESULT hr = attribute_value(r, member, object, type, text, &value);
	if (SUCCEEDED(hr))
		hr = set_member(object, owner, member, value);
	release(value);
	return hr;
}

static BOOL trivia(XmlNodeType type)
{
	return type == XmlNodeType_Whitespace || type == XmlNodeType_Comment || type == XmlNodeType_ProcessingInstruction;
}

/* Skips the element the reader is on, with everything in it. */
static HRESULT skip(struct reader *r)
{
	if (IXmlReader_IsEmptyElement(r->xml))
		return S_OK;
	UINT32 depth = 1;
	HRESULT hr;
	XmlNodeType type;
	while ((hr = IXmlReader_Read(r->xml, &type)) == S_OK) {
		if (type == XmlNodeType_Element && !IXmlReader_IsEmptyElement(r->xml))
			++depth;
		else if (type == XmlNodeType_EndElement && !--depth)
			return S_OK;
	}
	return FAILED(hr) ? hr : E_INVALIDARG;
}

/* Text */
struct text {
	WCHAR *data;
	size_t length, capacity;
};

static BOOL append(struct text *self, const WCHAR *more, size_t count)
{
	if (self->length + count + 1 > self->capacity) {
		size_t capacity = (self->length + count + 1) * 2;
		WCHAR *grown = self->data ? HeapReAlloc(GetProcessHeap(), 0, self->data, capacity * sizeof(WCHAR)) : ALLOC(capacity * sizeof(WCHAR));
		if (!grown)
			return FALSE;
		self->data = grown;
		self->capacity = capacity;
	}
	memcpy(self->data + self->length, more, count * sizeof(WCHAR));
	self->length += count;
	self->data[self->length] = 0;
	return TRUE;
}

static BOOL append_escaped(struct text *self, const WCHAR *text)
{
	for (; *text; ++text) {
		const WCHAR *entity = *text == L'&' ? L"&amp;" : *text == L'<' ? L"&lt;" : *text == L'>' ? L"&gt;" : *text == L'"' ? L"&quot;" : NULL;
		if (!(entity ? append(self, entity, lstrlenW(entity)) : append(self, text, 1)))
			return FALSE;
	}
	return TRUE;
}

/* The XML of the element the reader is on, with everything in it, as a document of its own: the namespaces in scope are declared on it. */
static HRESULT record(struct reader *r, struct text *out)
{
	UINT32 depth = 0;
	BOOL first = TRUE;
	HRESULT hr = S_OK;
	XmlNodeType type = XmlNodeType_Element;
	do {
		const WCHAR *name, *value;
		if (type == XmlNodeType_Element) {
			BOOL empty = IXmlReader_IsEmptyElement(r->xml);
			if (FAILED(hr = IXmlReader_GetQualifiedName(r->xml, &name, NULL)))
				return hr;
			if (!append(out, L"<", 1) || !append(out, name, lstrlenW(name)))
				return E_OUTOFMEMORY;
			if (first)
				for (UINT32 index = 0; index < r->bound; ++index) {
					BOOL shadowed = FALSE;
					for (UINT32 later = index + 1; later < r->bound; ++later)
						shadowed |= !lstrcmpW(r->bindings[later].prefix, r->bindings[index].prefix);
					if (shadowed)
						continue;
					if (!append(out, L" xmlns", 6) || (r->bindings[index].prefix[0] && (!append(out, L":", 1) ||
						!append(out, r->bindings[index].prefix, lstrlenW(r->bindings[index].prefix)))) || !append(out, L"=\"", 2) ||
						!append_escaped(out, r->bindings[index].uri) || !append(out, L"\"", 1))
						return E_OUTOFMEMORY;
				}
			hr = IXmlReader_MoveToFirstAttribute(r->xml);
			while (hr == S_OK) {
				const WCHAR *ns;
				if (FAILED(hr = IXmlReader_GetQualifiedName(r->xml, &name, NULL)) || FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)) ||
					FAILED(hr = IXmlReader_GetNamespaceUri(r->xml, &ns, NULL)))
					return hr;
				if (!(first && !lstrcmpW(ns, xmlns)) && (!append(out, L" ", 1) || !append(out, name, lstrlenW(name)) ||
					!append(out, L"=\"", 2) || !append_escaped(out, value) || !append(out, L"\"", 1)))
					return E_OUTOFMEMORY;
				hr = IXmlReader_MoveToNextAttribute(r->xml);
			}
			if (FAILED(hr))
				return hr;
			IXmlReader_MoveToElement(r->xml);
			first = FALSE;
			if (!append(out, empty ? L"/>" : L">", empty ? 2 : 1))
				return E_OUTOFMEMORY;
			if (!empty)
				++depth;
		} else if (type == XmlNodeType_EndElement) {
			if (FAILED(hr = IXmlReader_GetQualifiedName(r->xml, &name, NULL)))
				return hr;
			if (!append(out, L"</", 2) || !append(out, name, lstrlenW(name)) || !append(out, L">", 1))
				return E_OUTOFMEMORY;
			--depth;
		} else if (type == XmlNodeType_Text || type == XmlNodeType_CDATA || type == XmlNodeType_Whitespace) {
			if (FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)))
				return hr;
			if (!append_escaped(out, value))
				return E_OUTOFMEMORY;
		}
		if (!depth)
			return S_OK;
	} while ((hr = IXmlReader_Read(r->xml, &type)) == S_OK);
	return FAILED(hr) ? hr : E_INVALIDARG;
}

/* White space collapsed to single spaces, without any at the ends, as XAML takes text content. */
static void collapse(WCHAR *text)
{
	WCHAR *to = text;
	BOOL gap = FALSE;
	for (const WCHAR *at = text; *at; ++at) {
		if (space(*at))
			gap = to != text;
		else {
			if (gap)
				*to++ = L' ';
			gap = FALSE;
			*to++ = *at;
		}
	}
	*to = 0;
}

static HRESULT read_object(struct reader *r, IUnknown *given, IInspectable **out, IInspectable **key);

/* Names in the trace the element a load failed in, with the error and the line, from the innermost element out. */
static void failed_in(struct reader *r, HRESULT hr)
{
	const WCHAR *name = L"";
	UINT line = 0;
	char text[160];
	IXmlReader_GetQualifiedName(r->xml, &name, NULL);
	IXmlReader_GetLineNumber(r->xml, &line);
	int at = wsprintfA(text, ": %08lx at line %u in ", (unsigned long)hr, line);
	int written = WideCharToMultiByte(CP_UTF8, 0, name, -1, text + at, (int)sizeof text - at - 1, NULL, NULL);
	text[written > 0 ? at + written - 1 : at] = 0;
	trace("XAML load failed", text);
}

/* A value for a member, or for an object that is a collection, from a child element or the text inside it. */
static HRESULT give(struct reader *r, IUnknown *object, const struct xaml_class *type, const struct xaml_class *owner,
	const struct xaml_member *member, IInspectable *value, IInspectable *key, BOOL *set)
{
	HRESULT hr;
	if (!member) {
		if (!type->items)
			return unknown_name("XAML content for an object with no content property:", type->name);
		return add_item(object, type->items, type->map, type->item_type, key, value);
	}
	/* The value of the member itself, when it is of the member's type and the member can be set; else an item of its collection. */
	const struct xaml_class *value_type = NULL, *member_type = type_named(member->type, (UINT32)lstrlenW(member->type));
	BOOL fits = !member->items || !member_type;
	if (!fits && value && member_type->face) {
		IUnknown *probe = NULL;
		fits = SUCCEEDED(value->lpVtbl->QueryInterface(value, member_type->face, (void **)&probe));
		release(probe);
	}
	(void)value_type;
	if (fits && (member->statics || member->setter)) {
		if (*set)
			return unknown_name("XAML second value for the member", member->name);
		*set = TRUE;
		return set_member(object, owner, member, value);
	}
	if (!member->items)
		return unknown_name("XAML value for the read-only member", member->name);
	IInspectable *collection = NULL;
	if (SUCCEEDED(hr = get_member(object, owner, member, &collection)))
		hr = add_item((IUnknown *)collection, member->items, member->map, member->item_type, key, value);
	release(collection);
	return hr;
}

/* The children of an object or a property element, up to its end tag: objects and text, given to the member (or, with none, the object). */
static HRESULT read_children(struct reader *r, IUnknown *object, const struct xaml_class *type, const struct xaml_class *owner,
	const struct xaml_member *member, BOOL property_element)
{
	BOOL set = FALSE;
	HRESULT hr;
	XmlNodeType node;
	struct text text = {0};
	while ((hr = IXmlReader_Read(r->xml, &node)) == S_OK) {
		if (node == XmlNodeType_EndElement)
			break;
		if (trivia(node))
			continue;
		if (node == XmlNodeType_Text || node == XmlNodeType_CDATA) {
			const WCHAR *value;
			if (FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)))
				break;
			if (!append(&text, value, lstrlenW(value))) {
				hr = E_OUTOFMEMORY;
				break;
			}
			continue;
		}
		if (node != XmlNodeType_Element) {
			hr = E_INVALIDARG;
			break;
		}
		const WCHAR *ns, *name;
		if (FAILED(hr = IXmlReader_GetNamespaceUri(r->xml, &ns, NULL)) || FAILED(hr = IXmlReader_GetLocalName(r->xml, &name, NULL)))
			break;
		if (ignored(r, ns)) {
			if (FAILED(hr = skip(r)))
				break;
			continue;
		}
		const WCHAR *dot = name;
		while (*dot && *dot != L'.')
			++dot;
		if (*dot && !property_element) {
			/* A property element: Owner.Member. */
			WCHAR owner_name[96];
			const struct xaml_class *declared = NULL, *in;
			if (dot - name >= (int)ARRAYSIZE(owner_name)) {
				hr = E_INVALIDARG;
				break;
			}
			memcpy(owner_name, name, (dot - name) * sizeof(WCHAR));
			owner_name[dot - name] = 0;
			in = markup_type(r, ns, owner_name);
			const struct xaml_member *target = in ? type_member(in, dot + 1, &declared) : NULL;
			if (!target) {
				hr = unknown_name("XAML property element", name);
				break;
			}
			++r->depth;
			hr = declare(r);
			if (SUCCEEDED(hr) && !IXmlReader_IsEmptyElement(r->xml))
				hr = read_children(r, object, type, declared, target, TRUE);
			undeclare(r);
			--r->depth;
			if (FAILED(hr))
				break;
			continue;
		}
		if (!member && !property_element && !type->items) {
			const WCHAR *content = type_content(type);
			if (content)
				member = type_member(type, content, &owner);
		}
		IInspectable *value = NULL, *key = NULL;
		if (SUCCEEDED(hr = read_object(r, NULL, &value, &key)))
			hr = give(r, object, type, owner, member, value, key, &set);
		release(value);
		release(key);
		if (FAILED(hr))
			break;
	}
	if (SUCCEEDED(hr) && hr != S_OK)
		hr = E_INVALIDARG;
	if (SUCCEEDED(hr) && text.data) {
		collapse(text.data);
		if (!member && !property_element && !type->items) {
			const WCHAR *content = type_content(type);
			if (content)
				member = type_member(type, content, &owner);
		}
		if (text.data[0] && !member)
			hr = unknown_name("XAML text in an object with no content property:", type->name);
		else if (text.data[0]) {
			IInspectable *value = NULL;
			if (SUCCEEDED(hr = attribute_value(r, member, object, type, text.data, &value)))
				hr = give(r, object, type, owner, member, value, NULL, &set);
			release(value);
		}
	}
	FREE(text.data);
	return hr;
}

/* The types an element makes from the text it holds: x:String, x:Double, x:Int32 and x:Boolean of the XAML namespace, and the structures
 * and FontFamily of the presentation namespace. */
static const struct {
	BOOL directive;
	const WCHAR *name, *type;
} text_types[] = {{TRUE, L"String", L"String"}, {TRUE, L"Double", L"Double"}, {TRUE, L"Int32", L"Int32"}, {TRUE, L"Boolean", L"Boolean"},
	{FALSE, L"Color", L"Windows.UI.Color"}, {FALSE, L"Thickness", L"Windows.UI.Xaml.Thickness"},
	{FALSE, L"CornerRadius", L"Windows.UI.Xaml.CornerRadius"}, {FALSE, L"GridLength", L"Windows.UI.Xaml.GridLength"},
	{FALSE, L"FontWeight", L"Windows.UI.Text.FontWeight"}, {FALSE, L"FontFamily", L"Windows.UI.Xaml.Media.FontFamily"},
	{FALSE, L"Point", L"Windows.Foundation.Point"}, {FALSE, L"Size", L"Windows.Foundation.Size"}, {FALSE, L"Rect", L"Windows.Foundation.Rect"}};

static const WCHAR *text_type(const WCHAR *ns, const WCHAR *name)
{
	BOOL directive = !lstrcmpW(ns, directives);
	if (!directive && lstrcmpW(ns, presentation))
		return NULL;
	for (size_t index = 0; index < ARRAYSIZE(text_types); ++index)
		if (text_types[index].directive == directive && !lstrcmpW(name, text_types[index].name))
			return text_types[index].type;
	return NULL;
}

static HRESULT read_primitive(struct reader *r, const WCHAR *type, IInspectable **out)
{
	struct text text = {0};
	HRESULT hr = S_OK;
	XmlNodeType node;
	if (!IXmlReader_IsEmptyElement(r->xml))
		while ((hr = IXmlReader_Read(r->xml, &node)) == S_OK && node != XmlNodeType_EndElement) {
			const WCHAR *value;
			if (node == XmlNodeType_Comment || node == XmlNodeType_ProcessingInstruction)
				continue;
			if (node != XmlNodeType_Text && node != XmlNodeType_CDATA && node != XmlNodeType_Whitespace) {
				hr = E_INVALIDARG;
				break;
			}
			if (FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)))
				break;
			if (!append(&text, value, lstrlenW(value))) {
				hr = E_OUTOFMEMORY;
				break;
			}
		}
	if (SUCCEEDED(hr) && hr != S_OK)
		hr = E_INVALIDARG;
	if (SUCCEEDED(hr))
		hr = convert_text(type, text.data ? text.data : L"", out);
	FREE(text.data);
	return hr;
}

/* An object element: made (or the given root), its attributes set, its children read. key is its x:Key, or what stands for one. */
static HRESULT read_object(struct reader *r, IUnknown *given, IInspectable **out, IInspectable **key)
{
	const WCHAR *ns, *name;
	IUnknown *object = NULL;
	INT32 connection = -1;
	HSTRING key_text = NULL, name_text = NULL;
	*out = NULL;
	*key = NULL;
	if (r->depth >= DEPTH_LIMIT)
		return E_INVALIDARG;
	++r->depth;
	HRESULT hr = declare(r);
	if (SUCCEEDED(hr))
		hr = IXmlReader_GetNamespaceUri(r->xml, &ns, NULL);
	if (SUCCEEDED(hr))
		hr = IXmlReader_GetLocalName(r->xml, &name, NULL);
	if (FAILED(hr))
		goto done;
	const WCHAR *made_from_text = given ? NULL : text_type(ns, name);
	if (!given && !lstrcmpW(ns, directives) && !made_from_text) {
		hr = unknown_name("XAML directive element x:", name);
		goto done;
	}
	if (made_from_text) {
		/* Its x:Key is its only attribute. */
		hr = IXmlReader_MoveToFirstAttribute(r->xml);
		while (hr == S_OK) {
			const WCHAR *attribute_ns, *attribute, *value;
			if (FAILED(hr = IXmlReader_GetNamespaceUri(r->xml, &attribute_ns, NULL)) ||
				FAILED(hr = IXmlReader_GetLocalName(r->xml, &attribute, NULL)) || FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)))
				break;
			if (!lstrcmpW(attribute_ns, directives) && !lstrcmpW(attribute, L"Key") && !key_text)
				hr = WindowsCreateString(value, (UINT32)lstrlenW(value), &key_text);
			else if (lstrcmpW(attribute_ns, xmlns) && !ignored(r, attribute_ns))
				hr = unknown_name("XAML attribute of a directive element:", attribute);
			if (SUCCEEDED(hr))
				hr = IXmlReader_MoveToNextAttribute(r->xml);
		}
		IXmlReader_MoveToElement(r->xml);
		if (SUCCEEDED(hr))
			hr = read_primitive(r, made_from_text, out);
		if (SUCCEEDED(hr) && key_text)
			hr = box_string(key_text, key);
		goto done;
	}
	const struct xaml_class *type = markup_type(r, ns, name);
	if (!type) {
		hr = starts(ns, L"using:") ? unknown_name("XAML app type", name) : unknown_name("XAML type", name);
		goto done;
	}
	if (given) {
		/* The root is of the document's type. */
		hr = type->face ? given->lpVtbl->QueryInterface(given, type->face, (void **)&object) : E_NOINTERFACE;
		if (FAILED(hr))
			hr = E_INVALIDARG;
		/* A loaded component's root bounds the scope of the names in it (namescope.c). */
		struct element *element = SUCCEEDED(hr) ? element_from(object) : NULL;
		if (element)
			element->document_root = TRUE;
	} else if (!type->creatable)
		hr = unknown_name("XAML element of a type markup cannot make:", type->name);
	else {
		/* A class of this library is made through its own factory; any other through the system's. */
		HSTRING class_name = NULL;
		IActivationFactory *factory = NULL;
		hr = WindowsCreateString(type->name, (UINT32)lstrlenW(type->name), &class_name);
		if (SUCCEEDED(hr) && SUCCEEDED(own_factory(class_name, &factory))) {
			hr = factory->lpVtbl->ActivateInstance(factory, (IInspectable **)&object);
		} else if (SUCCEEDED(hr))
			hr = RoActivateInstance(class_name, (IInspectable **)&object);
		WindowsDeleteString(class_name);
	}
	if (FAILED(hr))
		goto done;
	struct frame frame = {object, type, r->top};
	r->top = &frame;
	/* Directives first, then the members, a setter's Value after its Property. */
	for (int pass = 0; pass < 3 && SUCCEEDED(hr); ++pass) {
		hr = IXmlReader_MoveToFirstAttribute(r->xml);
		while (hr == S_OK) {
			const WCHAR *attribute_ns, *attribute, *value;
			if (FAILED(hr = IXmlReader_GetNamespaceUri(r->xml, &attribute_ns, NULL)) ||
				FAILED(hr = IXmlReader_GetLocalName(r->xml, &attribute, NULL)) || FAILED(hr = IXmlReader_GetValue(r->xml, &value, NULL)))
				break;
			BOOL directive = !lstrcmpW(attribute_ns, directives);
			BOOL late = type_is(type, L"Windows.UI.Xaml.Setter") && !*attribute_ns && !lstrcmpW(attribute, L"Value");
			if (!lstrcmpW(attribute_ns, xmlns) || ignored(r, attribute_ns))
				;
			else if (pass == 0 && directive) {
				if (!lstrcmpW(attribute, L"Key"))
					hr = WindowsCreateString(value, (UINT32)lstrlenW(value), &key_text);
				else if (!lstrcmpW(attribute, L"Name")) {
					if (!*value || name_text)
						hr = E_INVALIDARG;
					else
						hr = WindowsCreateString(value, (UINT32)lstrlenW(value), &name_text);
				} else if (!lstrcmpW(attribute, L"ConnectionId")) {
					connection = 0;
					for (const WCHAR *at = value; SUCCEEDED(hr) && *at; ++at)
						if (*at < L'0' || *at > L'9' || connection > 100000000)
							hr = E_INVALIDARG;
						else
							connection = connection * 10 + (*at - L'0');
				} else if (!lstrcmpW(attribute, L"Uid"))
					trace("XAML", ": x:Uid is not looked up in the app's resources yet");
				else if ((given && (!lstrcmpW(attribute, L"Class") || !lstrcmpW(attribute, L"Subclass"))) || !lstrcmpW(attribute, L"FieldModifier"))
					;
				else
					hr = unknown_name("XAML directive x:", attribute);
			} else if (!directive && *attribute_ns && lstrcmpW(attribute_ns, presentation))
				hr = pass == 1 ? unknown_name("XAML attribute of the namespace", attribute_ns) : S_OK;
			else if (!directive && pass == (late ? 2 : 1)) {
				if (!lstrcmpW(attribute, L"Name") && name_text)
					hr = E_INVALIDARG;
				else
					hr = set_attribute(r, object, type, attribute, value);
				if (SUCCEEDED(hr) && !lstrcmpW(attribute, L"Name"))
					hr = WindowsCreateString(value, (UINT32)lstrlenW(value), &name_text);
			}
			if (SUCCEEDED(hr))
				hr = IXmlReader_MoveToNextAttribute(r->xml);
		}
		if (SUCCEEDED(hr))
			hr = S_OK;
		if (pass == 0 && SUCCEEDED(hr) && name_text) {
			/* x:Name names the object through its Name, where it has one. */
			const struct xaml_class *owner;
			const struct xaml_member *member = type_member(type, L"Name", &owner);
			IInspectable *boxed = NULL;
			if (member && !lstrcmpW(member->type, L"String") && SUCCEEDED(hr = box_string(name_text, &boxed)))
				hr = set_member(object, owner, member, boxed);
			release(boxed);
		}
	}
	IXmlReader_MoveToElement(r->xml);
	if (SUCCEEDED(hr) && connection >= 0 && r->connector)
		hr = ((HRESULT (WINAPI *)(void *, INT32, IInspectable *))method(r->connector, IComponentConnector_Connect))(r->connector, connection,
			(IInspectable *)object);
	if (SUCCEEDED(hr) && type_is(type, L"Windows.UI.Xaml.FrameworkTemplate")) {
		/* A template keeps its content to make each time it is loaded. */
		struct text content = {0};
		XmlNodeType node;
		if (!IXmlReader_IsEmptyElement(r->xml))
			while ((hr = IXmlReader_Read(r->xml, &node)) == S_OK && node != XmlNodeType_EndElement) {
				if (trivia(node))
					continue;
				if (node != XmlNodeType_Element || content.data) {
					hr = node == XmlNodeType_Element ? missing("XAML template with more than one root") : E_INVALIDARG;
					break;
				}
				++r->depth;
				hr = declare(r);
				if (SUCCEEDED(hr))
					hr = record(r, &content);
				undeclare(r);
				--r->depth;
				if (FAILED(hr))
					break;
			}
		if (SUCCEEDED(hr) && hr != S_OK)
			hr = E_INVALIDARG;
		if (SUCCEEDED(hr) && content.data)
			hr = template_keep(object, content.data, r->document);
		FREE(content.data);
	} else if (SUCCEEDED(hr) && !IXmlReader_IsEmptyElement(r->xml))
		hr = read_children(r, object, type, NULL, NULL, FALSE);
	r->top = frame.up;
	if (SUCCEEDED(hr)) {
		if (key_text || name_text)
			hr = box_string(key_text ? key_text : name_text, key);
		else if (type_is(type, L"Windows.UI.Xaml.Style")) {
			const struct xaml_class *owner;
			const struct xaml_member *member = type_member(type, L"TargetType", &owner);
			hr = member ? get_member(object, owner, member, key) : E_UNEXPECTED;
		}
	}
	if (SUCCEEDED(hr))
		hr = object->lpVtbl->QueryInterface(object, &iid_inspectable, (void **)out);
done:
	if (FAILED(hr))
		failed_in(r, hr);
	release(object);
	WindowsDeleteString(key_text);
	WindowsDeleteString(name_text);
	if (FAILED(hr)) {
		release(*key);
		*key = NULL;
	}
	undeclare(r);
	--r->depth;
	return hr;
}

static HRESULT read_document(IStream *stream, HSTRING document, IUnknown *root, IInspectable **out)
{
	struct reader r = {0};
	IInspectable *made = NULL, *key = NULL;
	BOOL seen = FALSE;
	HRESULT hr = CreateXmlReader(&IID_IXmlReader, (void **)&r.xml, NULL);
	r.document = document;
	if (SUCCEEDED(hr))
		hr = IXmlReader_SetInput(r.xml, (IUnknown *)stream);
	if (root)
		root->lpVtbl->QueryInterface(root, &iid_IComponentConnector, (void **)&r.connector);
	while (hr == S_OK) {
		XmlNodeType type;
		hr = IXmlReader_Read(r.xml, &type);
		if (hr != S_OK)
			break;
		if (trivia(type) || type == XmlNodeType_XmlDeclaration)
			continue;
		if (seen || type != XmlNodeType_Element) {
			hr = E_INVALIDARG;
			break;
		}
		seen = TRUE;
		hr = read_object(&r, root, &made, &key);
		release(key);
		key = NULL;
	}
	if (hr == S_FALSE)
		hr = seen ? S_OK : E_INVALIDARG;
	if (SUCCEEDED(hr) && out)
		*out = made;
	else
		release(made);
	for (UINT32 index = 0; index < r.ignorable; ++index)
		FREE(r.ignored[index]);
	while (r.bound)
		FREE(r.bindings[--r.bound].uri);
	release(r.connector);
	release(r.xml);
	return hr;
}

HRESULT markup_load(IInspectable *component, IInspectable *locator)
{
	if (!component || !locator)
		return E_INVALIDARG;
	struct dependency_object *dependency = NULL;
	IUnknown *face = NULL;
	if (SUCCEEDED(component->lpVtbl->QueryInterface(component, &iid_dependency_object, (void **)&face))) {
		dependency = (struct dependency_object *)owner(face);
		release(face);
		if (dependency->thread != GetCurrentThreadId())
			return RPC_E_WRONG_THREAD;
	}
	HSTRING address = NULL;
	IStream *stream = NULL;
	HRESULT hr = uri_text((IUnknown *)locator, &address);
	UINT32 length = 0;
	const WCHAR *text = WindowsGetStringRawBuffer(address, &length);
	if (SUCCEEDED(hr))
		hr = component_stream(text, length, &stream);
	if (SUCCEEDED(hr))
		hr = read_document(stream, address, (IUnknown *)component, NULL);
	release(stream);
	WindowsDeleteString(address);
	return hr;
}

HRESULT markup_read_bytes(const BYTE *bytes, UINT32 size, const WCHAR *document, IUnknown *root)
{
	HSTRING address = NULL;
	IStream *stream = SHCreateMemStream(bytes, size);
	if (!stream)
		return E_OUTOFMEMORY;
	HRESULT hr = WindowsCreateString(document, (UINT32)lstrlenW(document), &address);
	if (SUCCEEDED(hr))
		hr = read_document(stream, address, root, NULL);
	WindowsDeleteString(address);
	release(stream);
	return hr;
}

HRESULT markup_read_text(const WCHAR *content, HSTRING document, IInspectable **out)
{
	*out = NULL;
	int size = WideCharToMultiByte(CP_UTF8, 0, content, -1, NULL, 0, NULL, NULL);
	char *bytes = size > 0 ? ALLOC(size) : NULL;
	if (!bytes)
		return E_OUTOFMEMORY;
	WideCharToMultiByte(CP_UTF8, 0, content, -1, bytes, size, NULL, NULL);
	IStream *stream = SHCreateMemStream((const BYTE *)bytes, (UINT)(size - 1));
	FREE(bytes);
	if (!stream)
		return E_OUTOFMEMORY;
	HRESULT hr = read_document(stream, document, NULL, out);
	release(stream);
	return hr;
}
