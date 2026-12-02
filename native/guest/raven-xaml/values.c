/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The tables of the interfaces made from xaml_tables.h, and the values XAML's properties hold.
 *
 * A table starts as the interface's stubs, each naming itself in Raven's trace, with the IInspectable methods given; the class then sets
 * the methods it implements. Tables are made once, while the library loads, and live as long as it.
 *
 * Values are boxed as the Windows Runtime boxes them: numbers, flags and strings by PropertyValue (raven-twinapi), enumerations as the Int32
 * of their value, and structures as IReference<T> of their type, which is also an IPropertyValue of type OtherType whose getters refuse
 * every type. Unboxing takes any IPropertyValue of the type asked for, and an enumeration from an IPropertyValue of Int32 or UInt32,
 * which is how the C++ projections box them too. */
#include "xaml.h"

static const IID iid_property_value = {0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};
static const IID iid_property_value_statics = {0x629bdbc8, 0xd932, 0x4ff4, {0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58}};

/* The places of IPropertyValueStatics' Create methods and of IPropertyValue's getters this file uses. */
enum {
	CREATE_INT32 = 10,
	CREATE_UINT32 = 11,
	CREATE_DOUBLE = 15,
	CREATE_CHAR16 = 16,
	CREATE_BOOLEAN = 17,
	CREATE_STRING = 18,
	VALUE_TYPE = 6,
	GET_INT32 = 11,
	GET_UINT32 = 12,
	GET_DOUBLE = 16,
	GET_CHAR16 = 17,
	GET_BOOLEAN = 18,
	GET_STRING = 19,
	REFERENCE_VALUE = 6,
};

#define TYPE_INT32 4
#define TYPE_UINT32 5

const void **table_make(size_t face, const void *const *stubs, size_t count, const void *const *inspectable)
{
	const void **made = ALLOC((count + 1) * sizeof *made);
	if (!made)
		return NULL;
	made[0] = (const void *)face;
	for (size_t place = 0; place < count; ++place)
		made[place + 1] = place < 6 ? inspectable[place] : stubs[place];
	return made + 1;
}

static IUnknown *value_statics(void)
{
	static IUnknown *statics;
	if (!statics) {
		IUnknown *found = NULL;
		if (SUCCEEDED(system_class(L"Windows.Foundation.PropertyValue", &iid_property_value_statics, (void **)&found)) &&
			InterlockedCompareExchangePointer((void **)&statics, found, NULL))
			release(found);
	}
	return statics;
}

HRESULT box_double(DOUBLE value, IInspectable **out)
{
	IUnknown *statics = value_statics();
	*out = NULL;
	return statics ? ((HRESULT (WINAPI *)(void *, DOUBLE, IInspectable **))method(statics, CREATE_DOUBLE))(statics, value, out) : E_FAIL;
}

HRESULT box_int32(INT32 value, IInspectable **out)
{
	IUnknown *statics = value_statics();
	*out = NULL;
	return statics ? ((HRESULT (WINAPI *)(void *, INT32, IInspectable **))method(statics, CREATE_INT32))(statics, value, out) : E_FAIL;
}

HRESULT box_uint32(UINT32 value, IInspectable **out)
{
	IUnknown *statics = value_statics();
	*out = NULL;
	return statics ? ((HRESULT (WINAPI *)(void *, UINT32, IInspectable **))method(statics, CREATE_UINT32))(statics, value, out) : E_FAIL;
}

HRESULT box_char16(WCHAR value, IInspectable **out)
{
	IUnknown *statics = value_statics();
	*out = NULL;
	return statics ? ((HRESULT (WINAPI *)(void *, WCHAR, IInspectable **))method(statics, CREATE_CHAR16))(statics, value, out) : E_FAIL;
}

HRESULT box_boolean(boolean value, IInspectable **out)
{
	IUnknown *statics = value_statics();
	*out = NULL;
	return statics ? ((HRESULT (WINAPI *)(void *, boolean, IInspectable **))method(statics, CREATE_BOOLEAN))(statics, value, out) : E_FAIL;
}

HRESULT box_string(HSTRING value, IInspectable **out)
{
	IUnknown *statics = value_statics();
	*out = NULL;
	return statics ? ((HRESULT (WINAPI *)(void *, HSTRING, IInspectable **))method(statics, CREATE_STRING))(statics, value, out) : E_FAIL;
}

/* A structure in a box: IReference<T> at face 0, IPropertyValue at face 1. */
#define OTHER_TYPE 20
#define SCALAR_GETTERS 18
#define ARRAY_GETTERS 19

