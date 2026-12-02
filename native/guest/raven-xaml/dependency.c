/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The dependency property system: Windows.UI.Xaml.DependencyObject, DependencyProperty, PropertyMetadata and the arguments of a property's
 * change, as the documentation of these classes and of custom dependency properties describes them.
 *
 * - DependencyProperty.Register and RegisterAttached make the identifier of a property, with the type it holds, its owner and its
 *   metadata. UnsetValue is the one object that stands for no value.
 * - PropertyMetadata holds a property's default value, or the callback that makes one, and the callback told of its changes. It may be
 *   composed (composable.c), as apps derive from it.
 * - A DependencyObject belongs to the UI thread it was made on, which has a XAML window: made on another thread, or called from one, it
 *   answers RPC_E_WRONG_THREAD, except for Dispatcher, the dispatcher of that thread. It may be composed.
 * - GetValue is a property's effective value: its local value when it has one, else for an inherited property of XAML's own classes the
 *   local value the nearest ancestor gives a property of its group (property_inherit), else its default. A default made by the metadata's
 *   callback is made once for each object, when it is first needed. ReadLocalValue is UnsetValue for a property with no local value, and
 *   setting UnsetValue clears the local value. Styles, templates, bindings and animations come later: GetAnimationBaseValue is the
 *   effective value. A change of an inherited value is not yet told to the descendants' callbacks, as nothing of XAML's own listens for
 *   one yet; apps cannot register inherited properties.
 * - SetValue refuses a value of another type than a property of a primitive type holds (Boolean, the numbers, Char16, String and Guid),
 *   with E_INVALIDARG; values of other properties are taken as given.
 * - XAML's own classes may refuse values of their properties before they are set, and hear of their changes before the callback does
 *   (property_hook), as a content control does with its content.
 * - A property's changed callback is called when its effective value changes, with the old and the new value. A value of a primitive type
 *   counts as unchanged when the new box holds the same value; any other value is compared by identity, so a new box of an equal enum or
 *   structure counts as a change, as the documentation says of Windows. */
#include "xaml.h"

const IID iid_dependency_object = {0x5c526665, 0xf60e, 0x4912, {0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d}};
static const IID iid_dependency_object_factory = {0x9a03af92, 0x7d8a, 0x4937, {0x88, 0x4f, 0xec, 0xf3, 0x4f, 0xe0, 0x2a, 0xcb}};
static const IID iid_dependency_property = {0x85b13970, 0x9bc4, 0x4e96, {0xac, 0xf1, 0x30, 0xc8, 0xfd, 0x3d, 0x55, 0xc8}};
static const IID iid_dependency_property_statics = {0x49e5f28f, 0x8259, 0x4d5c, {0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9}};
static const IID iid_property_metadata = {0x814ef30d, 0x8d18, 0x448a, {0x86, 0x44, 0xf2, 0xcb, 0x51, 0xe7, 0x03, 0x80}};
static const IID iid_property_metadata_factory = {0xc1b81cc0, 0x57cd, 0x4f2f, {0xb0, 0xa9, 0xe1, 0x80, 0x1b, 0x28, 0xf7, 0x6b}};
static const IID iid_property_metadata_statics = {0x3b01077a, 0x6e06, 0x45e9, {0x8b, 0x5c, 0xaf, 0x24, 0x34, 0x58, 0xc0, 0x62}};
static const IID iid_changed_arguments = {0x81212c2b, 0x24d0, 0x4957, {0xab, 0xc3, 0x22, 0x44, 0x70, 0xa9, 0x3a, 0x4e}};
static const IID iid_property_value = {0x4bd682dd, 0x7554, 0x40e9, {0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62}};

/* Windows.UI.Xaml.Interop.TypeName: a type's name and its TypeKind (0 a primitive, 1 a type of the metadata, 2 the app's own). */
struct type_name {
	HSTRING name;
	INT32 kind;
};

#define KIND_PRIMITIVE 0

/* Windows.Foundation.PropertyType of the primitive types a property can be checked against. */
enum {
	TYPE_UINT8 = 1,
	TYPE_INT16,
	TYPE_UINT16,
	TYPE_INT32,
	TYPE_UINT32,
	TYPE_INT64,
	TYPE_UINT64,
	TYPE_SINGLE,
	TYPE_DOUBLE,
	TYPE_CHAR16,
	TYPE_BOOLEAN,
	TYPE_STRING,
	TYPE_INSPECTABLE,
	TYPE_DATE_TIME,
	TYPE_TIME_SPAN,
	TYPE_GUID,
	TYPE_POINT,
	TYPE_SIZE,
	TYPE_RECT,
};

