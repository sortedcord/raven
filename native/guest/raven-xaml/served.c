/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The dependency properties xaml_served.h declares for the classes served.txt lists: each registered once, with its type and the default
 * served.txt gives as the documentation states it, made from its text as markup would make it (convert.c), and the identifiers and targets
 * their accessors use. */
#include "xaml.h"

BOOL served_register(const WCHAR *owner, const struct served_property *info, size_t count, IUnknown **out)
{
	for (size_t index = 0; index < count; ++index) {
		IInspectable *value = NULL;
		if (info[index].value && FAILED(convert_text(info[index].type, info[index].value, &value)))
			return FALSE;
		if (!(out[index] = property_builtin(info[index].name, info[index].type, info[index].kind, owner, value, info[index].attached)))
			return FALSE;
	}
	return TRUE;
}

HRESULT served_identifier(IUnknown *property, IUnknown **out)
{
	if (!out)
		return E_POINTER;
	reference(*out = property);
	return S_OK;
}

/* The IDependencyObject of an attached property's target, without a reference: the target's own object holds it. A target that is not a
 * dependency object of this component gives NULL, which the accessors refuse. */
void *served_target(IUnknown *target)
{
	IUnknown *face = NULL;
	if (!target || FAILED(target->lpVtbl->QueryInterface(target, &iid_dependency_object, (void **)&face)))
		return NULL;
	release(face);
	return face;
}
