// Controls of Windows 8 XAML as an app uses them, in C, from its OnLaunched on the UI thread: a Page made alone, which is a UserControl
// and a Control but no ContentControl, with Control's documented defaults; a page's Content making an element its child, refusing an
// element that already has a parent and anything that is not an element, and letting its old content go; a ContentControl the app
// composes, whose OnContentChanged override hears of each change and whose element content becomes its child; IsEnabledChanged raised
// once for a change; Focus refusing Unfocused and answering false for a control that is not a tab stop; no template applied; FontSize,
// DataContext and FlowDirection inherited through a grid until a control has its own; TextBox and PasswordBox with their documented
// defaults and TextBox's selection; a Button that is a ButtonBase and a ContentControl, keeping its Click handlers. The exit code names
// the first check that failed.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__declspec(dllimport) HRESULT WINAPI RoInitialize(int type);
__declspec(dllimport) HRESULT WINAPI RoGetActivationFactory(void *name, const GUID *iid, void **factory);
__declspec(dllimport) HRESULT WINAPI RoActivateInstance(void *name, void **instance);
__declspec(dllimport) HRESULT WINAPI WindowsCreateString(const WCHAR *text, UINT32 length, void **string);
__declspec(dllimport) HRESULT WINAPI WindowsDeleteString(void *string);
__declspec(dllimport) const WCHAR *WINAPI WindowsGetStringRawBuffer(void *string, UINT32 *length);

typedef struct {
	void **table;
} object;

#define METHOD(self, index, type) ((type)((object *)(self))->table[index])

typedef ULONG (WINAPI *release_method)(object *);
typedef HRESULT (WINAPI *query_method)(object *, const GUID *, void **);
typedef HRESULT (WINAPI *object_method)(object *, object **);
typedef HRESULT (WINAPI *put_method)(object *, object *);
typedef HRESULT (WINAPI *plain_method)(object *);
typedef HRESULT (WINAPI *double_method)(object *, double *);
typedef HRESULT (WINAPI *number_method)(object *, INT32 *);
typedef HRESULT (WINAPI *flag_method)(object *, BYTE *);
typedef HRESULT (WINAPI *set_flag_method)(object *, BYTE);
typedef HRESULT (WINAPI *event_method)(object *, object *, INT64 *);
typedef HRESULT (WINAPI *get_value_method)(object *, object *, object **);
typedef HRESULT (WINAPI *create_method)(object *, object *, object **, object **);

struct thickness {
	double left, top, right, bottom;
};

static const GUID unknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID inspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const GUID application_statics = {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}};
static const GUID application_factory = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID application_overrides = {0x25f99ff7, 0x9347, 0x459a, {0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f}};
static const GUID dependency_object = {0x5c526665, 0xf60e, 0x4912, {0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d}};
static const GUID dependency_object_factory = {0x9a03af92, 0x7d8a, 0x4937, {0x88, 0x4f, 0xec, 0xf3, 0x4f, 0xe0, 0x2a, 0xcb}};
static const GUID ui_element = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
static const GUID framework_element = {0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};
static const GUID panel_iid = {0xa50a4bbd, 0x8361, 0x469c, {0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf}};
static const GUID element_vector = {0xb4c1e3ac, 0x8768, 0x5b9d, {0xa6, 0x61, 0xf6, 0x33, 0x30, 0xb8, 0x50, 0x7b}};
static const GUID control = {0xa8912263, 0x2951, 0x4f58, {0xa9, 0xc5, 0x5a, 0x13, 0x4e, 0xaa, 0x7f, 0x07}};
static const GUID control_protected = {0x1791587a, 0x2a7c, 0x4981, {0xa2, 0xd8, 0xab, 0x99, 0xff, 0xfc, 0x65, 0xb9}};
static const GUID control_statics = {0x473b305b, 0x877d, 0x4c35, {0x8f, 0xca, 0x46, 0xa0, 0x5f, 0x96, 0x60, 0x7a}};
static const GUID content_control = {0xa26dd1dc, 0xcd44, 0x435c, {0xbe, 0x94, 0x01, 0xd6, 0x24, 0x1c, 0x23, 0x1c}};
static const GUID content_overrides = {0x5f4c0b10, 0xe38e, 0x4b5d, {0xbe, 0x1a, 0x5e, 0xd0, 0x42, 0x46, 0xa6, 0x35}};
static const GUID content_factory = {0xab017b19, 0x196e, 0x4ed5, {0xa2, 0x7f, 0x55, 0xc5, 0x8f, 0xb1, 0x67, 0x3f}};
static const GUID user_control = {0xa7a69ec9, 0xea35, 0x4679, {0xbf, 0x29, 0xf4, 0xf0, 0x92, 0x86, 0xd3, 0x14}};
static const GUID page = {0xc4b27075, 0xe641, 0x453e, {0x82, 0x4d, 0x01, 0x2f, 0xc7, 0xcf, 0x95, 0xcf}};
static const GUID changed_arguments = {0x81212c2b, 0x24d0, 0x4957, {0xab, 0xc3, 0x22, 0x44, 0x70, 0xa9, 0x3a, 0x4e}};
static const GUID property_value = {0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};
static const GUID property_value_statics = {0x629bdbc8, 0xd932, 0x4ff4, {0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58}};