/* The places of IPropertyValue's methods: its type, and the getter of each scalar type. */
#define VALUE_TYPE 6
static const BYTE getters[] = {0, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 0, 21, 22, 20, 23, 24, 25};
static const BYTE sizes[] = {0, 1, 2, 2, 4, 4, 8, 8, 4, 8, 2, 1, 0, 0, 8, 8, 16, 8, 8, 16};

/* The names a TypeName of a primitive kind gives the types it checks. */
static const struct {
	const WCHAR *name;
	INT32 type;
} primitives[] = {{L"UInt8", TYPE_UINT8}, {L"Int16", TYPE_INT16}, {L"UInt16", TYPE_UINT16}, {L"Int32", TYPE_INT32}, {L"UInt32", TYPE_UINT32},
	{L"Int64", TYPE_INT64}, {L"UInt64", TYPE_UINT64}, {L"Single", TYPE_SINGLE}, {L"Double", TYPE_DOUBLE}, {L"Char16", TYPE_CHAR16},
	{L"Boolean", TYPE_BOOLEAN}, {L"String", TYPE_STRING}, {L"Guid", TYPE_GUID}};

/* DependencyProperty.UnsetValue */
TABLE(unset_table, 0, INSPECTABLE);
static const struct face_iid unset_iids[] = {{NULL, 0}};
static const struct kind unset_kind = {"UnsetValue", L"Object", unset_iids, NULL};
static struct object unset_value = {{unset_table.slots}, &unset_kind, 1};

static BOOL is_unset(const void *value) { return value == face_of(&unset_value, 0); }

/* PropertyMetadata */
struct metadata {
	struct composable base;
	IInspectable *default_value;
	IUnknown *changed, *make_default;
};

static struct metadata *metadata_of(void *iface) { return (struct metadata *)owner(iface); }

static void destroy_metadata(struct object *base)
{
	struct metadata *self = (struct metadata *)base;
	release(self->default_value);
	release(self->changed);
	release(self->make_default);
}

static HRESULT WINAPI metadata_default(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = metadata_of(iface)->default_value);
	return S_OK;
}

static HRESULT WINAPI metadata_make_default(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = metadata_of(iface)->make_default);
	return S_OK;
}

TABLE(metadata_inner_table, 0, COMPOSED_INNER);
TABLE(metadata_table, 1, COMPOSED, (const void *)metadata_default, (const void *)metadata_make_default);
static const struct face_iid metadata_iids[] = {{&iid_property_metadata, 1}, {NULL, 0}};
static const struct kind metadata_kind = {"PropertyMetadata", L"Windows.UI.Xaml.PropertyMetadata", metadata_iids, destroy_metadata};

static HRESULT make_metadata(IInspectable *default_value, IUnknown *changed, IUnknown *make_default, IInspectable *outer, IInspectable **inner,
	void **out)
{
	static const void *const *const tables[] = {metadata_inner_table.slots, metadata_table.slots};
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	struct metadata *self = make(sizeof *self, &metadata_kind, tables, 2);
	if (!self)
		return E_OUTOFMEMORY;
	reference(self->default_value = default_value);
	reference(self->changed = changed);
	reference(self->make_default = make_default);
	return composable_hand_out(&self->base, outer, inner, out, 1);
}

/* The metadata behind an IPropertyMetadata, which is always this component's: apps derive from it and cannot make their own. */
static struct metadata *metadata_from(IUnknown *given)
{
	IUnknown *face = NULL;
	if (!given || FAILED(given->lpVtbl->QueryInterface(given, &iid_property_metadata, (void **)&face)))
		return NULL;
	struct metadata *found = *(void **)face == metadata_table.slots ? metadata_of(face) : NULL;
	release(face);
	return found;
}

static HRESULT WINAPI metadata_create(void *iface, IInspectable *default_value, IInspectable *outer, IInspectable **inner, void **out)
{
	return make_metadata(default_value, NULL, NULL, outer, inner, out);
}

static HRESULT WINAPI metadata_create_changed(void *iface, IInspectable *default_value, IUnknown *changed, IInspectable *outer,
	IInspectable **inner, void **out)
{
	return make_metadata(default_value, changed, NULL, outer, inner, out);
}

