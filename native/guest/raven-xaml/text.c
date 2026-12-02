/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Controls.TextBox and PasswordBox, as their documentation describes them.
 *
 * - Their dependency properties are generated (xaml_served.h), with the defaults their documentation states (served.txt).
 * - TextBox keeps a selection: SelectionStart and SelectionLength, which Select and SelectAll set too, and SelectedText, the text they
 *   cover; setting SelectedText replaces that text and leaves no selection after the new text. A negative start or length is refused
 *   (E_INVALIDARG); a selection is kept within the text, as the text shrinks too. When nothing is selected, SelectionStart is the
 *   position of the caret, as SelectionStart's documentation says.
 * - The handlers of TextChanged, SelectionChanged, PasswordChanged and ContextMenuOpening are kept. They are not raised yet: the
 *   documentation does not say when a change made in code raises them, and nothing types into these controls before input exists.
 * - TextBox may be composed; PasswordBox is sealed. Neither is drawn yet. */
#include "xaml.h"
#include "xaml_tables.h"
#include "xaml_served.h"

#define TEXT_IIDS {&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI}, {&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, \
	{&iid_IFrameworkElement, FACE_FRAMEWORK}, {&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {&iid_IControl, FACE_CONTROL}, \
	{&iid_IControlOverrides, FACE_CONTROL_OVERRIDES}, {&iid_IControlProtected, FACE_CONTROL_PROTECTED}

struct text_box {
	struct control base;
	struct handlers text_changed, selection_changed, menu_opening;
	INT32 start, length;
};

struct password_box {
	struct control base;
	struct handlers password_changed, menu_opening;
};

static const void **text_box_table, **password_box_table;

static struct text_box *text_box_of(void *iface) { return (struct text_box *)owner(iface); }
static struct password_box *password_box_of(void *iface) { return (struct password_box *)owner(iface); }

/* TextBox's text and its length. */
static HRESULT text_of(void *iface, HSTRING *text, INT32 *length)
{
	HRESULT result = value_get_text(iface, TextBox_property[TextBox_Text], text);
	UINT32 count = 0;
	if (SUCCEEDED(result))
		WindowsGetStringRawBuffer(*text, &count);
	*length = (INT32)count;
	return result;
}

/* The selection, kept within a text of that length. */
static void clamp(struct text_box *self, INT32 length)
{
	if (self->start > length)
		self->start = length;
	if (self->length > length - self->start)
		self->length = length - self->start;
}

static HRESULT WINAPI get_start(void *iface, INT32 *out)
{
	struct text_box *self = text_box_of(iface);
	HSTRING text = NULL;
	INT32 length;
	if (!out)
		return E_POINTER;
	HRESULT result = text_of(iface, &text, &length);
	WindowsDeleteString(text);
	if (SUCCEEDED(result)) {
		clamp(self, length);
		*out = self->start;
	}
	return result;
}

static HRESULT WINAPI get_length(void *iface, INT32 *out)
{
	struct text_box *self = text_box_of(iface);
	HSTRING text = NULL;
	INT32 length;
	if (!out)
		return E_POINTER;
	HRESULT result = text_of(iface, &text, &length);
	WindowsDeleteString(text);
	if (SUCCEEDED(result)) {
		clamp(self, length);
		*out = self->length;
	}
	return result;
}

static HRESULT WINAPI select_text(void *iface, INT32 start, INT32 length)
{
	struct text_box *self = text_box_of(iface);
	HSTRING text = NULL;
	INT32 count;
	if (start < 0 || length < 0)
		return E_INVALIDARG;
	HRESULT result = text_of(iface, &text, &count);
	WindowsDeleteString(text);
	if (FAILED(result))
		return result;
	self->start = start;
	self->length = length;
	clamp(self, count);
	return S_OK;
}

static HRESULT WINAPI put_start(void *iface, INT32 start) { return select_text(iface, start, text_box_of(iface)->length); }
static HRESULT WINAPI put_length(void *iface, INT32 length) { return select_text(iface, text_box_of(iface)->start, length); }

static HRESULT WINAPI select_all(void *iface)
{
	struct text_box *self = text_box_of(iface);
	HSTRING text = NULL;
	INT32 count;
	HRESULT result = text_of(iface, &text, &count);
	WindowsDeleteString(text);
	if (SUCCEEDED(result)) {
		self->start = 0;
		self->length = count;
	}
	return result;
}

static HRESULT WINAPI get_selected(void *iface, HSTRING *out)
{
	struct text_box *self = text_box_of(iface);
	HSTRING text = NULL;
	INT32 count;
	if (!out)
		return E_POINTER;
	*out = NULL;
	HRESULT result = text_of(iface, &text, &count);
	if (SUCCEEDED(result)) {
		clamp(self, count);
		result = WindowsCreateString(WindowsGetStringRawBuffer(text, NULL) + self->start, (UINT32)self->length, out);
	}
	WindowsDeleteString(text);
	return result;
}

static HRESULT WINAPI put_selected(void *iface, HSTRING value)
{
	struct text_box *self = text_box_of(iface);
	HSTRING text = NULL, made = NULL;
	INT32 count;
	UINT32 inserted = 0;
	HRESULT result = text_of(iface, &text, &count);
	if (FAILED(result))
		return result;
	clamp(self, count);
	const WCHAR *old = WindowsGetStringRawBuffer(text, NULL), *added = WindowsGetStringRawBuffer(value, &inserted);
	const UINT32 total = (UINT32)(count - self->length) + inserted;
	WCHAR *buffer = ALLOC((total + 1) * sizeof *buffer);
	if (!buffer) {
		WindowsDeleteString(text);
		return E_OUTOFMEMORY;
	}
	memcpy(buffer, old, self->start * sizeof *buffer);
	memcpy(buffer + self->start, added, inserted * sizeof *buffer);
	memcpy(buffer + self->start + inserted, old + self->start + self->length, (count - self->start - self->length) * sizeof *buffer);
	result = WindowsCreateString(buffer, total, &made);
	FREE(buffer);
	WindowsDeleteString(text);
	if (SUCCEEDED(result))
		result = value_set_text(iface, TextBox_property[TextBox_Text], made);
	WindowsDeleteString(made);
	if (SUCCEEDED(result)) {
		self->start += (INT32)inserted;
		self->length = 0;
	}
	return result;
}

static HRESULT WINAPI add_text_changed(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&text_box_of(iface)->text_changed, handler, token);
}
static HRESULT WINAPI remove_text_changed(void *iface, INT64 token) { return handlers_remove(&text_box_of(iface)->text_changed, token); }
static HRESULT WINAPI add_selection_changed(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&text_box_of(iface)->selection_changed, handler, token);
}
static HRESULT WINAPI remove_selection_changed(void *iface, INT64 token)
{
	return handlers_remove(&text_box_of(iface)->selection_changed, token);
}
static HRESULT WINAPI add_text_menu(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&text_box_of(iface)->menu_opening, handler, token);
}
static HRESULT WINAPI remove_text_menu(void *iface, INT64 token) { return handlers_remove(&text_box_of(iface)->menu_opening, token); }

