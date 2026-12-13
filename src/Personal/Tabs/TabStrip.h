#pragma once

#include <windows.h>

struct TabBarLayout {
	int first, visible, count, width, height, inset;
	RECT overflow;
	RECT addButton;

	RECT ItemRect(int index) const noexcept {
		const int left = inset + (index - first) * width;
		return {left, 0, left + width, height};
	}
	int TabClipRight() const noexcept {
		return addButton.right > addButton.left ? addButton.left : overflow.left;
	}
	int HitTab(POINT point) const noexcept;
};

int TabBar_Height() noexcept;
TabBarLayout TabBar_GetLayout(HWND tabBar) noexcept;
int TabBar_HitButton(const TabBarLayout &layout, POINT point, int &index) noexcept;
bool TabBar_Scroll(HWND tabBar, int steps) noexcept;
void TabBar_EnsureVisible(HWND tabBar, int index) noexcept;
void TabBar_UpdateLayout(HWND tabBar) noexcept;
COLORREF TabBar_StripBackgroundColor() noexcept;
void TabBar_DrawItem(HWND tabBar, const DRAWITEMSTRUCT *item, bool pinned, bool flashPin, bool hoveredTab, int hoveredButton, int pressedButton) noexcept;
