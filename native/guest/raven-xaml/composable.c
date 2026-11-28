/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* Composition, by which an app's classes derive from XAML's: the app's object is the outer one and holds this component's, the inner
 * one. The inner object answers QueryInterface for itself, at its face 0. Its other interfaces pass their reference counts and queries to
 * the outer object, which answers for the whole, as do GetIids, GetRuntimeClassName and GetTrustLevel: the class of the whole is the
 * app's. Without an outer object, an object stands alone and its faces count on itself. */
#include "xaml.h"

const void *const composed_inspectable[6] = {COMPOSED};

IUnknown *composable_whole(struct composable *self) { return self->outer ? self->outer : (IUnknown *)face_of(&self->base, 0); }

static struct composable *composable_of(void *iface) { return (struct composable *)owner(iface); }

HRESULT WINAPI composable_query(void *iface, REFIID iid, void **out)
{
	IUnknown *whole = composable_whole(composable_of(iface));
	return whole->lpVtbl->QueryInterface(whole, iid, out);
}

ULONG WINAPI composable_reference(void *iface)
{
	IUnknown *whole = composable_whole(composable_of(iface));
	return whole->lpVtbl->AddRef(whole);
}

ULONG WINAPI composable_release(void *iface)
{
	IUnknown *whole = composable_whole(composable_of(iface));
	return whole->lpVtbl->Release(whole);
}

/* The whole's IInspectable, which the outer object answers itself. */
static IInspectable *inspect_whole(struct composable *self)
{
	IInspectable *whole = NULL;
	self->outer->lpVtbl->QueryInterface(self->outer, &iid_inspectable, (void **)&whole);
	return whole;
}

HRESULT WINAPI composable_iids(void *iface, ULONG *count, IID **iids)
{
	struct composable *self = composable_of(iface);
	IInspectable *whole = self->outer ? inspect_whole(self) : NULL;
	if (!self->outer)
		return object_iids(iface, count, iids);
	if (!whole)
		return E_NOINTERFACE;
	HRESULT result = whole->lpVtbl->GetIids(whole, count, iids);
	whole->lpVtbl->Release(whole);
	return result;
}

HRESULT WINAPI composable_name(void *iface, HSTRING *name)
{
	struct composable *self = composable_of(iface);
	IInspectable *whole = self->outer ? inspect_whole(self) : NULL;
	if (!self->outer)
		return object_name(iface, name);
	if (!whole)
		return E_NOINTERFACE;
	HRESULT result = whole->lpVtbl->GetRuntimeClassName(whole, name);
	whole->lpVtbl->Release(whole);
	return result;
}

HRESULT WINAPI composable_trust(void *iface, TrustLevel *level)
{
	struct composable *self = composable_of(iface);
	IInspectable *whole = self->outer ? inspect_whole(self) : NULL;
	if (!self->outer)
		return object_trust(iface, level);
	if (!whole)
		return E_NOINTERFACE;
	HRESULT result = whole->lpVtbl->GetTrustLevel(whole, level);
	whole->lpVtbl->Release(whole);
	return result;
}

/* An interface other than the inner object's own is counted on the outer object, as each of those interfaces counts its references
 * there. */
HRESULT WINAPI composable_inner_query(void *iface, REFIID iid, void **out)
{
	struct composable *self = composable_of(iface);
	HRESULT result = object_query(iface, iid, out);
	if (SUCCEEDED(result) && self->outer && *out != face_of(&self->base, 0)) {
		InterlockedDecrement(&self->base.refs);
		self->outer->lpVtbl->AddRef(self->outer);
	}
	return result;
}

HRESULT composable_hand_out(struct composable *self, IInspectable *outer, IInspectable **inner, void **instance, size_t face)
{
	self->outer = (IUnknown *)outer;
	if (outer) {
		/* The one reference make gave is the outer object's, through the inner face; the instance counts on the outer object. */
		*inner = (IInspectable *)face_of(&self->base, 0);
		outer->lpVtbl->AddRef(outer);
	} else if (inner) {
		*inner = NULL;
	}
	*instance = face_of(&self->base, face);
	return S_OK;
}