static void destroy_text_box(struct object *base)
{
	struct text_box *self = (struct text_box *)base;
	handlers_clear(&self->text_changed);
	handlers_clear(&self->selection_changed);
	handlers_clear(&self->menu_opening);
	destroy_control(base);
}

/* PasswordBox */
static HRESULT WINAPI add_password_changed(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&password_box_of(iface)->password_changed, handler, token);
}
static HRESULT WINAPI remove_password_changed(void *iface, INT64 token)
{
	return handlers_remove(&password_box_of(iface)->password_changed, token);
}
static HRESULT WINAPI add_password_menu(void *iface, void *handler, INT64 *token)
{
	return handlers_add(&password_box_of(iface)->menu_opening, handler, token);
}
static HRESULT WINAPI remove_password_menu(void *iface, INT64 token) { return handlers_remove(&password_box_of(iface)->menu_opening, token); }
/* The password is not shown, so its selection is nowhere to be seen: SelectAll has nothing to do. */
static HRESULT WINAPI password_select_all(void *iface) { return S_OK; }

static void destroy_password_box(struct object *base)
{
	struct password_box *self = (struct password_box *)base;
	handlers_clear(&self->password_changed);
	handlers_clear(&self->menu_opening);
	destroy_control(base);
}

static const struct face_iid text_box_iids[] = {TEXT_IIDS, {&iid_ITextBox, FACE_TEXT}, {NULL, 0}};
static const struct kind text_box_kind = {"TextBox", L"Windows.UI.Xaml.Controls.TextBox", text_box_iids, destroy_text_box};
static const struct face_iid password_box_iids[] = {TEXT_IIDS, {&iid_IPasswordBox, FACE_TEXT}, {NULL, 0}};
static const struct kind password_box_kind = {"PasswordBox", L"Windows.UI.Xaml.Controls.PasswordBox", password_box_iids,
	destroy_password_box};

static HRESULT WINAPI text_box_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	const void *const *own[FACES] = {0};
	own[FACE_TEXT] = text_box_table;
	return control_make(&text_box_kind, sizeof(struct text_box), FACE_TEXT + 1, FACE_TEXT, own, outer, inner, out);
}

