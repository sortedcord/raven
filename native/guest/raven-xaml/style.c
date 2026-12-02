/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Windows.UI.Xaml.Style, Setter and SetterBaseCollection, as their documentation and WinUI's CStyle and CSetter describe them.
 *
 * - A Style has a TargetType (a TypeName, empty by default), a BasedOn style and Setters, the collection of its SetterBase objects, made
 *   with it. It may be made with its target type. Seal seals it, the BasedOn chain and every setter; IsSealed says whether it is. Once
 *   sealed, setting BasedOn, or adding to Setters or replacing one of them, fails with the error .NET reports as InvalidOperationException
 *   (COR_E_INVALIDOPERATION), which WinUI's E_NER_INVALID_OPERATION is taken to be. A style cannot be based on itself (E_INVALIDARG).
 * - A Setter has a Property, a DependencyProperty, and a Value of any type, both null by default, or given when it is made. Once sealed,
 *   setting either fails with E_ACCESSDENIED, as in WinUI.
 * - The collection holds only setters, and no null.
 * - Styles are not applied to elements yet. */
#include "xaml.h"
#include "xaml_tables.h"
#include "../raven-winrt/winrt.h"

#define INVALID_OPERATION ((HRESULT)0x80131509)

enum { FACE_STYLE = FACE_DEPENDENCY + 1, STYLE_FACES };
enum { FACE_SETTER_BASE = FACE_DEPENDENCY + 1, FACE_SETTER, SETTER_FACES };

struct type_name {
	HSTRING name;
	INT32 kind;
};

struct style {
	struct dependency_object base;
	struct type_name target;
	IUnknown *based_on, *setters;
	BOOL sealed;
};

struct setter {
	struct dependency_object base;
	IUnknown *property;
	IInspectable *value;
	BOOL sealed;
};

static const void **style_table, **setter_base_table, **setter_table, **setters_extra_table;

static struct style *style_of(void *iface) { return (struct style *)owner(iface); }
static struct setter *setter_of(void *iface) { return (struct setter *)owner(iface); }

static struct setter *setter_from(IUnknown *any)
{
	IUnknown *face = NULL;
	if (!any || FAILED(any->lpVtbl->QueryInterface(any, &iid_ISetter, (void **)&face)))
		return NULL;
	struct setter *found = *(const void *const **)face == setter_table ? setter_of(face) : NULL;
	release(face);
	return found;
}

static struct style *style_from(IUnknown *any)
{
	IUnknown *face = NULL;
	if (!any || FAILED(any->lpVtbl->QueryInterface(any, &iid_IStyle, (void **)&face)))
		return NULL;
	struct style *found = *(const void *const **)face == style_table ? style_of(face) : NULL;
	release(face);
	return found;
}

/* Setters */
static HRESULT WINAPI setter_sealed(void *iface, boolean *out) { return answer_flag(out, setter_of(iface)->sealed); }

static HRESULT WINAPI get_property(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = setter_of(iface)->property);
	return S_OK;
}

static HRESULT WINAPI put_property(void *iface, IUnknown *property)
{
	struct setter *self = setter_of(iface);
	if (self->sealed)
		return E_ACCESSDENIED;
	reference(property);
	release(self->property);
	self->property = property;
	return S_OK;
}

static HRESULT WINAPI get_value(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = setter_of(iface)->value);
	return S_OK;
}

static HRESULT WINAPI put_value(void *iface, IInspectable *value)
{
	struct setter *self = setter_of(iface);
	if (self->sealed)
		return E_ACCESSDENIED;
	reference(value);
	release(self->value);
	self->value = value;
	return S_OK;
}

static void destroy_setter(struct object *base)
{
	struct setter *self = (struct setter *)base;
	release(self->property);
	release(self->value);
	dependency_close(&self->base);
}

static const struct face_iid setter_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_ISetterBase, FACE_SETTER_BASE},
	{&iid_ISetter, FACE_SETTER}, {NULL, 0}};
static const struct kind setter_kind = {"Setter", L"Windows.UI.Xaml.Setter", setter_iids, destroy_setter};

static HRESULT make_setter(IUnknown *property, IInspectable *value, void **out)
{
	const void *const *tables[] = {element_tables[0], element_tables[FACE_DEPENDENCY], setter_base_table, setter_table};
	if (!out)
		return E_POINTER;
	*out = NULL;
	struct setter *self = make(sizeof *self, &setter_kind, tables, SETTER_FACES);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = dependency_open(&self->base);
	if (FAILED(result)) {
		release(face_of(&self->base.base.base, 0));
		return result;
	}
	reference(self->property = property);
	reference(self->value = value);
	return composable_hand_out(&self->base.base, NULL, NULL, out, FACE_SETTER);
}