#define FOCUS_UNFOCUSED 0
#define FOCUS_PROGRAMMATIC 3

static int failed, enabled_changes, content_changes;
static object *statics, *last_old_content, *last_new_content, *enabled_sender;
static BYTE enabled_old = 2, enabled_new = 2;

static void fail(int code)
{
	if (!failed)
		failed = code;
}

static void *string(const WCHAR *text)
{
	void *made = NULL;
	WindowsCreateString(text, (UINT32)lstrlenW(text), &made);
	return made;
}

static object *class_statics(const WCHAR *name, const GUID *iid)
{
	void *class_name = string(name);
	object *found = NULL;
	HRESULT result = RoGetActivationFactory(class_name, iid, (void **)&found);
	WindowsDeleteString(class_name);
	return SUCCEEDED(result) ? found : NULL;
}

static object *as(object *any, const GUID *iid)
{
	object *found = NULL;
	if (!any || METHOD(any, 0, query_method)(any, iid, (void **)&found) != S_OK)
		return NULL;
	METHOD(found, 2, release_method)(found);
	return found;
}

static object *activate(const WCHAR *name)
{
	void *class_name = string(name);
	object *made = NULL;
	RoActivateInstance(class_name, (void **)&made);
	WindowsDeleteString(class_name);
	return made;
}

static BOOL same(const GUID *left, const GUID *right) { return !memcmp(left, right, sizeof *left); }

static object *parent_of(object *element)
{
	object *framework = as(element, &framework_element), *parent = (object *)1;
	if (!framework || METHOD(framework, 40, object_method)(framework, &parent) != S_OK)
		return (object *)1;
	return parent ? as(parent, &unknown) : NULL;
}

static BYTE unbox_flag(object *boxed)
{
	object *value = as(boxed, &property_value);
	BYTE flag = 2;
	if (value)
		METHOD(value, 18, flag_method)(value, &flag);
	return flag;
}

struct delegate {
	void **table;
	LONG refs;
};

static HRESULT WINAPI delegate_query(struct delegate *self, const GUID *iid, void **out)
{
	*out = self;
	InterlockedIncrement(&self->refs);
	return S_OK;
}

static ULONG WINAPI delegate_add(struct delegate *self) { return (ULONG)InterlockedIncrement(&self->refs); }
static ULONG WINAPI delegate_release(struct delegate *self) { return (ULONG)InterlockedDecrement(&self->refs); }

/* IsEnabledChanged: the control, and the arguments of the change. */
static HRESULT WINAPI on_enabled_changed(struct delegate *self, object *sender, object *arguments)
{
	object *checked = as(arguments, &changed_arguments), *old_value = NULL, *new_value = NULL;
	++enabled_changes;
	enabled_sender = as(sender, &unknown);
	if (!checked || METHOD(checked, 7, object_method)(checked, &old_value) != S_OK ||
		METHOD(checked, 8, object_method)(checked, &new_value) != S_OK)
		fail(90);
	enabled_old = unbox_flag(old_value);
	enabled_new = unbox_flag(new_value);
	return S_OK;
}

