/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.FrameworkTemplate, Controls.ControlTemplate and DataTemplate, as their documentation describes them.
 *
 * - A template's content is not made when markup reads it: the markup keeps the content's XML, with the namespaces in scope and the address
 *   of the document it came from (template_keep), and each LoadContent makes a new tree of objects from it (markup.c), as the documentation
 *   of DataTemplate.LoadContent says. A template made in code has no content, and LoadContent gives null.
 * - ControlTemplate has a TargetType, a TypeName that is empty by default. DataTemplate may be composed, as apps derive from it.
 * - Templates are not applied to controls yet. */
#include "xaml.h"
#include "xaml_tables.h"

enum { FACE_TEMPLATE = FACE_DEPENDENCY + 1, FACE_OWN, TEMPLATE_FACES };

struct type_name {
	HSTRING name;
	INT32 kind;
};

struct template {
	struct dependency_object base;
	WCHAR *content;
	HSTRING document;
	struct type_name target;
};

static const void **framework_template_table, **control_template_table, **data_template_table;

static struct template *template_of(void *iface) { return (struct template *)owner(iface); }

struct template *template_from(IUnknown *any)
{
	IUnknown *face = NULL;
	if (!any || FAILED(any->lpVtbl->QueryInterface(any, &iid_IFrameworkTemplate, (void **)&face)))
		return NULL;
	struct template *found = *(const void *const **)face == framework_template_table ? template_of(face) : NULL;
	release(face);
	return found;
}

HRESULT template_keep(IUnknown *any, const WCHAR *content, HSTRING document)
{
	struct template *self = template_from(any);
	if (!self)
		return E_INVALIDARG;
	const size_t size = (lstrlenW(content) + 1) * sizeof(WCHAR);
	WCHAR *copy = ALLOC(size);
	HSTRING address = NULL;
	if (!copy || FAILED(WindowsDuplicateString(document, &address))) {
		FREE(copy);
		return E_OUTOFMEMORY;
	}
	memcpy(copy, content, size);
	FREE(self->content);
	WindowsDeleteString(self->document);
	self->content = copy;
	self->document = address;
	return S_OK;
}

HRESULT template_load(IUnknown *any, IInspectable **out)
{
	struct template *self = template_from(any);
	*out = NULL;
	if (!self)
		return E_INVALIDARG;
	return self->content ? markup_read_text(self->content, self->document, out) : S_OK;
}

static HRESULT WINAPI load_content(void *iface, IUnknown **out)
{
	IInspectable *made = NULL;
	if (!out)
		return E_POINTER;
	*out = NULL;
	HRESULT result = template_load(iface, &made);
	if (SUCCEEDED(result) && made) {
		result = made->lpVtbl->QueryInterface(made, &iid_dependency_object, (void **)out);
		release(made);
	}
	return result;
}

static HRESULT WINAPI get_target(void *iface, struct type_name *out)
{
	struct template *self = template_of(iface);
	if (!out)
		return E_POINTER;
	out->kind = self->target.kind;
	return WindowsDuplicateString(self->target.name, &out->name);
}

static HRESULT WINAPI put_target(void *iface, struct type_name target)
{
	struct template *self = template_of(iface);
	HSTRING name = NULL;
	HRESULT result = WindowsDuplicateString(target.name, &name);
	if (FAILED(result))
		return result;
	WindowsDeleteString(self->target.name);
	self->target.name = name;
	self->target.kind = target.kind;
	return S_OK;
}

static void destroy_template(struct object *base)
{
	struct template *self = (struct template *)base;
	FREE(self->content);
	WindowsDeleteString(self->document);
	WindowsDeleteString(self->target.name);
	dependency_close(&self->base);
}

static const struct face_iid control_template_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IFrameworkTemplate, FACE_TEMPLATE},
	{&iid_IControlTemplate, FACE_OWN}, {NULL, 0}};
static const struct kind control_template_kind = {"ControlTemplate", L"Windows.UI.Xaml.Controls.ControlTemplate", control_template_iids,
	destroy_template};
static const struct face_iid data_template_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IFrameworkTemplate, FACE_TEMPLATE},
	{&iid_IDataTemplate, FACE_OWN}, {NULL, 0}};
static const struct kind data_template_kind = {"DataTemplate", L"Windows.UI.Xaml.DataTemplate", data_template_iids, destroy_template};

static HRESULT make_template(const struct kind *kind, const void **own, IInspectable *outer, IInspectable **inner, void **out)
{
	const void *const *tables[] = {element_tables[0], element_tables[FACE_DEPENDENCY], framework_template_table, own};
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	struct template *self = make(sizeof *self, kind, tables, TEMPLATE_FACES);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = dependency_open(&self->base);
	if (FAILED(result)) {
		release(face_of(&self->base.base.base, 0));
		return result;
	}
	return composable_hand_out(&self->base.base, outer, inner, out, FACE_OWN);
}

static HRESULT WINAPI control_template_activate(void *iface, IInspectable **out)
{
	return make_template(&control_template_kind, control_template_table, NULL, NULL, (void **)out);
}

static HRESULT WINAPI data_template_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_template(&data_template_kind, data_template_table, outer, inner, out);
}

static HRESULT WINAPI data_template_activate(void *iface, IInspectable **out) { return data_template_create(iface, NULL, NULL, (void **)out); }

struct object control_template_class, data_template_class;
static const struct face_iid control_template_class_iids[] = {{&iid_factory, 0}, {NULL, 0}};
static const struct kind control_template_class_kind = {"ControlTemplate", L"Windows.UI.Xaml.Controls.ControlTemplate",
	control_template_class_iids, NULL};
static const struct face_iid data_template_class_iids[] = {{&iid_factory, 0}, {&iid_IDataTemplateFactory, 1}, {NULL, 0}};
static const struct kind data_template_class_kind = {"DataTemplate", L"Windows.UI.Xaml.DataTemplate", data_template_class_iids, NULL};
TABLE(control_template_activation_table, 0, INSPECTABLE, (const void *)control_template_activate);
TABLE(data_template_activation_table, 0, INSPECTABLE, (const void *)data_template_activate);

BOOL templates_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	framework_template_table = table_make(FACE_TEMPLATE, IFrameworkTemplate_stubs, IFrameworkTemplate_methods, composed_inspectable);
	control_template_table = table_make(FACE_OWN, IControlTemplate_stubs, IControlTemplate_methods, composed_inspectable);
	data_template_table = table_make(FACE_OWN, IDataTemplate_stubs, IDataTemplate_methods, composed_inspectable);
	const void **data_factory = table_make(1, IDataTemplateFactory_stubs, IDataTemplateFactory_methods, inspectable_methods);
	if (!framework_template_table || !control_template_table || !data_template_table || !data_factory)
		return FALSE;
	control_template_table[IControlTemplate_get_TargetType] = (const void *)get_target;
	control_template_table[IControlTemplate_put_TargetType] = (const void *)put_target;
	data_template_table[IDataTemplate_LoadContent] = (const void *)load_content;
	data_factory[IDataTemplateFactory_CreateInstance] = (const void *)data_template_create;
	control_template_class = (struct object){{control_template_activation_table.slots}, &control_template_class_kind, 1};
	data_template_class = (struct object){{data_template_activation_table.slots, data_factory}, &data_template_class_kind, 1};
	return TRUE;
}