static HRESULT WINAPI metadata_static_create(void *iface, IInspectable *default_value, void **out)
{
	return make_metadata(default_value, NULL, NULL, NULL, NULL, out);
}

static HRESULT WINAPI metadata_static_create_changed(void *iface, IInspectable *default_value, IUnknown *changed, void **out)
{
	return make_metadata(default_value, changed, NULL, NULL, NULL, out);
}

static HRESULT WINAPI metadata_static_create_made(void *iface, IUnknown *make_default, void **out)
{
	return make_metadata(NULL, NULL, make_default, NULL, NULL, out);
}

static HRESULT WINAPI metadata_static_create_made_changed(void *iface, IUnknown *make_default, IUnknown *changed, void **out)
{
	return make_metadata(NULL, changed, make_default, NULL, NULL, out);
}

TABLE(metadata_factory_table, 0, FACTORY);
TABLE(metadata_composer_table, 1, INSPECTABLE, (const void *)metadata_create, (const void *)metadata_create_changed);
TABLE(metadata_statics_table, 2, INSPECTABLE, (const void *)metadata_static_create, (const void *)metadata_static_create_changed,
	(const void *)metadata_static_create_made, (const void *)metadata_static_create_made_changed);
static const struct face_iid metadata_class_iids[] = {{&iid_factory, 0}, {&iid_property_metadata_factory, 1},
	{&iid_property_metadata_statics, 2}, {NULL, 0}};
static const struct kind metadata_class_kind = {"PropertyMetadata", L"Windows.UI.Xaml.PropertyMetadata", metadata_class_iids, NULL};
struct object property_metadata_class = {{metadata_factory_table.slots, metadata_composer_table.slots, metadata_statics_table.slots},
	&metadata_class_kind, 1};

/* DependencyProperty */
struct property {
	struct object base;
	HSTRING name, owner_type;
	struct type_name type;
	/* The PropertyType a value must have, or 0 when values are not checked. */
	INT32 checked;
	struct metadata *metadata;
	BOOL attached;
	/* What XAML's own class does with the property's values, for a property of its own. */
	const struct property_hooks *hooks;
	enum inherited inherited;
};

static void destroy_property(struct object *base)
{
	struct property *self = (struct property *)base;
	WindowsDeleteString(self->name);
	WindowsDeleteString(self->owner_type);
	WindowsDeleteString(self->type.name);
	if (self->metadata)
		release(face_of(&self->metadata->base.base, 1));
}