static void *enabled_table[] = {delegate_query, delegate_add, delegate_release, on_enabled_changed};
static struct delegate enabled_handler = {enabled_table, 1};

/* A content control the app composes, which overrides OnContentChanged and passes everything else to the inner object. */
struct composed {
	void **table;
	void **overrides_table;
	LONG refs;
	object *inner;
};

static struct composed composed;

static HRESULT WINAPI composed_query(object *self, const GUID *iid, void **out)
{
	if (same(iid, &unknown) || same(iid, &inspectable))
		*out = &composed.table;
	else if (same(iid, &content_overrides))
		*out = &composed.overrides_table;
	else
		return METHOD(composed.inner, 0, query_method)(composed.inner, iid, out);
	InterlockedIncrement(&composed.refs);
	return S_OK;
}

static ULONG WINAPI composed_add(object *self) { return (ULONG)InterlockedIncrement(&composed.refs); }
static ULONG WINAPI composed_release(object *self) { return (ULONG)InterlockedDecrement(&composed.refs); }
static HRESULT WINAPI no_iids(object *self, ULONG *count, GUID **iids)
{
	*count = 0;
	*iids = NULL;
	return S_OK;
}
static HRESULT WINAPI no_name(object *self, void **name)
{
	*name = NULL;
	return S_OK;
}
static HRESULT WINAPI base_trust(object *self, int *level)
{
	*level = 0;
	return S_OK;
}

static HRESULT WINAPI on_content_changed(object *self, object *old_value, object *new_value)
{
	++content_changes;
	last_old_content = old_value;
	last_new_content = new_value;
	return S_OK;
}

static HRESULT WINAPI content_override_ignored(object *self, object *old_value, object *new_value) { return S_OK; }

static void *composed_table[] = {composed_query, composed_add, composed_release, no_iids, no_name, base_trust};
static void *composed_overrides_table[] = {composed_query, composed_add, composed_release, no_iids, no_name, base_trust, on_content_changed,
	content_override_ignored, content_override_ignored};

