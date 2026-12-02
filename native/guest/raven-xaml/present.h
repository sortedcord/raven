/* SPDX-License-Identifier: MIT
 * See LICENSES/MIT.txt.
 */
/* present.c, which declares the composition types its own way: a swap chain shown over a window's client area, or none (null); the
 * visual follows the client area's size when told. */
#ifndef RAVEN_XAML_PRESENT_H
#define RAVEN_XAML_PRESENT_H

HRESULT present_swap_chain(HWND window, IUnknown *swap_chain);
void present_resize(HWND window);

#endif