/* DependencyProperty.GetMetadata: the metadata the property was registered with, whatever type asks, as no type overrides it here. */
static HRESULT WINAPI property_metadata(void *iface, struct type_name for_type, void **out)
{
	struct property *self = (struct property *)owner(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (self->metadata)
		reference(*out = face_of(&self->metadata->base.base, 1));
	return S_OK;
}

TABLE(property_table, 0, INSPECTABLE, (const void *)property_metadata);
static const struct face_iid property_iids[] = {{&iid_dependency_property, 0}, {NULL, 0}};
static const struct kind property_kind = {"DependencyProperty", L"Windows.UI.Xaml.DependencyProperty", property_iids, destroy_property};

static struct property *property_from(IUnknown *given)
{
	IUnknown *face = NULL;
	if (!given || FAILED(given->lpVtbl->QueryInterface(given, &iid_dependency_property, (void **)&face)))
		return NULL;
	struct property *found = *(void **)face == property_table.slots ? (struct property *)owner(face) : NULL;
	release(face);
	return found;
}

static HRESULT register_property(HSTRING name, struct type_name type, struct type_name owner_type, IUnknown *metadata, BOOL attached,
	void **out)
{
	static const void *const *const tables[] = {property_table.slots};
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (!WindowsGetStringLen(name))
		return E_INVALIDARG;
	struct metadata *found = NULL;
	if (metadata && !(found = metadata_from(metadata)))
		return E_INVALIDARG;
	struct property *self = make(sizeof *self, &property_kind, tables, 1);
	if (!self)
		return E_OUTOFMEMORY;
	WindowsDuplicateString(name, &self->name);
	WindowsDuplicateString(owner_type.name, &self->owner_type);
	WindowsDuplicateString(type.name, &self->type.name);
	self->type.kind = type.kind;
	self->attached = attached;
	if ((self->metadata = found))
		reference(face_of(&found->base.base, 1));
	if (type.kind == KIND_PRIMITIVE) {
		UINT32 length = 0;
		const WCHAR *text = WindowsGetStringRawBuffer(type.name, &length);
		for (size_t index = 0; index < ARRAYSIZE(primitives); ++index)
			if (CompareStringOrdinal(text, (int)length, primitives[index].name, -1, FALSE) == CSTR_EQUAL)
				self->checked = primitives[index].type;
	}
	*out = face_of(&self->base, 0);
	return S_OK;
}

const WCHAR *property_type_name(IUnknown *given)
{
	struct property *property = property_from(given);
	return property ? WindowsGetStringRawBuffer(property->type.name, NULL) : NULL;
}

void property_hook(IUnknown *given, const struct property_hooks *hooks)
{
	struct property *property = property_from(given);
	if (property)
		property->hooks = hooks;
}

void property_inherit(IUnknown *given, enum inherited group)
{
	struct property *property = property_from(given);
	if (property)
		property->inherited = group;
}

IUnknown *property_builtin(const WCHAR *name, const WCHAR *type, INT32 type_kind, const WCHAR *owner_type, IInspectable *default_value,
	BOOL attached)
{
	HSTRING text = NULL;
	struct type_name property_type = {NULL, type_kind}, owner_name = {NULL, 1};
	void *metadata = NULL, *made = NULL;
	WindowsCreateString(name, (UINT32)lstrlenW(name), &text);
	WindowsCreateString(type, (UINT32)lstrlenW(type), &property_type.name);
	WindowsCreateString(owner_type, (UINT32)lstrlenW(owner_type), &owner_name.name);
	if (SUCCEEDED(make_metadata(default_value, NULL, NULL, NULL, NULL, &metadata)))
		register_property(text, property_type, owner_name, metadata, attached, &made);
	release(metadata);
	release(default_value);
	WindowsDeleteString(text);
	WindowsDeleteString(property_type.name);
	WindowsDeleteString(owner_name.name);
	return made;
}

static HRESULT WINAPI property_unset(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	*out = (IInspectable *)face_of(&unset_value, 0);
	return S_OK;
}

static HRESULT WINAPI property_register(void *iface, HSTRING name, struct type_name type, struct type_name owner_type, IUnknown *metadata,
	void **out)
{
	return register_property(name, type, owner_type, metadata, FALSE, out);
}

static HRESULT WINAPI property_register_attached(void *iface, HSTRING name, struct type_name type, struct type_name owner_type,
	IUnknown *metadata, void **out)
{
	return register_property(name, type, owner_type, metadata, TRUE, out);
}

TABLE(property_factory_table, 0, FACTORY);
TABLE(property_statics_table, 1, INSPECTABLE, (const void *)property_unset, (const void *)property_register,
	(const void *)property_register_attached);
static const struct face_iid property_class_iids[] = {{&iid_factory, 0}, {&iid_dependency_property_statics, 1}, {NULL, 0}};
static const struct kind property_class_kind = {"DependencyProperty", L"Windows.UI.Xaml.DependencyProperty", property_class_iids, NULL};
struct object dependency_property_class = {{property_factory_table.slots, property_statics_table.slots}, &property_class_kind, 1};

/* Values */

/* The PropertyType of a boxed value, or TYPE_INSPECTABLE for an object that is no box. */
static INT32 value_type(IInspectable *value, IUnknown **box)
{
	INT32 type = TYPE_INSPECTABLE;
	*box = NULL;
	if (value && SUCCEEDED(value->lpVtbl->QueryInterface(value, &iid_property_value, (void **)box)))
		((HRESULT (WINAPI *)(void *, INT32 *))method(*box, VALUE_TYPE))(*box, &type);
	return type;
}

/* Whether two values are the same for a change: the same object, or boxes of the same primitive value. */
static BOOL same_value(IInspectable *left, IInspectable *right)
{
	IUnknown *left_box, *right_box;
	BOOL equal = FALSE;
	if (left == right)
		return TRUE;
	if (!left || !right)
		return FALSE;
	const INT32 type = value_type(left, &left_box);
	if (type < TYPE_UINT8 || type > TYPE_GUID || type == TYPE_INSPECTABLE || type == TYPE_DATE_TIME || type == TYPE_TIME_SPAN ||
		value_type(right, &right_box) != type) {
		release(left_box);
		return FALSE;
	}
	if (type == TYPE_STRING) {
		HSTRING first = NULL, second = NULL;
		INT32 order = 1;
		if (SUCCEEDED(((HRESULT (WINAPI *)(void *, HSTRING *))method(left_box, getters[type]))(left_box, &first)) &&
			SUCCEEDED(((HRESULT (WINAPI *)(void *, HSTRING *))method(right_box, getters[type]))(right_box, &second)) &&
			SUCCEEDED(WindowsCompareStringOrdinal(first, second, &order)))
			equal = order == 0;
		WindowsDeleteString(first);
		WindowsDeleteString(second);
	} else {
		BYTE first[16] = {0}, second[16] = {0};
		equal = SUCCEEDED(((HRESULT (WINAPI *)(void *, void *))method(left_box, getters[type]))(left_box, first)) &&
			SUCCEEDED(((HRESULT (WINAPI *)(void *, void *))method(right_box, getters[type]))(right_box, second)) &&
			!memcmp(first, second, sizes[type]);
	}
	release(left_box);
	release(right_box);
	return equal;
}

/* Whether a property may hold a value. */
static BOOL fits(struct property *property, IInspectable *value)
{
	IUnknown *box;
	if (!property->checked)
		return TRUE;
	if (!value)
		return property->checked == TYPE_STRING;
	const INT32 type = value_type(value, &box);
	release(box);
	return type == property->checked;
}

/* DependencyObject */
struct slot {
	struct property *property;
	IInspectable *local, *made_default;
	BOOL has_local, has_default;
};

static struct dependency_object *dependency_of(void *iface) { return (struct dependency_object *)owner(iface); }

HRESULT dependency_open(struct dependency_object *self)
{
	self->thread = GetCurrentThreadId();
	return window_dispatcher(&self->dispatcher);
}

IInspectable *dependency_local(struct dependency_object *self, UINT32 index)
{
	return index < self->count && self->slots[index].has_local ? self->slots[index].local : NULL;
}

void dependency_close(struct dependency_object *self)
{
	for (UINT32 index = 0; index < self->count; ++index) {
		release(self->slots[index].local);
		release(self->slots[index].made_default);
		release(face_of(&self->slots[index].property->base, 0));
	}
	FREE(self->slots);
	self->slots = NULL;
	self->count = self->capacity = 0;
	release(self->dispatcher);
	self->dispatcher = NULL;
}

/* The slot of a property, made when asked for one that is missing; NULL when not found, or when it cannot be made. */
static struct slot *slot_of(struct dependency_object *self, struct property *property, BOOL add)
{
	for (UINT32 index = 0; index < self->count; ++index)
		if (self->slots[index].property == property)
			return &self->slots[index];
	if (!add)
		return NULL;
	if (self->count == self->capacity) {
		const UINT32 capacity = self->capacity ? self->capacity * 2 : 4;
		struct slot *grown = self->slots ? HeapReAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, self->slots, capacity * sizeof *grown)
			: ALLOC(capacity * sizeof *grown);
		if (!grown)
			return NULL;
		self->slots = grown;
		self->capacity = capacity;
	}
	struct slot *slot = &self->slots[self->count++];
	reference(face_of(&property->base, 0));
	slot->property = property;
	return slot;
}