struct box {
	struct object base;
	const IID *reference;
	size_t size;
	BYTE value[BOX_LIMIT];
	/* A TypeName's box owns the string at the start of its value, and gives each reader a copy. */
	BOOL named;
};

static void destroy_box(struct object *base)
{
	struct box *self = (struct box *)base;
	if (self->named)
		WindowsDeleteString(*(HSTRING *)self->value);
}

static HRESULT WINAPI box_query(void *iface, REFIID iid, void **out)
{
	struct box *self = (struct box *)owner(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (same(iid, &iid_unknown) || same(iid, &iid_inspectable) || same(iid, &iid_agile) || same(iid, self->reference))
		*out = face_of(&self->base, 0);
	else if (same(iid, &iid_property_value))
		*out = face_of(&self->base, 1);
	else
		return E_NOINTERFACE;
	InterlockedIncrement(&self->base.refs);
	return S_OK;
}

static HRESULT WINAPI box_value(void *iface, void *out)
{
	struct box *self = (struct box *)owner(iface);
	if (!out)
		return E_POINTER;
	memcpy(out, self->value, self->size);
	if (self->named)
		return WindowsDuplicateString(*(HSTRING *)self->value, (HSTRING *)out);
	return S_OK;
}

static HRESULT WINAPI box_type(void *iface, INT32 *out)
{
	if (!out)
		return E_POINTER;
	*out = OTHER_TYPE;
	return S_OK;
}

static HRESULT WINAPI box_scalar(void *iface, boolean *out) { return answer_flag(out, FALSE); }
/* The getters of a single value take where to write it, those of an array its length and where to write its address. */
static HRESULT WINAPI box_mismatch(void *iface, void *out) { return TYPE_MISMATCH; }
static HRESULT WINAPI box_array_mismatch(void *iface, UINT32 *count, void **out) { return TYPE_MISMATCH; }

#define BOX_INSPECTABLE (const void *)box_query, (const void *)object_reference, (const void *)object_release, (const void *)object_iids, \
	(const void *)object_name, (const void *)object_trust
#define MISMATCH3 (const void *)box_mismatch, (const void *)box_mismatch, (const void *)box_mismatch
#define ARRAY_MISMATCH3 (const void *)box_array_mismatch, (const void *)box_array_mismatch, (const void *)box_array_mismatch
TABLE(box_reference_table, 0, BOX_INSPECTABLE, (const void *)box_value);
TABLE(box_value_table, 1, BOX_INSPECTABLE, (const void *)box_type, (const void *)box_scalar, MISMATCH3, MISMATCH3, MISMATCH3, MISMATCH3,
	MISMATCH3, MISMATCH3, ARRAY_MISMATCH3, ARRAY_MISMATCH3, ARRAY_MISMATCH3, ARRAY_MISMATCH3, ARRAY_MISMATCH3, ARRAY_MISMATCH3,
	(const void *)box_array_mismatch);
_Static_assert(sizeof box_value_table.slots / sizeof *box_value_table.slots == 6 + 2 + SCALAR_GETTERS + ARRAY_GETTERS,
	"IPropertyValue has its type, whether it is a numeric scalar, and a getter of each type and of each type's arrays");
static const struct face_iid box_iids[] = {{NULL, 0}};
static const struct kind box_kind = {"IReference", L"Windows.Foundation.IReference`1", box_iids, destroy_box};

HRESULT box_struct(const IID *reference, const void *value, size_t size, IInspectable **out)
{
	static const void *const *const tables[] = {box_reference_table.slots, box_value_table.slots};
	*out = NULL;
	if (size > BOX_LIMIT)
		return E_INVALIDARG;
	struct box *self = make(sizeof *self, &box_kind, tables, 2);
	if (!self)
		return E_OUTOFMEMORY;
	self->reference = reference;
	self->size = size;
	memcpy(self->value, value, size);
	*out = (IInspectable *)face_of(&self->base, 0);
	return S_OK;
}

HRESULT box_type_name(HSTRING name, INT32 kind, const IID *reference, IInspectable **out)
{
	struct {
		HSTRING name;
		INT32 kind;
	} value = {NULL, kind};
	HRESULT result = WindowsDuplicateString(name, &value.name);
	if (SUCCEEDED(result))
		result = box_struct(reference, &value, sizeof value, out);
	if (FAILED(result)) {
		WindowsDeleteString(value.name);
		return result;
	}
	((struct box *)owner(*out))->named = TRUE;
	return S_OK;
}

/* The IPropertyValue of a box, with a reference, and its type. */
static IUnknown *property_value(IInspectable *value, INT32 *type)
{
	IUnknown *box = NULL;
	*type = 0;
	if (value && SUCCEEDED(value->lpVtbl->QueryInterface(value, &iid_property_value, (void **)&box)))
		((HRESULT (WINAPI *)(void *, INT32 *))method(box, VALUE_TYPE))(box, type);
	return box;
}

static HRESULT unbox_with(IInspectable *value, size_t getter, void *out)
{
	INT32 type;
	IUnknown *box = property_value(value, &type);
	if (!box)
		return TYPE_MISMATCH;
	HRESULT result = ((HRESULT (WINAPI *)(void *, void *))method(box, getter))(box, out);
	release(box);
	return result;
}

HRESULT unbox_double(IInspectable *value, DOUBLE *out) { return unbox_with(value, GET_DOUBLE, out); }
HRESULT unbox_char16(IInspectable *value, WCHAR *out) { return unbox_with(value, GET_CHAR16, out); }
HRESULT unbox_boolean(IInspectable *value, boolean *out) { return unbox_with(value, GET_BOOLEAN, out); }

HRESULT unbox_string(IInspectable *value, HSTRING *out)
{
	*out = NULL;
	return value ? unbox_with(value, GET_STRING, out) : S_OK;
}

HRESULT unbox_enum(IInspectable *value, INT32 *out)
{
	INT32 type;
	IUnknown *box = property_value(value, &type);
	HRESULT result = TYPE_MISMATCH;
	if (box && type == TYPE_UINT32)
		result = ((HRESULT (WINAPI *)(void *, INT32 *))method(box, GET_UINT32))(box, out);
	else if (box)
		result = ((HRESULT (WINAPI *)(void *, INT32 *))method(box, GET_INT32))(box, out);
	release(box);
	return result;
}

HRESULT unbox_struct(IInspectable *value, const IID *reference, void *out)
{
	IUnknown *box = NULL;
	if (!value || FAILED(value->lpVtbl->QueryInterface(value, reference, (void **)&box)))
		return TYPE_MISMATCH;
	HRESULT result = ((HRESULT (WINAPI *)(void *, void *))method(box, REFERENCE_VALUE))(box, out);
	release(box);
	return result;
}

/* Typed access to the properties of a dependency object, through any of its faces. */
HRESULT value_get_double(void *iface, IUnknown *property, DOUBLE *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_double(value, out);
	release(value);
	return result;
}

HRESULT value_set_double(void *iface, IUnknown *property, DOUBLE number)
{
	IInspectable *value = NULL;
	HRESULT result = box_double(number, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

HRESULT value_get_enum(void *iface, IUnknown *property, INT32 *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_enum(value, out);
	release(value);
	return result;
}

HRESULT value_set_enum(void *iface, IUnknown *property, INT32 number)
{
	IInspectable *value = NULL;
	HRESULT result = box_int32(number, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

HRESULT value_get_flag(void *iface, IUnknown *property, boolean *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_boolean(value, out);
	release(value);
	return result;
}

HRESULT value_set_flag(void *iface, IUnknown *property, boolean flag)
{
	IInspectable *value = NULL;
	HRESULT result = box_boolean(flag, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

HRESULT value_get_text(void *iface, IUnknown *property, HSTRING *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	*out = NULL;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_string(value, out);
	release(value);
	return result;
}

HRESULT value_set_text(void *iface, IUnknown *property, HSTRING text)
{
	IInspectable *value = NULL;
	HRESULT result = box_string(text, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

HRESULT value_get_object(void *iface, IUnknown *property, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	return dependency_get(iface, property, out);
}

HRESULT value_set_object(void *iface, IUnknown *property, IInspectable *value) { return dependency_set(iface, property, value); }

HRESULT value_get_char(void *iface, IUnknown *property, WCHAR *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_char16(value, out);
	release(value);
	return result;
}

HRESULT value_set_char(void *iface, IUnknown *property, WCHAR character)
{
	IInspectable *value = NULL;
	HRESULT result = box_char16(character, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}

HRESULT value_get_struct(void *iface, IUnknown *property, const IID *reference, void *out)
{
	IInspectable *value = NULL;
	if (!out)
		return E_POINTER;
	HRESULT result = dependency_get(iface, property, &value);
	if (SUCCEEDED(result))
		result = unbox_struct(value, reference, out);
	release(value);
	return result;
}

HRESULT value_set_struct(void *iface, IUnknown *property, const IID *reference, const void *structure, size_t size)
{
	IInspectable *value = NULL;
	HRESULT result = box_struct(reference, structure, size, &value);
	if (SUCCEEDED(result))
		result = dependency_set(iface, property, value);
	release(value);
	return result;
}
