// This file is part of Notepad4 TxtSyntax.
// See License.txt for details about distribution and modification.

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"
#include "Styles.h"
#include "Personal/Theme/PersonalThemes.h"
#include "TabStrip.h"

static int firstVisibleTab;

static int Scale(int value) noexcept {
	return MulDiv(value, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI);
}

int TabBar_Height() noexcept {
	return Scale(26);
}

static void TabBar_ButtonRects(const RECT &item, RECT &pin, RECT &close) noexcept {
	const int edge = Scale(2);
	const int buttonWidth = std::min<int>(Scale(20), std::max(0L, (item.right - item.left - 2 * edge) / 2));
	close = {item.right - buttonWidth - edge, item.top + edge, item.right - edge, item.bottom - edge};
	pin = {close.left - buttonWidth, close.top, close.left, close.bottom};
}

int TabBarLayout::HitTab(POINT point) const noexcept {
	if (!visible || point.x < inset || point.y < 0 || point.y >= height || point.x >= TabClipRight()) return -1;
	const int index = (point.x - inset) / width;
	return index < visible ? first + index : -1;
}

int TabBar_HitButton(const TabBarLayout &layout, POINT point, int &index) noexcept {
	index = layout.HitTab(point);
	if (index < 0) return 0;
	RECT pin{}, close{};
	TabBar_ButtonRects(layout.ItemRect(index), pin, close);
	if (PtInRect(&close, point)) return 2;
	if (PtInRect(&pin, point)) return 1;
	return 0;
}

TabBarLayout TabBar_GetLayout(HWND tabBar) noexcept {
	RECT client{};
	GetClientRect(tabBar, &client);
	const int count = TabCtrl_GetItemCount(tabBar);
	const int inset = Scale(2);
	const int minimum = Scale(106);
	const int maximum = Scale(176);
	const int available = std::max(0, static_cast<int>(client.right) - 2 * inset);
	const int addWidth = available > Scale(26) ? Scale(26) : 0;
	const int tabBudget = available - addWidth;
	const bool overflow = count > 1 && tabBudget / count < minimum;
	const int overflowWidth = overflow ? std::min(tabBudget, Scale(38)) : 0;
	const int tabSpace = tabBudget - overflowWidth;
	const int visible = tabSpace >= minimum ? std::min(count, tabSpace / minimum) : (tabSpace > 0 && count > 0 ? 1 : 0);
	const int width = visible ? std::min(maximum, tabSpace / visible) : 0;
	const int first = std::clamp(firstVisibleTab, 0, count - visible);
	const RECT overflowRect{client.right - overflowWidth, 0, client.right, client.bottom};
	const int addLeft = overflow ? (overflowRect.left - addWidth) : (inset + visible * width);
	const RECT addRect{addLeft, 0, addLeft + addWidth, client.bottom};
	return {first, visible, count, width, static_cast<int>(client.bottom), inset, overflowRect, addRect};
}

bool TabBar_Scroll(HWND tabBar, int steps) noexcept {
	const auto layout = TabBar_GetLayout(tabBar);
	firstVisibleTab = std::clamp(layout.first + steps, 0, layout.count - layout.visible);
	if (firstVisibleTab == layout.first) return false;
	InvalidateRect(tabBar, nullptr, FALSE);
	return true;
}

void TabBar_EnsureVisible(HWND tabBar, int index) noexcept {
	const auto layout = TabBar_GetLayout(tabBar);
	if (index >= 0 && layout.visible) {
		firstVisibleTab = std::clamp(layout.first, std::max(0, index - layout.visible + 1), index);
	}
	InvalidateRect(tabBar, nullptr, FALSE);
}

void TabBar_UpdateLayout(HWND tabBar) noexcept {
	if (!tabBar) return;
	// Keep the native control for item metadata and selection. The strip owns its viewport.
	if (HWND arrows = FindWindowExW(tabBar, nullptr, UPDOWN_CLASSW, nullptr)) ShowWindow(arrows, SW_HIDE);
	TabBar_EnsureVisible(tabBar, TabCtrl_GetCurSel(tabBar));
}