static HRESULT WINAPI setter_activate(void *iface, IInspectable **out) { return make_setter(NULL, NULL, (void **)out); }
static HRESULT WINAPI setter_create(void *iface, IUnknown *property, IInspectable *value, void **out)
{
	return make_setter(property, value, out);
}

/* Style.Setters */
static HRESULT accept_setter(void *owner, IUnknown *item, IUnknown *replaced)
{
	struct style *style = owner;
	if (style && style->sealed)
		return INVALID_OPERATION;
	return setter_from(item) ? S_OK : E_INVALIDARG;
}

static HRESULT WINAPI setters_sealed(void *iface, boolean *out)
{
	struct style *style = collection_owner(iface);
	return answer_flag(out, style && style->sealed);
}

static const struct winrt_items_kind setter_list = {&iid_IVectorView_SetterBase, &iid_IIterable_SetterBase, &iid_IIterator_SetterBase, FALSE,
	&iid_IVector_SetterBase};
static const struct face_iid setters_iids[] = {{&iid_IVector_SetterBase, 0}, {&iid_IIterable_SetterBase, 1}, {&iid_ISetterBaseCollection, 2},
	{NULL, 0}};
static struct collection_kind setters_kind = {{"SetterBaseCollection", L"Windows.UI.Xaml.SetterBaseCollection", setters_iids,
	collection_destroy}, &setter_list, accept_setter, NULL, NULL, NULL};

/* Styles */
static HRESULT WINAPI style_sealed(void *iface, boolean *out) { return answer_flag(out, style_of(iface)->sealed); }

static HRESULT WINAPI get_setters(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = style_of(iface)->setters);
	return S_OK;
}

static HRESULT WINAPI get_target(void *iface, struct type_name *out)
{
	struct style *self = style_of(iface);
	if (!out)
		return E_POINTER;
	out->kind = self->target.kind;
	return WindowsDuplicateString(self->target.name, &out->name);
}

static HRESULT WINAPI put_target(void *iface, struct type_name target)
{
	struct style *self = style_of(iface);
	HSTRING name = NULL;
	HRESULT result = WindowsDuplicateString(target.name, &name);
	if (FAILED(result))
		return result;
	WindowsDeleteString(self->target.name);
	self->target.name = name;
	self->target.kind = target.kind;
	return S_OK;
}

static HRESULT WINAPI get_based_on(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = style_of(iface)->based_on);
	return S_OK;
}

static HRESULT WINAPI put_based_on(void *iface, IUnknown *value)
{
	struct style *self = style_of(iface), *other = NULL;
	IUnknown *face = NULL;
	if (self->sealed)
		return INVALID_OPERATION;
	if (value && (!(other = style_from(value)) || FAILED(value->lpVtbl->QueryInterface(value, &iid_IStyle, (void **)&face))))
		return E_INVALIDARG;
	if (other == self) {
		release(face);
		return E_INVALIDARG;
	}
	release(self->based_on);
	self->based_on = face;
	return S_OK;
}

static void seal_setter(IUnknown *item, void *context)
{
	struct setter *setter = setter_from(item);
	if (setter)
		setter->sealed = TRUE;
}

static HRESULT WINAPI style_seal(void *iface)
{
	struct style *self = style_of(iface);
	/* A BasedOn chain that comes back to a style being sealed is refused, as WinUI refuses circular references. */
	for (struct style *at = style_from(self->based_on); at; at = style_from(at->based_on))
		if (at == self)
			return INVALID_OPERATION;
	if (self->sealed)
		return S_OK;
	self->sealed = TRUE;
	if (self->based_on) {
		HRESULT result = style_seal(self->based_on);
		if (FAILED(result))
			return result;
	}
	collection_each(self->setters, seal_setter, NULL);
	return S_OK;
}

static void destroy_style(struct object *base)
{
	struct style *self = (struct style *)base;
	WindowsDeleteString(self->target.name);
	release(self->based_on);
	if (self->setters) {
		collection_detach(self->setters);
		release(self->setters);
	}
	dependency_close(&self->base);
}