/* The object's IDependencyObject, through the whole, as the senders of callbacks are given. */
static IUnknown *dependency_face(struct dependency_object *self)
{
	IUnknown *whole = composable_whole(&self->base), *face = NULL;
	whole->lpVtbl->QueryInterface(whole, &iid_dependency_object, (void **)&face);
	return face;
}

/* The effective value of a property, with a reference. */
static HRESULT effective(struct dependency_object *self, struct property *property, IInspectable **out)
{
	struct slot *slot = slot_of(self, property, FALSE);
	*out = NULL;
	if (slot && slot->has_local) {
		reference(*out = slot->local);
		return S_OK;
	}
	if (property->inherited && self->up)
		for (struct dependency_object *ancestor = self->up(self); ancestor; ancestor = ancestor->up ? ancestor->up(ancestor) : NULL)
			for (UINT32 index = 0; index < ancestor->count; ++index)
				if (ancestor->slots[index].has_local && ancestor->slots[index].property->inherited == property->inherited) {
					reference(*out = ancestor->slots[index].local);
					return S_OK;
				}
	struct metadata *metadata = property->metadata;
	if (!metadata)
		return S_OK;
	if (!metadata->make_default) {
		reference(*out = metadata->default_value);
		return S_OK;
	}
	if (!(slot = slot_of(self, property, TRUE)))
		return E_OUTOFMEMORY;
	if (!slot->has_default) {
		IInspectable *made = NULL;
		HRESULT result = ((HRESULT (WINAPI *)(void *, IInspectable **))method(metadata->make_default, 3))(metadata->make_default, &made);
		if (FAILED(result))
			return result;
		/* The callback may have added slots, which moves them. */
		slot = slot_of(self, property, FALSE);
		slot->made_default = made;
		slot->has_default = TRUE;
	}
	reference(*out = slot->made_default);
	return S_OK;
}

