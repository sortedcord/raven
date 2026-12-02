/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* The swap chain of a SwapChainBackgroundPanel, shown over the window's client area through Windows.UI.Composition (raven-composition),
 * which takes each frame the swap chain presents. As the documentation of SwapChainBackgroundPanel says, there is one swap chain per
 * window and transforms do not apply to it: it fills the client area, behind any other content. This file declares the composition
 * types through the Windows SDK's headers, apart from the rest of the component, which declares the Windows Runtime its own way. */
#define INITGUID
#define CINTERFACE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winstring.h>
#include <activation.h>
#include <roapi.h>
#include <dxgi1_2.h>
#include <windows.ui.composition.h>
#include <windows.ui.composition.interop.h>
#include "../raven-composition/composition_interfaces.h"
#include "present.h"

typedef __x_ABI_CWindows_CUI_CComposition_CICompositor compositor_t;
typedef __x_ABI_CWindows_CUI_CComposition_CICompositorInterop compositor_interop_t;
typedef __x_ABI_CWindows_CUI_CComposition_CICompositionTarget target_t;
typedef __x_ABI_CWindows_CUI_CComposition_CIVisual visual_t;

typedef struct {
	const ICompositorDesktopInteropVtbl *lpVtbl;
} desktop_interop;

static compositor_t *compositor;
static compositor_interop_t *interop;
static desktop_interop *desktop;
static IInspectable *window_target;
static target_t *target;
static visual_t *visual;
static HWND shown_in;

static HRESULT start_compositor(void)
{
	static const WCHAR name[] = L"Windows.UI.Composition.Compositor";
	HSTRING_HEADER header;
	HSTRING class_name;
	IInspectable *object = NULL;
	if (compositor)
		return S_OK;
	HRESULT result = WindowsCreateStringReference(name, ARRAYSIZE(name) - 1, &header, &class_name);
	if (SUCCEEDED(result))
		result = RoActivateInstance(class_name, &object);
	if (FAILED(result))
		return result;
	if (FAILED(result = IInspectable_QueryInterface(object, &IID___x_ABI_CWindows_CUI_CComposition_CICompositor, (void **)&compositor)) ||
		FAILED(result = IInspectable_QueryInterface(object, &IID___x_ABI_CWindows_CUI_CComposition_CICompositorInterop, (void **)&interop)) ||
		FAILED(result = IInspectable_QueryInterface(object, &IID_ICompositorDesktopInterop, (void **)&desktop))) {
		if (compositor)
			compositor->lpVtbl->Release(compositor);
		if (interop)
			interop->lpVtbl->Release(interop);
		compositor = NULL;
		interop = NULL;
	}
	IInspectable_Release(object);
	return result;
}

static void size_visual(HWND window)
{
	RECT client;
	if (visual && GetClientRect(window, &client)) {
		__x_ABI_CWindows_CFoundation_CNumerics_CVector2 size = {(float)(client.right - client.left), (float)(client.bottom - client.top)};
		visual->lpVtbl->put_Size(visual, size);
	}
}

HRESULT present_swap_chain(HWND window, IUnknown *swap_chain)
{
	__x_ABI_CWindows_CUI_CComposition_CICompositionSurface *surface = NULL;
	__x_ABI_CWindows_CUI_CComposition_CICompositionSurfaceBrush *surface_brush = NULL;
	__x_ABI_CWindows_CUI_CComposition_CICompositionBrush *brush = NULL;
	__x_ABI_CWindows_CUI_CComposition_CISpriteVisual *sprite = NULL;
	visual_t *made = NULL;
	HRESULT result;
	if (!window)
		return E_INVALIDARG;
	if (!swap_chain) {
		if (target)
			target->lpVtbl->put_Root(target, NULL);
		if (visual)
			visual->lpVtbl->Release(visual);
		visual = NULL;
		return S_OK;
	}
	if (FAILED(result = start_compositor()))
		return result;
	if (shown_in != window) {
		if (target)
			target->lpVtbl->Release(target);
		if (window_target)
			IInspectable_Release(window_target);
		target = NULL;
		window_target = NULL;
		if (FAILED(result = desktop->lpVtbl->CreateDesktopWindowTarget(desktop, window, FALSE, (void **)&window_target)) ||
			FAILED(result = IInspectable_QueryInterface(window_target, &IID___x_ABI_CWindows_CUI_CComposition_CICompositionTarget,
				(void **)&target)))
			return result;
		shown_in = window;
	}
	if (SUCCEEDED(result = interop->lpVtbl->CreateCompositionSurfaceForSwapChain(interop, swap_chain, &surface)) &&
		SUCCEEDED(result = compositor->lpVtbl->CreateSurfaceBrushWithSurface(compositor, surface, &surface_brush)) &&
		SUCCEEDED(result = surface_brush->lpVtbl->QueryInterface(surface_brush, &IID___x_ABI_CWindows_CUI_CComposition_CICompositionBrush,
			(void **)&brush)) &&
		SUCCEEDED(result = compositor->lpVtbl->CreateSpriteVisual(compositor, &sprite)) &&
		SUCCEEDED(result = sprite->lpVtbl->put_Brush(sprite, brush)) &&
		SUCCEEDED(result = sprite->lpVtbl->QueryInterface(sprite, &IID___x_ABI_CWindows_CUI_CComposition_CIVisual, (void **)&made)) &&
		SUCCEEDED(result = target->lpVtbl->put_Root(target, made))) {
		if (visual)
			visual->lpVtbl->Release(visual);
		visual = made;
		made = NULL;
		size_visual(window);
	}
	if (made)
		made->lpVtbl->Release(made);
	if (sprite)
		sprite->lpVtbl->Release(sprite);
	if (brush)
		brush->lpVtbl->Release(brush);
	if (surface_brush)
		surface_brush->lpVtbl->Release(surface_brush);
	if (surface)
		surface->lpVtbl->Release(surface);
	return result;
}

void present_resize(HWND window)
{
	if (window == shown_in)
		size_visual(window);
}
