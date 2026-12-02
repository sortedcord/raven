/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The live tree of XAML elements: the window's content and everything under it, and the Loaded and Unloaded events of its elements.
 *
 * - An element is live while it is the window's content or the child of a live element. Elements enter the live tree parent first, then
 *   their children in order, and leave it the same way, as in WinUI.
 * - Loaded is raised on the window's thread after the change that made an element live, on the dispatcher's next turn rather than from
 *   inside the call that made it live: on Windows it comes with the next frame. Unloaded is raised the same way for an element that left
 *   the tree after Loaded was raised on it. An element that enters and leaves again before its turn hears neither.
 * - Neither event is routed: each is raised on the element itself, with the element as sender and arguments whose OriginalSource is null,
 *   as documented. Changes a handler makes are heard of in the same turn, as WinUI raises the Loaded events that loading adds.
 * - A Loaded handler added to an element that is already loaded is not called until the element is loaded again.
 * - Loaded is the last step for now: there is no layout before it, and no templates to apply. */
#include "xaml.h"
#include "xaml_tables.h"

/* Windows.UI.Core.DispatchedHandler */
static const IID iid_dispatched_handler = {0xd1f276c4, 0x98d8, 0x4636, {0xbf, 0x49, 0xeb, 0x79, 0x50, 0x75, 0x48, 0xe9}};

/* ICoreDispatcher.RunAsync */
#define DISPATCHER_RUN 8
#define PRIORITY_NORMAL 0

/* Asks the dispatcher of the window's thread to run the work on its next turn. */
static HRESULT run_on_dispatcher(IUnknown *work)
{
	IUnknown *dispatcher = NULL, *action = NULL;
	HRESULT result = window_dispatcher(&dispatcher);
	if (SUCCEEDED(result))
		result = ((HRESULT (WINAPI *)(void *, INT32, IUnknown *, IUnknown **))method(dispatcher, DISPATCHER_RUN))(dispatcher, PRIORITY_NORMAL,
			work, &action);
	release(action);
	release(dispatcher);
	return result;
}

/* An event waiting for the dispatcher's turn: the element, held through its whole, and whether it is Loaded or Unloaded. */
struct pending {
	struct element *element;
	IUnknown *whole;
	size_t event;
};

static struct pending *queue;
static UINT32 queued, queue_capacity, queue_next;
static BOOL turn_asked, raising;
static struct object *turn;

/* Windows.UI.Xaml.RoutedEventArgs of Loaded and Unloaded, whose OriginalSource is null. */
static HRESULT WINAPI original_source(void *iface, IInspectable **out) { return answer_null((void **)out); }

static void destroy_arguments(struct object *base) {}
TABLE(arguments_table, 0, INSPECTABLE, (const void *)original_source);
static const struct face_iid arguments_iids[] = {{&iid_IRoutedEventArgs, 0}, {NULL, 0}};
static const struct kind arguments_kind = {"RoutedEventArgs", L"Windows.UI.Xaml.RoutedEventArgs", arguments_iids, destroy_arguments};

static void raise_queued(void)
{
	static const void *const *const tables[] = {arguments_table.slots};
	struct object *arguments = make(sizeof *arguments, &arguments_kind, tables, 1);
	raising = TRUE;
	/* Handlers may change the tree, and so add to the queue, while it is read. */
	while (queue_next < queued) {
		struct pending entry = queue[queue_next++];
		if (!entry.element)
			continue;
		if (entry.event == ELEMENT_LOADED) {
			entry.element->loading = FALSE;
			entry.element->loaded = TRUE;
		}
		if (arguments)
			element_raise(entry.element, entry.event, (IInspectable *)face_of(arguments, 0));
		release(entry.whole);
	}
	queued = queue_next = 0;
	raising = FALSE;
	if (arguments)
		release(face_of(arguments, 0));
}

/* The dispatcher's turn. */
static HRESULT WINAPI turn_invoke(void *iface)
{
	turn_asked = FALSE;
	raise_queued();
	return S_OK;
}

static void destroy_turn(struct object *base) {}
TABLE(turn_table, 0, UNKNOWN, (const void *)turn_invoke);
static const struct face_iid turn_iids[] = {{&iid_dispatched_handler, 0}, {NULL, 0}};
static const struct kind turn_kind = {"XAML tree events", L"", turn_iids, destroy_turn};

static void enqueue(struct element *element, size_t event)
{
	if (queued == queue_capacity) {
		const UINT32 capacity = queue_capacity ? queue_capacity * 2 : 16;
		struct pending *grown = queue ? HeapReAlloc(GetProcessHeap(), 0, queue, capacity * sizeof *grown) : ALLOC(capacity * sizeof *grown);
		if (!grown) {
			trace(event == ELEMENT_LOADED ? "Loaded" : "Unloaded", ": no memory to raise the event");
			return;
		}
		queue = grown;
		queue_capacity = capacity;
	}
	IUnknown *whole = composable_whole(&element->base.base);
	reference(whole);
	queue[queued++] = (struct pending){element, whole, event};
	if (event == ELEMENT_LOADED)
		element->loading = TRUE;
	if (raising || turn_asked)
		return;
	if (!turn) {
		static const void *const *const tables[] = {turn_table.slots};
		turn = make(sizeof *turn, &turn_kind, tables, 1);
	}
	if (turn && SUCCEEDED(run_on_dispatcher(face_of(turn, 0))))
		turn_asked = TRUE;
	else
		trace("Loaded and Unloaded", ": the window's dispatcher cannot run them");
}

static void drop_loading(struct element *element)
{
	for (UINT32 index = queue_next; index < queued; ++index)
		if (queue[index].element == element && queue[index].event == ELEMENT_LOADED) {
			queue[index].element = NULL;
			release(queue[index].whole);
		}
	element->loading = FALSE;
}

static void enter(struct element *element, void *context);
static void leave(struct element *element, void *context);

/* Every child of an element: a panel's children in order, then the elements its properties hold as their content. */
static void each_child(struct element *self, void (*visit)(struct element *child, void *context), void *context)
{
	if (self->children)
		panel_each_child(self->children, visit, context);
	for (UINT32 index = 0; index < self->base.count; ++index) {
		struct element *child = element_from((IUnknown *)dependency_local(&self->base, index));
		if (child && child->parent == self)
			visit(child, context);
	}
}

static void enter(struct element *element, void *context)
{
	if (element->live)
		return;
	element->live = TRUE;
	enqueue(element, ELEMENT_LOADED);
	each_child(element, enter, context);
}

static void leave(struct element *element, void *context)
{
	if (!element->live)
		return;
	element->live = FALSE;
	if (element->loading)
		drop_loading(element);
	if (element->loaded) {
		element->loaded = FALSE;
		enqueue(element, ELEMENT_UNLOADED);
	}
	each_child(element, leave, context);
}

void element_adopt(struct element *parent, struct element *child)
{
	child->parent = parent;
	child->next_sibling = parent->first_child;
	parent->first_child = child;
	if (parent->live)
		enter(child, NULL);
}

void element_orphan(struct element *parent, struct element *child)
{
	if (child->parent != parent)
		return;
	struct element **link = &parent->first_child;
	while (*link != child)
		link = &(*link)->next_sibling;
	*link = child->next_sibling;
	child->next_sibling = NULL;
	child->parent = NULL;
	leave(child, NULL);
}

void element_root(struct element *old_root, struct element *new_root)
{
	if (old_root == new_root)
		return;
	if (old_root)
		leave(old_root, NULL);
	if (new_root)
		enter(new_root, NULL);
}