static const struct face_iid style_iids[] = {{&iid_dependency_object, FACE_DEPENDENCY}, {&iid_IStyle, FACE_STYLE}, {NULL, 0}};
static const struct kind style_kind = {"Style", L"Windows.UI.Xaml.Style", style_iids, destroy_style};

static HRESULT make_style(const struct type_name *target, void **out)
{
	const void *const *tables[] = {element_tables[0], element_tables[FACE_DEPENDENCY], style_table};
	if (!out)
		return E_POINTER;
	*out = NULL;
	struct style *self = make(sizeof *self, &style_kind, tables, STYLE_FACES);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = dependency_open(&self->base);
	if (SUCCEEDED(result))
		result = collection_make(&setters_kind, self, self->base.thread, &self->setters);
	if (SUCCEEDED(result) && target)
		result = put_target(face_of(&self->base.base.base, FACE_STYLE), *target);
	if (FAILED(result)) {
		release(face_of(&self->base.base.base, 0));
		return result;
	}
	return composable_hand_out(&self->base.base, NULL, NULL, out, FACE_STYLE);
}

static HRESULT WINAPI style_activate(void *iface, IInspectable **out) { return make_style(NULL, (void **)out); }
static HRESULT WINAPI style_create(void *iface, struct type_name target, void **out) { return make_style(&target, out); }

struct object style_class, setter_class;
static const struct face_iid style_class_iids[] = {{&iid_factory, 0}, {&iid_IStyleFactory, 1}, {NULL, 0}};
static const struct kind style_class_kind = {"Style", L"Windows.UI.Xaml.Style", style_class_iids, NULL};
static const struct face_iid setter_class_iids[] = {{&iid_factory, 0}, {&iid_ISetterFactory, 1}, {NULL, 0}};
static const struct kind setter_class_kind = {"Setter", L"Windows.UI.Xaml.Setter", setter_class_iids, NULL};
TABLE(style_activation_table, 0, INSPECTABLE, (const void *)style_activate);
TABLE(setter_activation_table, 0, INSPECTABLE, (const void *)setter_activate);

BOOL styles_start(void)
{
	static const void *const inspectable_methods[6] = {INSPECTABLE};
	style_table = table_make(FACE_STYLE, IStyle_stubs, IStyle_methods, composed_inspectable);
	setter_base_table = table_make(FACE_SETTER_BASE, ISetterBase_stubs, ISetterBase_methods, composed_inspectable);
	setter_table = table_make(FACE_SETTER, ISetter_stubs, ISetter_methods, composed_inspectable);
	setters_extra_table = table_make(2, ISetterBaseCollection_stubs, ISetterBaseCollection_methods, inspectable_methods);
	const void **style_factory = table_make(1, IStyleFactory_stubs, IStyleFactory_methods, inspectable_methods);
	const void **setter_factory = table_make(1, ISetterFactory_stubs, ISetterFactory_methods, inspectable_methods);
	if (!style_table || !setter_base_table || !setter_table || !setters_extra_table || !style_factory || !setter_factory)
		return FALSE;
	style_table[IStyle_get_IsSealed] = (const void *)style_sealed;
	style_table[IStyle_get_Setters] = (const void *)get_setters;
	style_table[IStyle_get_TargetType] = (const void *)get_target;
	style_table[IStyle_put_TargetType] = (const void *)put_target;
	style_table[IStyle_get_BasedOn] = (const void *)get_based_on;
	style_table[IStyle_put_BasedOn] = (const void *)put_based_on;
	style_table[IStyle_Seal] = (const void *)style_seal;
	setter_base_table[ISetterBase_get_IsSealed] = (const void *)setter_sealed;
	setter_table[ISetter_get_Property] = (const void *)get_property;
	setter_table[ISetter_put_Property] = (const void *)put_property;
	setter_table[ISetter_get_Value] = (const void *)get_value;
	setter_table[ISetter_put_Value] = (const void *)put_value;
	setters_extra_table[ISetterBaseCollection_get_IsSealed] = (const void *)setters_sealed;
	setters_kind.extra = setters_extra_table;
	style_factory[IStyleFactory_CreateInstance] = (const void *)style_create;
	setter_factory[ISetterFactory_CreateInstance] = (const void *)setter_create;
	style_class = (struct object){{style_activation_table.slots, style_factory}, &style_class_kind, 1};
	setter_class = (struct object){{setter_activation_table.slots, setter_factory}, &setter_class_kind, 1};
	return TRUE;
}