static void check_page(void)
{
	object *made = activate(L"Windows.UI.Xaml.Controls.Page"), *the_page = as(made, &page), *user = as(made, &user_control);
	object *the_control = as(made, &control), *frame = (object *)1;
	double size = 0;
	BYTE flag = 0;
	INT32 number = -1;
	UINT16 weight = 0;
	struct thickness padding = {9, 9, 9, 9};
	if (!the_page || !user || !the_control || !as(made, &framework_element) || as(made, &content_control)) {
		fail(20);
		return;
	}
	if (METHOD(the_control, 6, double_method)(the_control, &size) != S_OK || size != 11 ||
		METHOD(the_control, 10, HRESULT (WINAPI *)(object *, UINT16 *))(the_control, &weight) != S_OK || weight != 400 ||
		METHOD(the_control, 20, flag_method)(the_control, &flag) != S_OK || !flag || METHOD(the_control, 22, flag_method)(the_control, &flag) !=
		S_OK || !flag || METHOD(the_control, 24, number_method)(the_control, &number) != S_OK || number != 0x7fffffff)
		fail(21);
	if (METHOD(the_control, 32, number_method)(the_control, &number) != S_OK || number != 1 ||
		METHOD(the_control, 30, HRESULT (WINAPI *)(object *, struct thickness *))(the_control, &padding) != S_OK || padding.left ||
		padding.bottom || METHOD(the_control, 42, number_method)(the_control, &number) != S_OK || number != 0)
		fail(22);
	if (METHOD(the_page, 6, object_method)(the_page, &frame) != S_OK || frame ||
		METHOD(the_page, 7, number_method)(the_page, &number) != S_OK || number != 0)
		fail(23);
	/* A FontSize read through FontSizeProperty is the method's. */
	object *properties = class_statics(L"Windows.UI.Xaml.Controls.Control", &control_statics), *font_size = NULL, *value = NULL;
	if (!properties || METHOD(properties, 6, object_method)(properties, &font_size) != S_OK ||
		METHOD(as(made, &dependency_object), 6, get_value_method)(as(made, &dependency_object), font_size, &value) != S_OK ||
		METHOD(as(value, &property_value), 16, double_method)(as(value, &property_value), &size) != S_OK || size != 11)
		fail(24);
	/* The page's content is its child; an element that has a parent, or no element at all, is refused. */
	object *grid = activate(L"Windows.UI.Xaml.Controls.Grid"), *other = activate(L"Windows.UI.Xaml.Controls.Grid");
	object *holder = activate(L"Windows.UI.Xaml.Controls.UserControl"), *content = NULL;
	if (METHOD(user, 7, put_method)(user, as(grid, &ui_element)) != S_OK || parent_of(grid) != as(made, &unknown) ||
		METHOD(user, 6, object_method)(user, &content) != S_OK || as(content, &unknown) != as(grid, &unknown))
		fail(25);
	if (METHOD(as(holder, &user_control), 7, put_method)(as(holder, &user_control), as(grid, &ui_element)) != E_INVALIDARG ||
		parent_of(grid) != as(made, &unknown))
		fail(26);
	object *factory = class_statics(L"Windows.UI.Xaml.DependencyObject", &dependency_object_factory), *inner = NULL, *plain = NULL;
	if (!factory || METHOD(factory, 6, create_method)(factory, NULL, &inner, &plain) != S_OK ||
		METHOD(user, 7, put_method)(user, plain) != E_INVALIDARG)
		fail(27);
	if (METHOD(user, 7, put_method)(user, as(other, &ui_element)) != S_OK || parent_of(grid) || parent_of(other) != as(made, &unknown) ||
		METHOD(user, 7, put_method)(user, NULL) != S_OK || parent_of(other))
		fail(28);
	/* IsEnabledChanged is raised once for a change, with the old and the new value. */
	INT64 token;
	if (METHOD(the_control, 43, event_method)(the_control, (object *)&enabled_handler, &token) != S_OK ||
		METHOD(the_control, 23, set_flag_method)(the_control, FALSE) != S_OK || enabled_changes != 1 || enabled_old != 1 || enabled_new != 0 ||
		enabled_sender != as(made, &unknown) || METHOD(the_control, 23, set_flag_method)(the_control, FALSE) != S_OK || enabled_changes != 1)
		fail(29);
	/* Focus refuses Unfocused, and a control that is not a tab stop takes no focus. */
	BYTE focused = 1;
	if (METHOD(the_control, 46, HRESULT (WINAPI *)(object *, INT32, BYTE *))(the_control, FOCUS_UNFOCUSED, &focused) != E_INVALIDARG ||
		METHOD(the_control, 21, set_flag_method)(the_control, FALSE) != S_OK ||
		METHOD(the_control, 46, HRESULT (WINAPI *)(object *, INT32, BYTE *))(the_control, FOCUS_PROGRAMMATIC, &focused) != S_OK || focused)
		fail(30);
	/* No template is applied, and it has no parts. */
	BYTE built = 1;
	object *part = (object *)1, *protected_face = as(made, &control_protected);
	if (METHOD(the_control, 45, flag_method)(the_control, &built) != S_OK || built || !protected_face ||
		METHOD(protected_face, 8, HRESULT (WINAPI *)(object *, void *, object **))(protected_face, string(L"PART_Root"), &part) != S_OK || part)
		fail(31);
}

static double font_size_of(object *element)
{
	object *the_control = as(element, &control);
	double size = -1;
	if (!the_control || METHOD(the_control, 6, double_method)(the_control, &size) != S_OK)
		return -1;
	return size;
}

/* Inherited values: a content control in a grid in a page takes the page's FontSize, DataContext and FlowDirection through the grid,
 * which is no control, until it has its own; out of the tree it has the defaults again. */
