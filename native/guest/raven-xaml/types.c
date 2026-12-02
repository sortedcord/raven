/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The types XAML markup knows: the classes of Windows.UI.Xaml listed in types.txt and those they derive from, with their members and the
 * enumerations their values may be, from Microsoft's Windows metadata (xaml_types.h, written by scripts/generate-xaml-types.py).
 *
 * - Markup names a class of the XAML presentation namespace by its name alone. That namespace stands for Windows.UI.Xaml and the
 *   namespaces under it that hold the classes markup makes, as the documentation of XAML namespaces describes it; the first of them that
 *   has the name gives the class.
 * - A member is found on the class or on a class it derives from, the nearest first, by its exact name.
 * - The DependencyProperty of a member comes from the activation factory of the class that declares it, through the statics interface
 *   the metadata names, as any caller of that class gets it. It is asked for once and held for the life of the library. A class this
 *   component does not serve, or a statics interface it does not answer, gives the error of the failed call. */
#include "xaml.h"
#include <roapi.h>
#include "xaml_types.h"

#define CLASSES (sizeof xaml_classes / sizeof *xaml_classes)
#define MEMBERS (sizeof xaml_members / sizeof *xaml_members)

static const WCHAR *const presentation_namespaces[] = {L"Windows.UI.Xaml.", L"Windows.UI.Xaml.Controls.", L"Windows.UI.Xaml.Controls.Primitives.",
	L"Windows.UI.Xaml.Media.", L"Windows.UI.Xaml.Media.Animation.", L"Windows.UI.Xaml.Media.Imaging.", L"Windows.UI.Xaml.Media.Media3D.",
	L"Windows.UI.Xaml.Shapes.", L"Windows.UI.Xaml.Documents.", L"Windows.UI.Xaml.Input.", L"Windows.UI.Xaml.Data.",
	L"Windows.UI.Xaml.Navigation.", L"Windows.UI.Xaml.Automation."};

static IUnknown *properties[MEMBERS];

const struct xaml_class *type_named(const WCHAR *full_name, UINT32 length)
{
	for (size_t index = 0; index < CLASSES; ++index)
		if (same_text(full_name, (int)length, xaml_classes[index].name, -1, FALSE))
			return &xaml_classes[index];
	return NULL;
}

const struct xaml_class *type_of_markup(const WCHAR *local_name)
{
	const int length = lstrlenW(local_name);
	for (size_t space = 0; space < ARRAYSIZE(presentation_namespaces); ++space) {
		const int prefix = lstrlenW(presentation_namespaces[space]);
		for (size_t index = 0; index < CLASSES; ++index) {
			const WCHAR *name = xaml_classes[index].name;
			if (same_text(name, prefix, presentation_namespaces[space], prefix, FALSE) && same_text(name + prefix, -1, local_name, length, FALSE))
				return &xaml_classes[index];
		}
	}
	return NULL;
}

const struct xaml_class *type_base(const struct xaml_class *type)
{
	return type && type->base >= 0 ? &xaml_classes[type->base] : NULL;
}

BOOL type_is(const struct xaml_class *type, const WCHAR *full_name)
{
	for (; type; type = type_base(type))
		if (!lstrcmpW(type->name, full_name))
			return TRUE;
	return FALSE;
}

const struct xaml_member *type_member(const struct xaml_class *type, const WCHAR *name, const struct xaml_class **owner)
{
	for (; type; type = type_base(type))
		for (UINT16 index = type->first; index < type->first + type->count; ++index)
			if (!lstrcmpW(xaml_members[index].name, name)) {
				if (owner)
					*owner = type;
				return &xaml_members[index];
			}
	return NULL;
}

const WCHAR *type_content(const struct xaml_class *type)
{
	for (; type; type = type_base(type))
		if (type->content)
			return type->content;
	return NULL;
}

HRESULT member_property(const struct xaml_class *owner, const struct xaml_member *member, IUnknown **out)
{
	*out = NULL;
	if (!member->statics)
		return E_INVALIDARG;
	IUnknown **held = &properties[member - xaml_members];
	if (!*held) {
		HSTRING name = NULL;
		IUnknown *statics = NULL, *made = NULL;
		IActivationFactory *factory = NULL;
		HRESULT result = WindowsCreateString(owner->name, (UINT32)lstrlenW(owner->name), &name);
		if (SUCCEEDED(result) && SUCCEEDED(own_factory(name, &factory))) {
			result = factory->lpVtbl->QueryInterface(factory, member->statics, (void **)&statics);
		} else if (SUCCEEDED(result))
			result = RoGetActivationFactory(name, member->statics, (void **)&statics);
		WindowsDeleteString(name);
		if (SUCCEEDED(result))
			result = ((HRESULT (WINAPI *)(void *, IUnknown **))method(statics, member->identifier))(statics, &made);
		release(statics);
		if (FAILED(result))
			return result;
		if (!made)
			return E_UNEXPECTED;
		if (InterlockedCompareExchangePointer((void **)held, made, NULL))
			release(made);
	}
	reference(*out = *held);
	return S_OK;
}

const struct xaml_enum *enum_named(const WCHAR *full_name)
{
	for (size_t index = 0; index < sizeof xaml_enums / sizeof *xaml_enums; ++index)
		if (!lstrcmpW(xaml_enums[index].name, full_name))
			return &xaml_enums[index];
	return NULL;
}

const struct xaml_enum_value *enum_values(const struct xaml_enum *type) { return &xaml_enum_values[type->first]; }