/* The arguments of a property's change. */
struct changed_arguments {
	struct object base;
	struct property *property;
	IInspectable *old_value, *new_value;
};

static void destroy_changed(struct object *base)
{
	struct changed_arguments *self = (struct changed_arguments *)base;
	release(face_of(&self->property->base, 0));
	release(self->old_value);
	release(self->new_value);
}

static struct changed_arguments *changed_of(void *iface) { return (struct changed_arguments *)owner(iface); }

static HRESULT WINAPI changed_property(void *iface, void **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = face_of(&changed_of(iface)->property->base, 0));
	return S_OK;
}

static HRESULT WINAPI changed_old(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = changed_of(iface)->old_value);
	return S_OK;
}

static HRESULT WINAPI changed_new(void *iface, IInspectable **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = changed_of(iface)->new_value);
	return S_OK;
}

TABLE(changed_table, 0, INSPECTABLE, (const void *)changed_property, (const void *)changed_old, (const void *)changed_new);
static const struct face_iid changed_iids[] = {{&iid_changed_arguments, 0}, {NULL, 0}};
static const struct kind changed_kind = {"DependencyPropertyChangedEventArgs", L"Windows.UI.Xaml.DependencyPropertyChangedEventArgs",
	changed_iids, destroy_changed};

HRESULT changed_arguments_make(IUnknown *given, IInspectable *old_value, IInspectable *new_value, IInspectable **out)
{
	static const void *const *const tables[] = {changed_table.slots};
	struct property *property = property_from(given);
	struct changed_arguments *arguments;
	*out = NULL;
	if (!property)
		return E_INVALIDARG;
	if (!(arguments = make(sizeof *arguments, &changed_kind, tables, 1)))
		return E_OUTOFMEMORY;
	reference(face_of(&property->base, 0));
	arguments->property = property;
	reference(arguments->old_value = old_value);
	reference(arguments->new_value = new_value);
	*out = (IInspectable *)face_of(&arguments->base, 0);
	return S_OK;
}

/* Tells the property's class, then its changed callback, of a change of its effective value; takes the references of both values. */
static void notify(struct dependency_object *self, struct property *property, IInspectable *old_value, IInspectable *new_value)
{
	static const void *const *const tables[] = {changed_table.slots};
	IUnknown *callback = property->metadata ? property->metadata->changed : NULL;
	struct changed_arguments *arguments = NULL;
	const BOOL changed = !same_value(old_value, new_value);
	if (changed && property->hooks && property->hooks->changed)
		property->hooks->changed(self, face_of(&property->base, 0), old_value, new_value);
	if (!callback || !changed || !(arguments = make(sizeof *arguments, &changed_kind, tables, 1))) {
		release(old_value);
		release(new_value);
		return;
	}
	reference(face_of(&property->base, 0));
	arguments->property = property;
	arguments->old_value = old_value;
	arguments->new_value = new_value;
	IUnknown *sender = dependency_face(self);
	reference(callback);
	((HRESULT (WINAPI *)(void *, void *, void *))method(callback, 3))(callback, sender, face_of(&arguments->base, 0));
	release(callback);
	release(sender);
	release(face_of(&arguments->base, 0));
}