static void check_inheritance(void)
{
	object *made = activate(L"Windows.UI.Xaml.Controls.Page"), *grid = activate(L"Windows.UI.Xaml.Controls.Grid");
	object *holder = activate(L"Windows.UI.Xaml.Controls.ContentControl"), *context = activate(L"Windows.UI.Xaml.Controls.Grid");
	object *the_page = as(made, &control), *user = as(made, &user_control), *framework = as(made, &framework_element);
	object *inner = as(holder, &framework_element), *dependency = as(holder, &dependency_object), *panel_face = as(grid, &panel_iid);
	object *children = NULL, *properties = class_statics(L"Windows.UI.Xaml.Controls.Control", &control_statics), *font_size = NULL;
	object *local = NULL, *found = NULL;
	INT32 flow = -1;
	if (!the_page || !user || !framework || !inner || !dependency || !panel_face || !properties ||
		METHOD(properties, 6, object_method)(properties, &font_size) != S_OK) {
		fail(60);
		return;
	}
	if (METHOD(user, 7, put_method)(user, as(grid, &ui_element)) != S_OK || METHOD(panel_face, 6, object_method)(panel_face, &children) != S_OK ||
		METHOD(as(children, &element_vector), 13, put_method)(as(children, &element_vector), as(holder, &ui_element)) != S_OK)
		fail(61);
	if (METHOD(the_page, 7, HRESULT (WINAPI *)(object *, double))(the_page, 20) != S_OK || font_size_of(holder) != 20 ||
		METHOD(dependency, 9, get_value_method)(dependency, font_size, &local) != S_OK || !local || as(local, &property_value))
		fail(62);
	/* Its own value wins, and clearing it inherits again. */
	if (METHOD(as(holder, &control), 7, HRESULT (WINAPI *)(object *, double))(as(holder, &control), 30) != S_OK || font_size_of(holder) != 30 ||
		METHOD(dependency, 8, put_method)(dependency, font_size) != S_OK || font_size_of(holder) != 20)
		fail(63);
	if (METHOD(framework, 37, put_method)(framework, context) != S_OK || METHOD(inner, 36, object_method)(inner, &found) != S_OK ||
		as(found, &unknown) != as(context, &unknown) || METHOD(framework, 42, HRESULT (WINAPI *)(object *, INT32))(framework, 1) != S_OK ||
		METHOD(inner, 41, number_method)(inner, &flow) != S_OK || flow != 1)
		fail(64);
	/* Out of the tree, the defaults. */
	if (METHOD(as(children, &element_vector), 15, plain_method)(as(children, &element_vector)) != S_OK || font_size_of(holder) != 11 ||
		METHOD(inner, 36, object_method)(inner, &found) != S_OK || found || METHOD(inner, 41, number_method)(inner, &flow) != S_OK || flow)
		fail(65);
}

static void check_content_control(void)
{
	object *factory = class_statics(L"Windows.UI.Xaml.Controls.ContentControl", &content_factory), *instance = NULL;
	object *grid = activate(L"Windows.UI.Xaml.Controls.Grid"), *values = class_statics(L"Windows.Foundation.PropertyValue",
		&property_value_statics), *text = NULL, *content = NULL;
	composed.table = composed_table;
	composed.overrides_table = composed_overrides_table;
	composed.refs = 1;
	if (!factory || METHOD(factory, 6, create_method)(factory, (object *)&composed, &composed.inner, &instance) != S_OK || !composed.inner ||
		as(instance, &unknown) != (object *)&composed.table) {
		fail(40);
		return;
	}
	/* Content may be any object; the override hears of each change, through the app's object. */
	METHOD(values, 18, HRESULT (WINAPI *)(object *, void *, object **))(values, string(L"Play"), &text);
	if (METHOD(instance, 7, put_method)(instance, text) != S_OK || content_changes != 1 || last_old_content ||
		last_new_content != text || METHOD(instance, 6, object_method)(instance, &content) != S_OK || content != text)
		fail(41);
	/* An element as content becomes the control's child, and the string before it is the old value. */
	if (METHOD(instance, 7, put_method)(instance, (object *)as(grid, &ui_element)) != S_OK || content_changes != 2 ||
		last_old_content != text || parent_of(grid) != (object *)&composed.table)
		fail(42);
}

/* The app, which only overrides OnLaunched. */
struct app {
	void **table;
	void **overrides_table;
	LONG refs;
	object *inner;
};

static struct app the_app;
static int launched;

