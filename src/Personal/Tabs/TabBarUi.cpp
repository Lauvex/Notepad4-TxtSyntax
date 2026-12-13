// This file is part of Notepad4 TxtSyntax.
// See License.txt for details about distribution and modification.

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"
#include "Edit.h"
#include "Personal/Theme/PersonalThemes.h"
#include "resource.h"
#include "Personal/Tabs/TabStrip.h"
#include "Personal/Tabs/TabWorkspace.h"
#include "Personal/Tabs/TabBarUi.h"

extern HWND hwndTabBar;
extern HWND hwndTabTooltip;
extern HFONT hTabFont;
extern int tabButtonPressedIndex;
extern int tabButtonPressedKind;
extern std::uintptr_t tabButtonPressedId;
extern int tabButtonHoverIndex;
extern int tabButtonHoverKind;
extern int tabPinFlashIndex;
extern int tabPinFlashStep;
extern LANGID uiLanguage;
void Tabs_SetLabel(size_t index, LPCWSTR path, bool modified) noexcept;
void Tabs_ShowOverflow(HWND hwnd, const RECT &button) noexcept;
void Tabs_ActionTip(int index = -1, int action = 0, POINT point = {});

namespace {
constexpr UINT_PTR ID_TAB_PIN_FLASH = 0x7F21;
TabBarUiHost g_host{};
HWND g_tabBar;
bool g_resetDragState;
int g_hoveredTabIndex = -1;
}

void TabBarUi_DrawItem(const DRAWITEMSTRUCT *item) noexcept {
	if (!item || !g_host.workspace || item->itemID >= g_host.workspace->documents.size()) return;
	const int index = static_cast<int>(item->itemID);
	const bool flashPin = tabPinFlashIndex == index && !(tabPinFlashStep & 1);
	const bool hoveredTab = g_hoveredTabIndex == index;
	const int hoveredButton = tabButtonHoverIndex == index ? tabButtonHoverKind : 0;
	const int pressedButton = tabButtonPressedIndex == index && hoveredButton == tabButtonPressedKind ? tabButtonPressedKind : 0;
	TabBar_DrawItem(g_tabBar, item, g_host.workspace->documents[index].pinned, flashPin, hoveredTab, hoveredButton, pressedButton);
}

static LRESULT CALLBACK TooltipProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) noexcept {
	if (message == WM_NCHITTEST) return HTTRANSPARENT;
	if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, TooltipProc, id);
	return DefSubclassProc(hwnd, message, wParam, lParam);
}

bool ChineseUI() noexcept {
	return Personal_IsChineseUI();
}

void CopyTabPath(HWND owner, const std::wstring &path) noexcept {
	if (path.empty() || !OpenClipboard(owner)) return;
	EmptyClipboard();
	const size_t bytes = (path.size() + 1) * sizeof(wchar_t);
	HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
	if (memory) {
		if (void *data = GlobalLock(memory)) {
			memcpy(data, path.c_str(), bytes);
			GlobalUnlock(memory);
			if (SetClipboardData(CF_UNICODETEXT, memory)) memory = nullptr;
		}
		if (memory) GlobalFree(memory);
	}
	CloseClipboard();
}

void OpenTabFolder(HWND owner, const std::wstring &path) noexcept {
	if (path.empty()) return;
	// 在资源管理器中打开目录并直接高亮选中当前文件。
	const std::wstring params = L"/select,\"" + path + L"\"";
	if (reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL)) <= 32) {
		WCHAR folder[MAX_PATH]{};
		lstrcpynW(folder, path.c_str(), COUNTOF(folder));
		if (PathRemoveFileSpecW(folder)) ShellExecuteW(owner, L"open", folder, nullptr, nullptr, SW_SHOWNORMAL);
	}
}