/* The object and the property a method is called with, on the object's thread. */
static HRESULT object_and_property(void *iface, IUnknown *given, struct dependency_object **self, struct property **property)
{
	*self = dependency_of(iface);
	if (GetCurrentThreadId() != (*self)->thread)
		return RPC_E_WRONG_THREAD;
	return (*property = property_from(given)) ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI dependency_get(void *iface, IUnknown *given, IInspectable **out)
{
	struct dependency_object *self;
	struct property *property;
	if (!out)
		return E_POINTER;
	*out = NULL;
	HRESULT result = object_and_property(iface, given, &self, &property);
	return FAILED(result) ? result : effective(self, property, out);
}

HRESULT WINAPI dependency_clear(void *iface, IUnknown *given)
{
	struct dependency_object *self;
	struct property *property;
	IInspectable *old_value = NULL, *new_value = NULL;
	HRESULT result = object_and_property(iface, given, &self, &property);
	if (FAILED(result))
		return result;
	struct slot *slot = slot_of(self, property, FALSE);
	if (!slot || !slot->has_local)
		return S_OK;
	effective(self, property, &old_value);
	IInspectable *local = slot->local;
	slot->local = NULL;
	slot->has_local = FALSE;
	release(local);
	effective(self, property, &new_value);
	notify(self, property, old_value, new_value);
	return S_OK;
}

HRESULT WINAPI dependency_set(void *iface, IUnknown *given, IInspectable *value)
{
	struct dependency_object *self;
	struct property *property;
	IInspectable *old_value = NULL, *new_value = NULL;
	HRESULT result = object_and_property(iface, given, &self, &property);
	if (FAILED(result))
		return result;
	if (is_unset(value))
		return dependency_clear(iface, given);
	if (!fits(property, value))
		return E_INVALIDARG;
	if (property->hooks && property->hooks->accept && FAILED(result = property->hooks->accept(self, value)))
		return result;
	effective(self, property, &old_value);
	struct slot *slot = slot_of(self, property, TRUE);
	if (!slot) {
		release(old_value);
		return E_OUTOFMEMORY;
	}
	IInspectable *local = slot->local;
	reference(slot->local = value);
	slot->has_local = TRUE;
	release(local);
	reference(new_value = value);
	notify(self, property, old_value, new_value);
	return S_OK;
}

HRESULT WINAPI dependency_read_local(void *iface, IUnknown *given, IInspectable **out)
{
	struct dependency_object *self;
	struct property *property;
	if (!out)
		return E_POINTER;
	*out = NULL;
	HRESULT result = object_and_property(iface, given, &self, &property);
	if (FAILED(result))
		return result;
	struct slot *slot = slot_of(self, property, FALSE);
	if (slot && slot->has_local)
		reference(*out = slot->local);
	else
		*out = (IInspectable *)face_of(&unset_value, 0);
	return S_OK;
}

HRESULT WINAPI dependency_animation_base(void *iface, IUnknown *given, IInspectable **out) { return dependency_get(iface, given, out); }

HRESULT WINAPI dependency_get_dispatcher(void *iface, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = dependency_of(iface)->dispatcher);
	return S_OK;
}

static void destroy_dependency_object(struct object *base) { dependency_close((struct dependency_object *)base); }

TABLE(dependency_inner_table, 0, COMPOSED_INNER);
TABLE(dependency_table, 1, DEPENDENCY_OBJECT);
static const struct face_iid dependency_iids[] = {{&iid_dependency_object, 1}, {NULL, 0}};
static const struct kind dependency_kind = {"DependencyObject", L"Windows.UI.Xaml.DependencyObject", dependency_iids,
	destroy_dependency_object};

static HRESULT WINAPI dependency_create(void *iface, IInspectable *outer, IInspectable **inner, void **out)
{
	static const void *const *const tables[] = {dependency_inner_table.slots, dependency_table.slots};
	if (!out || (outer && !inner))
		return E_INVALIDARG;
	*out = NULL;
	struct dependency_object *self = make(sizeof *self, &dependency_kind, tables, 2);
	if (!self)
		return E_OUTOFMEMORY;
	HRESULT result = dependency_open(self);
	if (FAILED(result)) {
		release(face_of(&self->base.base, 0));
		return result;
	}
	return composable_hand_out(&self->base, outer, inner, out, 1);
}

static HRESULT WINAPI dependency_activate(void *iface, IInspectable **out) { return dependency_create(iface, NULL, NULL, (void **)out); }

TABLE(dependency_factory_table, 0, INSPECTABLE, (const void *)dependency_activate);
TABLE(dependency_composer_table, 1, INSPECTABLE, (const void *)dependency_create);
static const struct face_iid dependency_class_iids[] = {{&iid_factory, 0}, {&iid_dependency_object_factory, 1}, {NULL, 0}};
static const struct kind dependency_class_kind = {"DependencyObject", L"Windows.UI.Xaml.DependencyObject", dependency_class_iids, NULL};
struct object dependency_object_class = {{dependency_factory_table.slots, dependency_composer_table.slots}, &dependency_class_kind, 1};