static const GUID text_box_iid = {0xe48f5a8b, 0x1dff, 0x4352, {0xa1, 0xf4, 0xe5, 0x16, 0x51, 0x4e, 0xc8, 0x82}};
static const GUID password_box_iid = {0x02b9aa11, 0x0b47, 0x4e7d, {0xad, 0x91, 0x3a, 0x41, 0x68, 0xed, 0x23, 0x0d}};
static const GUID button_base_iid = {0xfa002c1a, 0x494e, 0x46cf, {0x91, 0xd4, 0xe1, 0x4a, 0x8d, 0x79, 0x86, 0x74}};
static const GUID button_iid = {0x280335ae, 0x5570, 0x46c7, {0x8e, 0x0b, 0x60, 0x2b, 0xe7, 0x12, 0x29, 0xa2}};
static const GUID content_control_iid = {0xa26dd1dc, 0xcd44, 0x435c, {0xbe, 0x94, 0x01, 0xd6, 0x24, 0x1c, 0x23, 0x1c}};

typedef HRESULT (WINAPI *text_method)(object *, void **);
typedef HRESULT (WINAPI *set_text_method)(object *, void *);
typedef HRESULT (WINAPI *set_number_method)(object *, INT32);
typedef HRESULT (WINAPI *select_method)(object *, INT32, INT32);

static BOOL text_is(object *self, int slot, const WCHAR *expected)
{
	void *text = NULL;
	if (METHOD(self, slot, text_method)(self, &text) != S_OK)
		return FALSE;
	const WCHAR *raw = WindowsGetStringRawBuffer(text, NULL);
	BOOL same_text = !lstrcmpW(raw ? raw : L"", expected);
	WindowsDeleteString(text);
	return same_text;
}

static BOOL number_is(object *self, int slot, INT32 expected)
{
	INT32 value = -12345;
	return METHOD(self, slot, number_method)(self, &value) == S_OK && value == expected;
}

static BOOL flag_is(object *self, int slot, BYTE expected)
{
	BYTE value = 2;
	return METHOD(self, slot, flag_method)(self, &value) == S_OK && value == expected;
}

static BOOL set_text(object *self, int slot, const WCHAR *text)
{
	void *string_value = string(text);
	HRESULT result = METHOD(self, slot, set_text_method)(self, string_value);
	WindowsDeleteString(string_value);
	return result == S_OK;
}

/* TextBox's documented defaults, and its selection over its text. */
static void check_text_box(void)
{
	object *box = as(activate(L"Windows.UI.Xaml.Controls.TextBox"), &text_box_iid);
	if (!box || !as(box, &control)) {
		fail(60);
		return;
	}
	/* Text "", MaxLength 0, IsReadOnly false, TextWrapping NoWrap (1), IsSpellCheckEnabled true. */
	if (!text_is(box, 6, L"") || !number_is(box, 14, 0) || !flag_is(box, 16, 0) || !number_is(box, 22, 1) || !flag_is(box, 24, 1))
		fail(61);
	if (!set_text(box, 7, L"hello world") || METHOD(box, 36, select_method)(box, 6, 5) != S_OK || !text_is(box, 8, L"world") ||
		!number_is(box, 12, 6) || !number_is(box, 10, 5))
		fail(62);
	/* SelectedText replaces the selection and leaves the caret after it. */
	if (!set_text(box, 9, L"there") || !text_is(box, 6, L"hello there") || !number_is(box, 12, 11) || !number_is(box, 10, 0))
		fail(63);
	/* A selection past the text stays within it, and a negative one is refused. */
	if (METHOD(box, 36, select_method)(box, 8, 50) != S_OK || !number_is(box, 12, 8) || !number_is(box, 10, 3) ||
		METHOD(box, 36, select_method)(box, -1, 2) != E_INVALIDARG || METHOD(box, 13, set_number_method)(box, -3) != E_INVALIDARG)
		fail(64);
	if (!set_text(box, 7, L"hi") || !number_is(box, 12, 2) || !number_is(box, 10, 0) || METHOD(box, 37, plain_method)(box) != S_OK ||
		!number_is(box, 12, 0) || !number_is(box, 10, 2) || !text_is(box, 8, L"hi"))
		fail(65);
}