static LRESULT CALLBACK TabSubclassProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR subclassId, DWORD_PTR refData) noexcept {
	UNREFERENCED_PARAMETER(subclassId);
	UNREFERENCED_PARAMETER(refData);
	constexpr UINT_PTR animationTimer = 0x7F22;
	static int dragSource = -1;
	static int dragTarget = -1;
	static POINT dragStart{};
	static int dragOffset = 0;
	static std::vector<int> offsets;
	static bool animate = false;
	static int wheelDelta = 0;
	static bool overflowHover = false;
	static bool addHover = false;
	static bool addPressed = false;
	if (g_resetDragState) {
		g_resetDragState = false;
		dragSource = dragTarget = -1;
		dragOffset = 0;
		offsets.clear();
		animate = false;
		wheelDelta = 0;
		overflowHover = false;
		addHover = false;
		addPressed = false;
	}
	if (!g_host.workspace && message != WM_NCDESTROY) {
		return DefSubclassProc(hwnd, message, wParam, lParam);
	}
	if (message == WM_NCHITTEST) {
		// The native tab control only claims the area of its own auto-sized items
		// and reports HTTRANSPARENT beyond them. The strip is fully owner-drawn and
		// wider than those items, so claim the whole client area here.
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		ScreenToClient(hwnd, &point);
		RECT client{};
		GetClientRect(hwnd, &client);
		return PtInRect(&client, point) ? HTCLIENT : HTTRANSPARENT;
	}
	if (message >= WM_USER) return DefSubclassProc(hwnd, message, wParam, lParam);
	if (message == WM_MBUTTONUP && g_host.workspace) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		const auto layout = TabBar_GetLayout(hwnd);
		const int index = layout.HitTab(point);
		if (index >= 0 && static_cast<size_t>(index) < g_host.workspace->documents.size()) {
			g_host.closeAt(static_cast<size_t>(index));
		}
		return 0;
	}
	if (message == WM_RBUTTONUP && g_host.workspace) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		const auto layout = TabBar_GetLayout(hwnd);
		const int index = layout.HitTab(point);
		if (index < 0 || static_cast<size_t>(index) >= g_host.workspace->documents.size()) return 0;
		ClientToScreen(hwnd, &point);
		const bool chinese = ChineseUI();
		const bool active = static_cast<size_t>(index) == g_host.workspace->active;
		auto &document = g_host.workspace->documents[static_cast<size_t>(index)];
		const std::wstring path = active ? g_host.activePath : document.path;
		const auto &docs = g_host.workspace->documents;
		bool hasAnyUnpinned = false;
		bool hasOtherUnpinned = false;
		bool hasRightUnpinned = false;
		for (size_t i = 0; i < docs.size(); ++i) {
			if (docs[i].pinned) continue;
			hasAnyUnpinned = true;
			if (i == static_cast<size_t>(index)) continue;
			hasOtherUnpinned = true;
			if (i > static_cast<size_t>(index)) hasRightUnpinned = true;
		}
		const bool canReopen = g_host.canReopenClosed && g_host.canReopenClosed();
		const std::wstring fileName = path.empty() ? std::wstring{} : std::wstring(PathFindFileNameW(path.c_str()));
		HMENU menu = CreatePopupMenu();
		if (!menu) return 0;
		AppendMenuW(menu, MF_STRING | (fileName.empty() ? MF_GRAYED : 0), 8, chinese ? L"复制文件名" : L"Copy file name");
		AppendMenuW(menu, MF_STRING | (path.empty() ? MF_GRAYED : 0), 1, chinese ? L"复制路径" : L"Copy path");
		AppendMenuW(menu, MF_STRING | (path.empty() ? MF_GRAYED : 0), 2, chinese ? L"在资源管理器中显示" : L"Show in Explorer");
		AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
		AppendMenuW(menu, MF_STRING, 3, document.pinned ? (chinese ? L"取消固定" : L"Unpin tab")
			: (chinese ? L"固定标签页" : L"Pin tab"));
		AppendMenuW(menu, MF_STRING, 4, chinese ? L"关闭标签页" : L"Close tab");
		AppendMenuW(menu, MF_STRING | (hasOtherUnpinned ? 0 : MF_GRAYED), 5, chinese ? L"关闭其他标签页" : L"Close other tabs");
		AppendMenuW(menu, MF_STRING | (hasRightUnpinned ? 0 : MF_GRAYED), 6, chinese ? L"关闭右侧标签页" : L"Close tabs to the right");
		AppendMenuW(menu, MF_STRING | (hasAnyUnpinned ? 0 : MF_GRAYED), 9, chinese ? L"关闭所有标签页" : L"Close all tabs");
		AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
		AppendMenuW(menu, MF_STRING | (canReopen ? 0 : MF_GRAYED), 7, chinese ? L"重新打开已关闭标签" : L"Reopen closed tab");
		const UINT selected = TrackPopupMenu(menu,
			TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x, point.y, 0, hwnd, nullptr);
		DestroyMenu(menu);
		if (selected == 8) CopyTabPath(hwnd, fileName);
		else if (selected == 1) CopyTabPath(hwnd, path);
		else if (selected == 2) OpenTabFolder(hwnd, path);
		else if (selected == 3) {
			document.pinned = !document.pinned;
			InvalidateRect(hwnd, nullptr, FALSE);
		} else if (selected == 4) {
			g_host.closeAt(static_cast<size_t>(index));
		} else if (selected == 5) {
			const auto keepId = document.id;
			for (size_t i = g_host.workspace->documents.size(); i-- > 0;) {
				const auto &item = g_host.workspace->documents[i];
				if (item.id == keepId || item.pinned) continue;
				if (!g_host.closeAt(i)) break;
			}
		} else if (selected == 6) {
			const size_t start = static_cast<size_t>(index) + 1;
			for (size_t i = g_host.workspace->documents.size(); i-- > start;) {
				if (g_host.workspace->documents[i].pinned) continue;
				if (!g_host.closeAt(i)) break;
			}
		} else if (selected == 9) {
			for (size_t i = g_host.workspace->documents.size(); i-- > 0;) {
				if (g_host.workspace->documents[i].pinned) continue;
				if (!g_host.closeAt(i)) break;
			}
		} else if (selected == 7 && g_host.reopenClosed) {
			g_host.reopenClosed();
		}
		return 0;
	}
	const auto layout = TabBar_GetLayout(hwnd);
	if (message == WM_TIMER && wParam == animationTimer) {
		if (dragTarget < 0 || offsets.size() != g_host.workspace->documents.size()) {
			KillTimer(hwnd, animationTimer);
			return 0;
		}
		bool moving = false;
		for (int index = layout.first; index < layout.first + layout.visible; ++index) {
			const int desired = index > dragSource && index <= dragTarget ? -layout.width
				: index < dragSource && index >= dragTarget ? layout.width : 0;
			int &offset = offsets[index];
			const int distance = desired - offset;
			offset += abs(distance) < 4 ? distance : distance / 3;
			moving |= offset != desired;
		}
		if (!moving) KillTimer(hwnd, animationTimer);
		InvalidateRect(hwnd, nullptr, FALSE);
		return 0;
	}
	if (message == WM_LBUTTONUP && dragSource >= 0) {
		const int from = dragSource;
		const int to = dragTarget;
		RECT client{};
		GetClientRect(hwnd, &client);
		const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		dragSource = dragTarget = -1;
		KillTimer(hwnd, animationTimer);
		ReleaseCapture();
		if (PtInRect(&client, point) && point.x < layout.TabClipRight() && to >= 0 && from != to
			&& static_cast<size_t>(from) < g_host.workspace->documents.size() && static_cast<size_t>(to) < g_host.workspace->documents.size()) {
			g_host.workspace->Reorder(from, to);
			for (int index = std::min(from, to); index <= std::max(from, to); ++index) {
				const auto &tab = g_host.workspace->documents[index];
				const bool selected = static_cast<size_t>(index) == g_host.workspace->active;
				Tabs_SetLabel(index, selected ? g_host.activePath : tab.path, selected ? g_host.isModified() : tab.modified);
			}
			TabCtrl_SetCurSel(hwnd, static_cast<int>(g_host.workspace->active));
		} else if (to < 0 && layout.HitTab(point) == from) {
			g_host.switchTo(static_cast<size_t>(from));
		}
		InvalidateRect(hwnd, nullptr, FALSE);
		return 0;
	}
	if (message == WM_MOUSEMOVE && dragSource >= 0) {
		const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		RECT client{};
		GetClientRect(hwnd, &client);
		if (dragTarget < 0 && abs(point.x - dragStart.x) >= MulDiv(5, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI)) {
			dragTarget = dragSource;
			if (hwndTabTooltip) SendMessageW(hwndTabTooltip, TTM_POP, 0, 0);
		}
		if (dragTarget >= 0 && PtInRect(&client, point)) {
			dragOffset = point.x - dragStart.x;
			const RECT source = layout.ItemRect(dragSource);
			const LONG center = source.left + layout.width / 2 + dragOffset;
			int candidate = dragSource;
			for (int index = layout.first; index < layout.first + layout.visible; ++index) {
				const RECT rect = layout.ItemRect(index);
				const LONG midpoint = rect.left + (rect.right - rect.left) / 2;
				if ((index > dragSource && center >= midpoint) || (index < dragSource && center <= midpoint)) {
					candidate = index;
					if (index < dragSource) break;
				}
			}
			if (candidate != dragTarget) {
				const int boundaryIndex = candidate >= dragSource && dragTarget >= dragSource
					? std::max(candidate, dragTarget) : std::min(candidate, dragTarget);
				const LONG boundary = layout.ItemRect(boundaryIndex).left + layout.width / 2;
				const int hysteresis = MulDiv(5, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI);
				if ((candidate > dragTarget && center >= boundary + hysteresis)
					|| (candidate < dragTarget && center <= boundary - hysteresis)) {
					dragTarget = candidate;
					if (animate) SetTimer(hwnd, animationTimer, 15, nullptr);
				}
			}
		}
		InvalidateRect(hwnd, nullptr, FALSE);
		return 0;
	}
	if (message == WM_TIMER && wParam == ID_TAB_PIN_FLASH) {
		if (tabPinFlashIndex < 0 || static_cast<size_t>(tabPinFlashIndex) >= g_host.workspace->documents.size()
			|| !g_host.workspace->documents[tabPinFlashIndex].pinned || ++tabPinFlashStep >= 4) {
			KillTimer(hwnd, ID_TAB_PIN_FLASH);
			tabPinFlashIndex = -1;
			tabPinFlashStep = 0;
		}
		InvalidateRect(hwnd, nullptr, FALSE);
		return 0;
	}
	if (message == WM_ERASEBKGND) return 1;
	if ((message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) && layout.visible < layout.count) {
		if (dragSource >= 0 || tabButtonPressedKind) return 0;
		const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
		wheelDelta += message == WM_MOUSEHWHEEL ? delta : -delta;
		const int steps = wheelDelta / WHEEL_DELTA;
		wheelDelta %= WHEEL_DELTA;
		if (steps && TabBar_Scroll(hwnd, steps) && hwndTabTooltip) SendMessageW(hwndTabTooltip, TTM_POP, 0, 0);
		return 0;
	}
	if (message == WM_MOUSEMOVE) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		const int hotTab = layout.HitTab(point);
		int index = -1;
		const int kind = TabBar_HitButton(layout, point, index);
		const bool overflow = PtInRect(&layout.overflow, point);
		const bool hotAdd = PtInRect(&layout.addButton, point);
		if (hotTab != g_hoveredTabIndex || index != tabButtonHoverIndex || kind != tabButtonHoverKind || overflow != overflowHover || hotAdd != addHover) {
			if (hwndTabTooltip) SendMessageW(hwndTabTooltip, TTM_POP, 0, 0);
			g_hoveredTabIndex = hotTab;
			tabButtonHoverIndex = index;
			tabButtonHoverKind = kind;
			overflowHover = overflow;
			addHover = hotAdd;
			Tabs_ActionTip(index, kind, point);
			InvalidateRect(hwnd, nullptr, FALSE);
		}
		TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd, 0};
		TrackMouseEvent(&tracking);
	} else if (message == WM_MOUSELEAVE) {
		Tabs_ActionTip();
		g_hoveredTabIndex = -1;
		tabButtonHoverIndex = -1;
		tabButtonHoverKind = 0;
		overflowHover = false;
		addHover = false;
		addPressed = false;
		InvalidateRect(hwnd, nullptr, FALSE);
	} else if (message == WM_SETCURSOR) {
		POINT point{};
		GetCursorPos(&point);
		ScreenToClient(hwnd, &point);
		int index = -1;
		if (TabBar_HitButton(layout, point, index) || PtInRect(&layout.overflow, point) || PtInRect(&layout.addButton, point)) {
			SetCursor(LoadCursorW(nullptr, IDC_HAND));
			return TRUE;
		}
	}
	if (message == WM_PAINT) {
		PAINTSTRUCT paint{};
		HDC target = BeginPaint(hwnd, &paint);
		RECT client{};
		GetClientRect(hwnd, &client);
		HDC buffer = CreateCompatibleDC(target);
		HBITMAP bitmap = buffer ? CreateCompatibleBitmap(target, client.right, client.bottom) : nullptr;
		HGDIOBJ oldBitmap = bitmap ? SelectObject(buffer, bitmap) : nullptr;
		HDC dc = bitmap ? buffer : target;
		const auto colors = PersonalTheme_DialogColors();
		const COLORREF strip = TabBar_StripBackgroundColor();
		HBRUSH brush = CreateSolidBrush(strip);
		FillRect(dc, &client, brush);
		DeleteObject(brush);
		SetDCBrushColor(dc, Chrome_MixColor(strip, colors.text, 22));
		RECT bottomRule{client.left, client.bottom - 1, client.right, client.bottom};
		FillRect(dc, &bottomRule, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		HGDIOBJ previousFont = hTabFont ? SelectObject(dc, hTabFont) : nullptr;
		const auto draw = [&](int index, int offset) {
			DRAWITEMSTRUCT item{};
			item.hDC = dc;
			item.itemID = index;
			item.itemState = index == TabCtrl_GetCurSel(hwnd) ? ODS_SELECTED : 0;
			item.rcItem = layout.ItemRect(index);
			OffsetRect(&item.rcItem, offset, 0);
			RECT clip{};
			const RECT viewport{0, 0, layout.TabClipRight(), layout.height};
			if (IntersectRect(&clip, &item.rcItem, &viewport) && clip.right - clip.left > 2) {
				TabBarUi_DrawItem(&item);
			}
		};
		const int savedDC = SaveDC(dc);
		IntersectClipRect(dc, 0, 0, layout.TabClipRight(), layout.height);
		const bool dragging = dragTarget >= 0 && static_cast<size_t>(dragSource) < g_host.workspace->documents.size();
		for (int index = layout.first; index < layout.first + layout.visible; ++index) {
			if (!dragging || index != dragSource) {
				int offset = 0;
				if (dragging) {
					if (animate && static_cast<size_t>(index) < offsets.size()) offset = offsets[index];
					else if (index > dragSource && index <= dragTarget) offset = -layout.width;
					else if (index < dragSource && index >= dragTarget) offset = layout.width;
				}
				draw(index, offset);
			}
		}
		if (dragging) {
			draw(dragSource, dragOffset);
			const RECT destination = layout.ItemRect(dragTarget);
			if (dragTarget != dragSource) {
				const LONG x = dragTarget > dragSource ? destination.right - 2 : destination.left;
				const RECT mark{x, destination.top + 2, x + 2, destination.bottom - 1};
				FillRect(dc, &mark, GetSysColorBrush(COLOR_HIGHLIGHT));
			}
		}
		if (savedDC) RestoreDC(dc, savedDC);
		if (layout.addButton.right > layout.addButton.left) {
			RECT btn = layout.addButton;
			InflateRect(&btn, -MulDiv(3, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI), -MulDiv(3, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI));
			if (addHover || addPressed) {
				SetDCBrushColor(dc, Chrome_MixColor(strip, colors.text, addPressed ? 24 : 15));
				FillRect(dc, &btn, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			}
			const int cx = (layout.addButton.left + layout.addButton.right) / 2;
			const int cy = (layout.addButton.top + layout.addButton.bottom) / 2;
			const int arm = MulDiv(4, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI);
			const int thick = std::max(1, MulDiv(1, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI));
			const PersonalShellColors shell = PersonalTheme_ShellColors();
			const COLORREF addBase = shell.active ? shell.chromeText : colors.text;
			const COLORREF plusColor = Chrome_MixColor(strip, addBase, addHover ? 100 : (shell.active ? 85 : 70));
			SetDCBrushColor(dc, plusColor);
			const RECT hBar{cx - arm, cy - thick / 2, cx + arm + 1, cy - thick / 2 + thick};
			const RECT vBar{cx - thick / 2, cy - arm, cx - thick / 2 + thick, cy + arm + 1};
			FillRect(dc, &hBar, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			FillRect(dc, &vBar, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		}
		if (layout.visible < layout.count) {
			RECT button = layout.overflow;
			const COLORREF foreground = colors.text;
			if (overflowHover) {
				SetDCBrushColor(dc, Chrome_MixColor(colors.panel, colors.text, 16));
				FillRect(dc, &button, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			}
			WCHAR label[32]{};
			wsprintf(label, L"%d \x2304", layout.count - layout.visible);
			button.right -= 2;
			SetBkMode(dc, TRANSPARENT);
			SetTextColor(dc, foreground);
			DrawTextW(dc, label, -1, &button, DT_VCENTER | DT_SINGLELINE | DT_CENTER | DT_END_ELLIPSIS);
		}
		if (previousFont) SelectObject(dc, previousFont);
		if (bitmap) {
			BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
			SelectObject(buffer, oldBitmap);
			DeleteObject(bitmap);
		}
		if (buffer) DeleteDC(buffer);
		EndPaint(hwnd, &paint);
		return 0;
	}
	if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		if (PtInRect(&layout.overflow, point)) {
			Tabs_ShowOverflow(hwnd, layout.overflow);
			return 0;
		}
		if (PtInRect(&layout.addButton, point)) {
			addPressed = true;
			SetCapture(hwnd);
			InvalidateRect(hwnd, nullptr, FALSE);
			return 0;
		}
		if (message == WM_LBUTTONDBLCLK && layout.HitTab(point) < 0) {
			PostMessageW(GetParent(hwnd), WM_COMMAND, IDM_FILE_NEW, 0);
			return 0;
		}
		tabButtonPressedKind = TabBar_HitButton(layout, point, tabButtonPressedIndex);
		if (tabButtonPressedKind && static_cast<size_t>(tabButtonPressedIndex) < g_host.workspace->documents.size()) {
			tabButtonPressedId = g_host.workspace->documents[tabButtonPressedIndex].id;
			if (hwndTabTooltip) SendMessageW(hwndTabTooltip, TTM_POP, 0, 0);
			Tabs_ActionTip();
			SetCapture(hwnd);
			InvalidateRect(hwnd, nullptr, FALSE);
			return 0;
		}
		if (tabButtonPressedIndex >= 0) {
			dragSource = tabButtonPressedIndex;
			dragStart = point;
			dragTarget = -1;
			dragOffset = 0;
			BOOL enabled = TRUE;
			SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
			animate = enabled != FALSE;
			offsets.assign(g_host.workspace->documents.size(), 0);
			SetCapture(hwnd);
			return 0;
		}
	} else if (message == WM_LBUTTONUP && addPressed) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		addPressed = false;
		if (GetCapture() == hwnd) ReleaseCapture();
		InvalidateRect(hwnd, nullptr, FALSE);
		if (PtInRect(&layout.addButton, point)) {
			PostMessageW(GetParent(hwnd), WM_COMMAND, IDM_FILE_NEW, 0);
		}
		return 0;
	} else if (message == WM_LBUTTONUP && tabButtonPressedKind) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		int index = -1;
		const int kind = TabBar_HitButton(layout, point, index);
		const int pressedKind = tabButtonPressedKind;
		const auto pressedId = tabButtonPressedId;
		tabButtonPressedKind = 0;
		tabButtonPressedIndex = -1;
		tabButtonPressedId = 0;
		if (GetCapture() == hwnd) ReleaseCapture();
		InvalidateRect(hwnd, nullptr, FALSE);
		if (kind == pressedKind && static_cast<size_t>(index) < g_host.workspace->documents.size() && g_host.workspace->documents[index].id == pressedId) {
			if (kind == 1) {
				g_host.workspace->documents[index].pinned = !g_host.workspace->documents[index].pinned;
				Tabs_ActionTip(index, kind, point);
			} else g_host.closeAt(static_cast<size_t>(index));
		}
		return 0;
	} else if (message == WM_CANCELMODE || message == WM_CAPTURECHANGED) {
		dragSource = dragTarget = -1;
		KillTimer(hwnd, animationTimer);
		if (message == WM_CANCELMODE && GetCapture() == hwnd) ReleaseCapture();
		InvalidateRect(hwnd, nullptr, FALSE);
		tabButtonPressedKind = 0;
		tabButtonPressedIndex = -1;
		tabButtonPressedId = 0;
		addPressed = false;
	} else if (message == WM_NCDESTROY) {
		wheelDelta = 0;
		overflowHover = false;
		addHover = false;
		addPressed = false;
		RemoveWindowSubclass(hwnd, TabSubclassProc, 0);
	}
	return DefSubclassProc(hwnd, message, wParam, lParam);
}

void TabBarUi_Attach(HWND tabBar, HWND tooltip, const TabBarUiHost &host) noexcept {
	g_host = host;
	g_tabBar = tabBar;
	if (tabBar) SetWindowSubclass(tabBar, TabSubclassProc, 0, 0);
	if (tooltip) SetWindowSubclass(tooltip, TooltipProc, 0, 0);
}

void TabBarUi_Detach(HWND tabBar, HWND tooltip) noexcept {
	if (tabBar) RemoveWindowSubclass(tabBar, TabSubclassProc, 0);
	if (tooltip) RemoveWindowSubclass(tooltip, TooltipProc, 0);
	g_resetDragState = true;
	g_tabBar = nullptr;
	g_host = {};
}