static void PaintButton(HDC dc, RECT bounds, COLORREF back, COLORREF accent, bool hovered, bool pressed, bool flashing) noexcept {
	if (!hovered && !pressed && !flashing) return;
	InflateRect(&bounds, -Scale(2), -Scale(2));
	const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
	SetDCBrushColor(dc, Chrome_MixColor(back, accent, pressed || flashing ? 42 : 28));
	FillRect(dc, &bounds, brush);
	SetDCBrushColor(dc, Chrome_MixColor(back, accent, 60));
	FrameRect(dc, &bounds, brush);
}

COLORREF TabBar_StripBackgroundColor() noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (shell.active) {
		return shell.chromeBack;
	}
	const COLORREF editorBack = SciCall_StyleGetBack(STYLE_DEFAULT);
	if (PersonalTheme_IsDark()) {
		return Chrome_MixColor(editorBack, RGB(0, 0, 0), 34);
	}
	// 浅色主题跟随编辑器画布微压暗，避免 Solarized Light 等暖色主题出现冷灰断层。
	return Chrome_MixColor(editorBack, RGB(0, 0, 0), 9);
}

void TabBar_DrawItem(HWND tabBar, const DRAWITEMSTRUCT *item, bool pinned, bool flashPin, bool hoveredTab, int hoveredButton, int pressedButton) noexcept {
	const bool selected = (item->itemState & ODS_SELECTED) != 0;
	const bool dark = PersonalTheme_IsDark();
	const auto colors = PersonalTheme_DialogColors();
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	const COLORREF editorBack = SciCall_StyleGetBack(STYLE_DEFAULT);
	const COLORREF strip = TabBar_StripBackgroundColor();
	const COLORREF baseText = shell.active ? shell.chromeText : colors.text;
	const COLORREF background = selected ? editorBack : hoveredTab ? Chrome_MixColor(strip, editorBack, dark ? 55 : 60) : strip;
	const COLORREF foreground = selected ? SciCall_StyleGetFore(STYLE_DEFAULT) : Chrome_MixColor(strip, baseText, dark ? 75 : 80);
	const COLORREF accent = dark ? RGB(76, 154, 255) : GetSysColor(COLOR_HIGHLIGHT);
	const COLORREF separator = Chrome_MixColor(strip, foreground, 22);
	const RECT bounds = item->rcItem;
	HDC dc = item->hDC;
	const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
	RECT body{bounds.left, bounds.top, bounds.right, bounds.bottom};
	SetDCBrushColor(dc, background);
	FillRect(dc, &body, brush);
	if (selected) {
		SetDCBrushColor(dc, accent);
		RECT topLine{body.left, body.top, body.right, body.top + Scale(2)};
		FillRect(dc, &topLine, brush);
		SetDCBrushColor(dc, separator);
		RECT leftLine{body.left, body.top + Scale(2), body.left + 1, body.bottom};
		RECT rightLine{body.right - 1, body.top + Scale(2), body.right, body.bottom};
		FillRect(dc, &leftLine, brush);
		FillRect(dc, &rightLine, brush);
	} else {
		SetDCBrushColor(dc, separator);
		RECT sepLine{bounds.right - 1, bounds.top + Scale(6), bounds.right, bounds.bottom - Scale(6)};
		RECT bottomLine{bounds.left, bounds.bottom - 1, bounds.right, bounds.bottom};
		FillRect(dc, &sepLine, brush);
		FillRect(dc, &bottomLine, brush);
	}

	WCHAR label[MAX_PATH + 8]{};
	TCITEMW tab{TCIF_TEXT};
	tab.pszText = label;
	tab.cchTextMax = COUNTOF(label);
	TabCtrl_GetItem(tabBar, static_cast<int>(item->itemID), &tab);
	const bool modified = label[0] == L'*' && label[1] == L' ';
	LPCWSTR displayText = modified ? label + 2 : label;
	RECT pin{}, close{};
	TabBar_ButtonRects(bounds, pin, close);
	const bool showPin = pinned || hoveredTab || flashPin;
	const bool showDot = modified && !hoveredTab && pressedButton == 0;
	const bool showClose = !showDot && (selected || hoveredTab || pinned);
	const int textRight = showPin ? (pin.left - Scale(2)) : (showDot || showClose ? (close.left - Scale(2)) : (bounds.right - Scale(6)));
	RECT text{bounds.left + Scale(8), bounds.top, textRight, bounds.bottom};
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, foreground);
	if (text.left < text.right) DrawTextW(dc, displayText, -1, &text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	if (close.left >= close.right) return;

	const int penWidth = std::max(1, Scale(1));
	if (showPin) {
		const COLORREF pinColor = pinned ? foreground : Chrome_MixColor(background, foreground, 70);
		PaintButton(dc, pin, background, foreground, hoveredButton == 1, pressedButton == 1, flashPin);
		const int x = (pin.left + pin.right) / 2;
		const int y = (pin.top + pin.bottom) / 2;
		const int head = std::min(Scale(4), static_cast<int>((pin.right - pin.left) / 2));
		HPEN pen = CreatePen(PS_SOLID, penWidth, pinColor);
		const HGDIOBJ oldPen = SelectObject(dc, pen);
		SetDCBrushColor(dc, pinColor);
		const HGDIOBJ oldBrush = SelectObject(dc, pinned ? brush : GetStockObject(NULL_BRUSH));
		POINT shape[] = {{x - head, y - Scale(5)}, {x + head, y - Scale(5)}, {x + Scale(2), y - Scale(1)},
			{x + head, y + Scale(1)}, {x - head, y + Scale(1)}, {x - Scale(2), y - Scale(1)}};
		Polygon(dc, shape, COUNTOF(shape));
		MoveToEx(dc, x, y + Scale(1), nullptr);
		LineTo(dc, x, y + Scale(6));
		SelectObject(dc, oldBrush);
		SelectObject(dc, oldPen);
		DeleteObject(pen);
	}

	if (showDot) {
		const COLORREF dotColor = dark ? RGB(230, 180, 80) : accent;
		const int cx = (close.left + close.right) / 2;
		const int cy = (close.top + close.bottom) / 2;
		const int radius = std::max(3, Scale(3));
		SetDCBrushColor(dc, dotColor);
		const HGDIOBJ oldBrush = SelectObject(dc, brush);
		const HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
		Ellipse(dc, cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);
		SelectObject(dc, oldPen);
		SelectObject(dc, oldBrush);
		return;
	}
	if (!showClose) return;

	const bool closeHot = !pinned && (hoveredButton == 2 || pressedButton == 2);
	const COLORREF closeAccent = dark ? RGB(235, 120, 130) : RGB(168, 44, 55);
	const COLORREF closeColor = pinned ? Chrome_MixColor(background, foreground, 45) : closeHot ? closeAccent : foreground;
	PaintButton(dc, close, background, closeHot ? closeAccent : foreground, hoveredButton == 2, pressedButton == 2, false);

	// Work in half pixels so the center stays exact for both odd and even button sizes.
	const int centerX2 = close.left + close.right - 1;
	const int centerY2 = close.top + close.bottom - 1;
	const int reach = std::min({2 * Scale(4), int(close.right - close.left - 1), int(close.bottom - close.top - 1)});
	SetDCBrushColor(dc, closeColor);
	for (int row = (centerY2 - reach + 1) / 2; row <= (centerY2 + reach) / 2; ++row) {
		const int distance = abs(2 * row - centerY2);
		const int start = (centerX2 + std::max(0, distance - penWidth) + 1) / 2;
		const int end = (centerX2 + std::min(reach, distance + penWidth)) / 2;
		const RECT right{start, row, end + 1, row + 1};
		const RECT left{centerX2 - end, row, centerX2 - start + 1, row + 1};
		FillRect(dc, &right, brush);
		FillRect(dc, &left, brush);
	}
}