/* PasswordBox's documented defaults. */
static void check_password_box(void)
{
	object *box = as(activate(L"Windows.UI.Xaml.Controls.PasswordBox"), &password_box_iid);
	if (!box) {
		fail(66);
		return;
	}
	if (!text_is(box, 6, L"") || !text_is(box, 8, L"\x25cf") || !flag_is(box, 10, 0) || !number_is(box, 12, 0) ||
		!set_text(box, 7, L"secret") || !text_is(box, 6, L"secret") || METHOD(box, 18, plain_method)(box) != S_OK)
		fail(67);
}

static HRESULT WINAPI on_click(struct delegate *self, object *sender, object *arguments) { return S_OK; }
static void *click_table[] = {delegate_query, delegate_add, delegate_release, on_click};
static struct delegate click_handler = {click_table, 1};

/* A Button is a ButtonBase and a ContentControl with ButtonBase's documented defaults, and keeps its Click handlers. */
static void check_button(void)
{
	object *button = activate(L"Windows.UI.Xaml.Controls.Button"), *base = as(button, &button_base_iid), *command = (object *)1;
	INT64 token = 0;
	if (!button || !as(button, &button_iid) || !base || !as(button, &content_control_iid)) {
		fail(68);
		return;
	}
	/* ClickMode Release (0), IsPointerOver and IsPressed false, no Command. */
	if (!number_is(base, 6, 0) || !flag_is(base, 8, 0) || !flag_is(base, 9, 0) || METHOD(base, 10, object_method)(base, &command) != S_OK ||
		command)
		fail(69);
	if (METHOD(base, 14, event_method)(base, (object *)&click_handler, &token) != S_OK || click_handler.refs != 2 ||
		METHOD(base, 15, HRESULT (WINAPI *)(object *, INT64))(base, token) != S_OK || click_handler.refs != 1)
		fail(70);
}

static HRESULT WINAPI app_query(object *self, const GUID *iid, void **out)
{
	if (same(iid, &unknown) || same(iid, &inspectable))
		*out = &the_app.table;
	else if (same(iid, &application_overrides))
		*out = &the_app.overrides_table;
	else
		return METHOD(the_app.inner, 0, query_method)(the_app.inner, iid, out);
	InterlockedIncrement(&the_app.refs);
	return S_OK;
}

static ULONG WINAPI app_add(object *self) { return (ULONG)InterlockedIncrement(&the_app.refs); }
static ULONG WINAPI app_release(object *self) { return (ULONG)InterlockedDecrement(&the_app.refs); }
static HRESULT WINAPI override_ignored(object *self, object *arguments) { return S_OK; }

static HRESULT WINAPI on_launched(object *self, object *arguments)
{
	object *app = NULL;
	++launched;
	check_page();
	check_content_control();
	check_inheritance();
	check_text_box();
	check_password_box();
	check_button();
	if (METHOD(statics, 6, object_method)(statics, &app) == S_OK && app)
		METHOD(app, 17, plain_method)(app);
	return S_OK;
}

static void *app_table[] = {app_query, app_add, app_release, no_iids, no_name, base_trust};
static void *overrides_table[] = {app_query, app_add, app_release, no_iids, no_name, base_trust, override_ignored, on_launched,
	override_ignored, override_ignored, override_ignored, override_ignored, override_ignored, override_ignored, override_ignored};

static HRESULT WINAPI on_initialize(struct delegate *self, object *parameters)
{
	object *factory = class_statics(L"Windows.UI.Xaml.Application", &application_factory), *instance = NULL;
	the_app.table = app_table;
	the_app.overrides_table = overrides_table;
	the_app.refs = 1;
	if (!factory || METHOD(factory, 6, create_method)(factory, (object *)&the_app, &the_app.inner, &instance) != S_OK)
		fail(10);
	return S_OK;
}

static void *initialize_table[] = {delegate_query, delegate_add, delegate_release, on_initialize};
static struct delegate initialize_handler = {initialize_table, 1};

int raven_entry(void)
{
	if (FAILED(RoInitialize(0)))
		return 1;
	if (!(statics = class_statics(L"Windows.UI.Xaml.Application", &application_statics)))
		return 2;
	if (METHOD(statics, 7, put_method)(statics, (object *)&initialize_handler) != S_OK)
		return 3;
	if (failed)
		return failed;
	return launched == 1 ? 0 : 4;
}
