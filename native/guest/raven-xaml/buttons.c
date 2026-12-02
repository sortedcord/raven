/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Controls.Primitives.ButtonBase and Controls.Button, as their documentation describes them.
 *
 * - A button is a ContentControl, whose content is its child (controls.c). Its dependency properties are generated (xaml_served.h), with
 *   the defaults their documentation states (served.txt): ClickMode Release, IsPointerOver and IsPressed false, which only input changes,
 *   and no Command or CommandParameter.
 * - Click keeps its handlers; it is raised by a press and release of the pointer or a key, which come with input.
 * - Both may be composed, as apps derive from them; ButtonBase only so, its factory being protected. */
#include "xaml.h"
#include "xaml_tables.h"
#include "xaml_served.h"

#define BUTTON_IIDS {&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IUIElement, FACE_UI}, {&iid_IUIElementOverrides, FACE_UI_OVERRIDES}, \
	{&iid_IFrameworkElement, FACE_FRAMEWORK}, {&iid_IFrameworkElementOverrides, FACE_FRAMEWORK_OVERRIDES}, {&iid_IControl, FACE_CONTROL}, \
	{&iid_IControlOverrides, FACE_CONTROL_OVERRIDES}, {&iid_IControlProtected, FACE_CONTROL_PROTECTED}, {&iid_IContentControl, FACE_CONTENT}, \
	{&iid_IContentControlOverrides, FACE_CONTENT_OVERRIDES}, {&iid_IButtonBase, FACE_BUTTON_BASE}

struct button {
	struct control base;
	struct handlers click;
};

static const void **button_base_table, **button_table;

static struct button *button_of(void *iface) { return (struct button *)owner(iface); }

static HRESULT WINAPI add_click(void *iface, void *handler, INT64 *token) { return handlers_add(&button_of(iface)->click, handler, token); }
static HRESULT WINAPI remove_click(void *iface, INT64 token) { return handlers_remove(&button_of(iface)->click, token); }

static void destroy_button(struct object *base)
{
	handlers_clear(&((struct button *)base)->click);
	destroy_control(base);
}

static const struct face_iid button_base_iids[] = {BUTTON_IIDS, {NULL, 0}};
static const struct kind button_base_kind = {"ButtonBase", L"Windows.UI.Xaml.Controls.Primitives.ButtonBase", button_base_iids,
	destroy_button};
static const struct face_iid button_iids[] = {BUTTON_IIDS, {&iid_IButton, FACE_BUTTON}, {NULL, 0}};
static const struct kind button_kind = {"Button", L"Windows.UI.Xaml.Controls.Button", button_iids, destroy_button};

static HRESULT make_button(const struct kind *kind, size_t faces, size_t face, IInspectable *outer, IInspectable **inner, void **out)
{
	const void *const *own[FACES] = {0};
	own[FACE_BUTTON_BASE] = button_base_table;
	own[FACE_BUTTON] = button_table;
	return control_make(kind, sizeof(struct button), faces, face, own, outer, inner, out);
}

static HRESULT WINAPI button_base_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_button(&button_base_kind, FACE_BUTTON_BASE + 1, FACE_BUTTON_BASE, outer, inner, out);
}

static HRESULT WINAPI button_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_button(&button_kind, FACE_BUTTON + 1, FACE_BUTTON, outer, inner, out);
}

static HRESULT WINAPI button_activate(void *iface, IInspectable **out) { return button_create(iface, NULL, NULL, (void **)out); }

struct object button_base_class, button_class;
static const struct face_iid button_base_class_iids[] = {{&iid_factory, 0}, {&iid_IButtonBaseFactory, 1}, {&iid_IButtonBaseStatics, 2},
	{NULL, 0}};
static const struct kind button_base_class_kind = {"ButtonBase", L"Windows.UI.Xaml.Controls.Primitives.ButtonBase", button_base_class_iids,
	NULL};
static const struct face_iid button_class_iids[] = {{&iid_factory, 0}, {&iid_IButtonFactory, 1}, {NULL, 0}};
static const struct kind button_class_kind = {"Button", L"Windows.UI.Xaml.Controls.Button", button_class_iids, NULL};
TABLE(button_base_activation_table, 0, FACTORY);
TABLE(button_activation_table, 0, INSPECTABLE, (const void *)button_activate);

BOOL buttons_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	if (!served_ButtonBase_register() || !served_Button_register())
		return FALSE;
	button_base_table = table_make(FACE_BUTTON_BASE, IButtonBase_stubs, IButtonBase_methods, composed_inspectable);
	button_table = table_make(FACE_BUTTON, IButton_stubs, IButton_methods, composed_inspectable);
	const void **base_factory = table_make(1, IButtonBaseFactory_stubs, IButtonBaseFactory_methods, inspectable_methods);
	const void **base_statics = table_make(2, IButtonBaseStatics_stubs, IButtonBaseStatics_methods, inspectable_methods);
	const void **button_factory = table_make(1, IButtonFactory_stubs, IButtonFactory_methods, inspectable_methods);
	if (!button_base_table || !button_table || !base_factory || !base_statics || !button_factory)
		return FALSE;
	served_ButtonBase_fill_IButtonBase(button_base_table);
	served_ButtonBase_fill_IButtonBaseStatics(base_statics);
	served_Button_fill_IButton(button_table);
	button_base_table[IButtonBase_add_Click] = (const void *)add_click;
	button_base_table[IButtonBase_remove_Click] = (const void *)remove_click;
	base_factory[IButtonBaseFactory_CreateInstance] = (const void *)button_base_create;
	button_factory[IButtonFactory_CreateInstance] = (const void *)button_create;
	button_base_class = (struct object){{button_base_activation_table.slots, base_factory, base_statics}, &button_base_class_kind, 1};
	button_class = (struct object){{button_activation_table.slots, button_factory}, &button_class_kind, 1};
	return TRUE;
}
