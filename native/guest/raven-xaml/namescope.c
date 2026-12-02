/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* A loaded component defines a scope; merely constructing a Page or UserControl within the same document does not. Walk the actual
 * parent/child links so that removing, replacing or moving content does not leave a name registered against its former owner. */
#include "xaml.h"

static struct element *scope_of(struct element *element)
{
	while (element->parent && !element->document_root)
		element = element->parent;
	return element;
}

/* Preorder within root. A nested component's own document (or the subtree being replaced) is not part of this scope. */
static struct element *following(struct element *root, struct element *at, BOOL descend)
{
	if (descend && at->first_child)
		return at->first_child;
	while (at != root && !at->next_sibling)
		at = at->parent;
	return at == root ? NULL : at->next_sibling;
}

static struct element *lookup_text(struct element *root, const WCHAR *raw, UINT32 length, struct element *skip)
{
	if (!length)
		return NULL;
	for (struct element *at = root; at;) {
		BOOL member = at != skip && (at == root || !at->document_root);
		if (member && at->scope_length && same_text(raw, (int)length, at->scope_raw, (int)at->scope_length, FALSE))
			return at;
		at = following(root, at, member);
	}
	return NULL;
}

static struct element *lookup(struct element *root, HSTRING name, struct element *skip)
{
	UINT32 length = 0;
	const WCHAR *raw = WindowsGetStringRawBuffer(name, &length);
	return lookup_text(root, raw, length, skip);
}

HRESULT WINAPI element_find_name(void *iface, HSTRING name, IInspectable **out)
{
	struct element *self = (struct element *)owner(iface);
	if (!out)
		return E_POINTER;
	*out = NULL;
	if (GetCurrentThreadId() != self->base.thread)
		return RPC_E_WRONG_THREAD;
	struct element *found = lookup(scope_of(self), name, NULL);
	if (!found)
		return S_OK;
	IUnknown *whole = composable_whole(&found->base.base);
	return whole->lpVtbl->QueryInterface(whole, &iid_inspectable, (void **)out);
}

HRESULT names_can_rename(struct element *self, HSTRING name)
{
	struct element *found = lookup(scope_of(self), name, NULL);
	return found && found != self ? E_INVALIDARG : S_OK;
}

/* Called before changing either owner's tree. Both subtrees already have unique names internally, so only check for collisions between
 * them. SetAt and Content replacement can reuse a name from the outgoing subtree. */
HRESULT names_can_attach(struct element *parent, struct element *child, struct element *replaced)
{
	if (parent->base.thread != child->base.thread)
		return RPC_E_WRONG_THREAD;
	for (struct element *at = parent; at; at = at->parent)
		if (at == child)
			return E_INVALIDARG;
	struct element *root = scope_of(parent);
	for (struct element *at = child; at; at = following(child, at, !at->document_root))
		if (!at->document_root && lookup_text(root, at->scope_raw, at->scope_length, replaced))
			return E_INVALIDARG;
	return S_OK;
}