static HRESULT WINAPI text_box_activate(void *iface, IInspectable **out) { return text_box_create(iface, NULL, NULL, (void **)out); }

static HRESULT WINAPI password_box_activate(void *iface, IInspectable **out)
{
	const void *const *own[FACES] = {0};
	own[FACE_TEXT] = password_box_table;
	return control_make(&password_box_kind, sizeof(struct password_box), FACE_TEXT + 1, FACE_TEXT, own, NULL, NULL, (void **)out);
}

struct object text_box_class, password_box_class;
static const struct face_iid text_box_class_iids[] = {{&iid_factory, 0}, {&iid_ITextBoxFactory, 1}, {&iid_ITextBoxStatics, 2}, {NULL, 0}};
static const struct kind text_box_class_kind = {"TextBox", L"Windows.UI.Xaml.Controls.TextBox", text_box_class_iids, NULL};
static const struct face_iid password_box_class_iids[] = {{&iid_factory, 0}, {&iid_IPasswordBoxStatics, 1}, {NULL, 0}};
static const struct kind password_box_class_kind = {"PasswordBox", L"Windows.UI.Xaml.Controls.PasswordBox", password_box_class_iids, NULL};
TABLE(text_box_activation_table, 0, INSPECTABLE, (const void *)text_box_activate);
TABLE(password_box_activation_table, 0, INSPECTABLE, (const void *)password_box_activate);

BOOL text_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	if (!served_TextBox_register() || !served_PasswordBox_register())
		return FALSE;
	text_box_table = table_make(FACE_TEXT, ITextBox_stubs, ITextBox_methods, composed_inspectable);
	password_box_table = table_make(FACE_TEXT, IPasswordBox_stubs, IPasswordBox_methods, composed_inspectable);
	const void **text_box_factory = table_make(1, ITextBoxFactory_stubs, ITextBoxFactory_methods, inspectable_methods);
	const void **text_box_statics = table_make(2, ITextBoxStatics_stubs, ITextBoxStatics_methods, inspectable_methods);
	const void **password_box_statics = table_make(1, IPasswordBoxStatics_stubs, IPasswordBoxStatics_methods, inspectable_methods);
	if (!text_box_table || !password_box_table || !text_box_factory || !text_box_statics || !password_box_statics)
		return FALSE;
	served_TextBox_fill_ITextBox(text_box_table);
	served_TextBox_fill_ITextBoxStatics(text_box_statics);
	text_box_table[ITextBox_get_SelectedText] = (const void *)get_selected;
	text_box_table[ITextBox_put_SelectedText] = (const void *)put_selected;
	text_box_table[ITextBox_get_SelectionStart] = (const void *)get_start;
	text_box_table[ITextBox_put_SelectionStart] = (const void *)put_start;
	text_box_table[ITextBox_get_SelectionLength] = (const void *)get_length;
	text_box_table[ITextBox_put_SelectionLength] = (const void *)put_length;
	text_box_table[ITextBox_Select] = (const void *)select_text;
	text_box_table[ITextBox_SelectAll] = (const void *)select_all;
	text_box_table[ITextBox_add_TextChanged] = (const void *)add_text_changed;
	text_box_table[ITextBox_remove_TextChanged] = (const void *)remove_text_changed;
	text_box_table[ITextBox_add_SelectionChanged] = (const void *)add_selection_changed;
	text_box_table[ITextBox_remove_SelectionChanged] = (const void *)remove_selection_changed;
	text_box_table[ITextBox_add_ContextMenuOpening] = (const void *)add_text_menu;
	text_box_table[ITextBox_remove_ContextMenuOpening] = (const void *)remove_text_menu;
	served_PasswordBox_fill_IPasswordBox(password_box_table);
	served_PasswordBox_fill_IPasswordBoxStatics(password_box_statics);
	password_box_table[IPasswordBox_add_PasswordChanged] = (const void *)add_password_changed;
	password_box_table[IPasswordBox_remove_PasswordChanged] = (const void *)remove_password_changed;
	password_box_table[IPasswordBox_add_ContextMenuOpening] = (const void *)add_password_menu;
	password_box_table[IPasswordBox_remove_ContextMenuOpening] = (const void *)remove_password_menu;
	password_box_table[IPasswordBox_SelectAll] = (const void *)password_select_all;
	text_box_factory[ITextBoxFactory_CreateInstance] = (const void *)text_box_create;
	text_box_class = (struct object){{text_box_activation_table.slots, text_box_factory, text_box_statics}, &text_box_class_kind, 1};
	password_box_class = (struct object){{password_box_activation_table.slots, password_box_statics}, &password_box_class_kind, 1};
	return TRUE;
}
