// Personal keyboard shortcut overview dialog.
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <map>
#include <span>
#include <string>
#include <vector>
#include "Helpers.h"
#include "DarkMode.h"
#include "Dialogs.h"
#include "Personal/Settings/MenuLayout.h"
#include "Personal/Theme/PersonalThemes.h"
#include "resource.h"

extern HINSTANCE g_hInstance;

namespace {

enum class ShortcutScope { Main, Editor, Find, Global };

struct ShortcutRow {
	ShortcutScope scope;
	std::wstring key;
	std::wstring command;
	std::wstring location;
	UINT commandId = 0;
};

struct ShortcutDialog {
	std::vector<ShortcutRow> rows;
	bool chinese;
};

struct LocalizedShortcut {
	LPCWSTR key;
	LPCWSTR english;
	LPCWSTR chinese;
};

// Editor bindings that reach Scintilla after the main accelerator table.
// Ctrl+Page Up/Page Down, Home and End follow the editor's application overrides.
constexpr LocalizedShortcut EditorKeys[] = {
	{L"Left / Right", L"Move one character", L"按字符移动"},
	{L"Up / Down", L"Move one line", L"按行移动"},
	{L"Shift+Left / Right / Up / Down", L"Extend the selection", L"扩展选区"},
	{L"Ctrl+Left / Right", L"Move to the previous / next word", L"移到上一个 / 下一个单词"},
	{L"Ctrl+Shift+Left / Right", L"Select to the previous / next word", L"选到上一个 / 下一个单词"},
	{L"Ctrl+Up / Down", L"Scroll one line", L"滚动一行"},
	{L"Alt+Shift+Left / Right / Up / Down", L"Extend a rectangular selection", L"扩展矩形选区"},
	{L"Home / End", L"Move to the start / end of the line", L"移到行首 / 行尾"},
	{L"Shift+Home / End", L"Select to the start / end of the line", L"选到行首 / 行尾"},
	{L"Alt+Home / End", L"Move to the start / end of the display line", L"移到屏幕行的行首 / 行尾"},
	{L"Alt+Shift+Home / End", L"Extend a rectangular selection to line start / end", L"矩形选区扩展到行首 / 行尾"},
	{L"Ctrl+Home / End", L"Move to the start / end of the document", L"移到文档开头 / 末尾"},
	{L"Ctrl+Shift+Home / End", L"Select to the start / end of the document", L"选到文档开头 / 末尾"},
	{L"Page Up / Page Down", L"Move up / down one page", L"向上 / 向下翻页"},
	{L"Shift+Page Up / Page Down", L"Extend the selection by one page", L"按页扩展选区"},
	{L"Alt+Shift+Page Up / Page Down", L"Extend a rectangular selection by one page", L"按页扩展矩形选区"},
	{L"Ctrl+Page Up / Page Down", L"Move to the previous / next paragraph", L"移到上一段 / 下一段"},
	{L"Ctrl+Shift+Page Up / Page Down", L"Select to the previous / next paragraph", L"选到上一段 / 下一段"},
	{L"Ctrl+[ / Ctrl+]", L"Move to the previous / next paragraph", L"移到上一段 / 下一段"},
	{L"Ctrl+Shift+[ / Ctrl+Shift+]", L"Select to the previous / next paragraph", L"选到上一段 / 下一段"},
	{L"Backspace / Shift+Backspace", L"Delete backward", L"向左删除"},
	{L"Delete", L"Delete the selection or the next character", L"删除选区或右侧字符"},
	{L"Insert", L"Switch between insert and overtype modes", L"切换插入与覆盖模式"},
	{L"Shift+Insert", L"Paste", L"粘贴"},
	{L"Shift+Tab", L"Unindent", L"减少缩进"},
	{L"Enter / Shift+Enter", L"Insert a line break", L"插入换行"},
	{L"Ctrl+Shift+/ / Ctrl+Shift+\\", L"Select to the previous / next word part", L"选到上一个 / 下一个单词分段"},
};

constexpr LocalizedShortcut GlobalSearchKeys[] = {
	{L"Up / Down", L"Select the previous / next result (keeps focus in query)", L"选择上一项 / 下一项结果（焦点留在输入框）"},
	{L"Page Up / Page Down", L"Move through results by page (keeps focus in query)", L"按页浏览结果（焦点留在输入框）"},
	{L"Tab / Shift+Tab", L"Switch between the query box, options and results", L"在输入框、选项与结果区之间切换"},
	{L"Left / Right", L"Collapse / expand a group (when results focused)", L"折叠 / 展开分组（结果区聚焦时）"},
	{L"Home / End", L"Select the first / last item (when results focused)", L"选择首项 / 末项（结果区聚焦时）"},
	{L"Enter", L"Run the selected result", L"执行所选结果"},
	{L"Esc", L"Close Global Search", L"关闭全局搜索"},
};

LPCWSTR ShortcutScopeName(ShortcutScope scope, bool chinese) noexcept {
	switch (scope) {
	case ShortcutScope::Main: return chinese ? L"主窗口" : L"Main window";
	case ShortcutScope::Editor: return chinese ? L"编辑区" : L"Editor";
	case ShortcutScope::Find: return chinese ? L"查找与替换" : L"Find and replace";
	case ShortcutScope::Global: return chinese ? L"全局搜索" : L"Global Search";
	}
	return L"";
}

void CollectShortcutMenuLabels(HMENU menu, const std::wstring &parent,
	std::map<UINT, std::wstring> &labels) {
	for (int index = 0; index < GetMenuItemCount(menu); ++index) {
		WCHAR raw[256]{};
		if (!GetMenuStringW(menu, index, raw, COUNTOF(raw), MF_BYPOSITION)) continue;
		const std::wstring name = MenuLayout_GetLabel(raw);
		const std::wstring path = parent.empty() ? name : parent + L" › " + name;
		if (HMENU child = GetSubMenu(menu, index)) {
			CollectShortcutMenuLabels(child, path, labels);
		} else {
			labels.try_emplace(GetMenuItemID(menu, index), path);
		}
	}
}

std::wstring AcceleratorText(const ACCEL &entry) {
	std::wstring key;
	if (entry.fVirt & FCONTROL) key += L"Ctrl+";
	if (entry.fVirt & FALT) key += L"Alt+";
	if (entry.fVirt & FSHIFT) key += L"Shift+";
	if (!(entry.fVirt & FVIRTKEY)) {
		key += static_cast<WCHAR>(entry.key);
		return key;
	}
	switch (entry.key) {
	case VK_PRIOR: return key + L"Page Up";
	case VK_NEXT: return key + L"Page Down";
	case VK_ESCAPE: return key + L"Esc";
	case VK_BACK: return key + L"Backspace";
	case VK_DELETE: return key + L"Delete";
	case VK_INSERT: return key + L"Insert";
	case VK_RETURN: return key + L"Enter";
	case VK_SPACE: return key + L"Space";
	case VK_ADD: return key + L"Numpad +";
	case VK_SUBTRACT: return key + L"Numpad -";
	case VK_DIVIDE: return key + L"Numpad /";
	}
	const UINT scan = MapVirtualKeyW(entry.key, MAPVK_VK_TO_VSC_EX);
	const LONG code = static_cast<LONG>(((scan & 0xff) << 16) | (scan >> 8 ? 1u << 24 : 0));
	WCHAR name[64]{};
	if (GetKeyNameTextW(code, name, COUNTOF(name))) return key + name;
	if (entry.key >= '0' && entry.key <= 'Z') return key + static_cast<WCHAR>(entry.key);
	swprintf_s(name, L"VK 0x%02X", static_cast<unsigned>(entry.key));
	return key + name;
}

void LoadShortcutAccelerators(ShortcutDialog &data, HACCEL table, ShortcutScope scope,
	const std::map<UINT, std::wstring> &labels) {
	const int count = CopyAcceleratorTableW(table, nullptr, 0);
	if (count <= 0) return;
	std::vector<ACCEL> entries(count);
	for (int i = 0, written = CopyAcceleratorTableW(table, entries.data(), count); i < written; ++i) {
		const ACCEL &entry = entries[i];
		const auto it = labels.find(entry.cmd);
		auto key = AcceleratorText(entry);
		if (it != labels.end()) {
			data.rows.push_back({scope, std::move(key), it->second, ShortcutScopeName(scope, data.chinese), entry.cmd});
		} else {
			data.rows.push_back({scope, std::move(key),
				(data.chinese ? L"命令 " : L"Command ") + std::to_wstring(entry.cmd), ShortcutScopeName(scope, data.chinese), entry.cmd});
		}
	}
}

std::wstring NormalizeShortcutKey(LPCWSTR text) {
	std::wstring key(text);
	key.erase(std::remove(key.begin(), key.end(), L' '), key.end());
	return key;
}

void FillShortcutList(HWND hwnd, const ShortcutDialog &data) {
	WCHAR query[256]{};
	GetDlgItemTextW(hwnd, IDC_SHORTCUT_QUERY, query, COUNTOF(query));
	StrTrimW(query, L" \t");
	const std::wstring keyQuery = NormalizeShortcutKey(query);
	const LRESULT selectedScope = SendDlgItemMessageW(hwnd, IDC_SHORTCUT_SCOPE, CB_GETCURSEL, 0, 0);
	const HWND list = GetDlgItem(hwnd, IDC_SHORTCUT_LIST);
	SendMessageW(list, WM_SETREDRAW, FALSE, 0);
	ListView_DeleteAllItems(list);
	for (const ShortcutRow &row : data.rows) {
		if (selectedScope > 0 && selectedScope != static_cast<int>(row.scope) + 1) continue;
		if (*query && !StrStrIW(NormalizeShortcutKey(row.key.c_str()).c_str(), keyQuery.c_str()) && !StrStrIW(row.command.c_str(), query)
			&& !StrStrIW(row.location.c_str(), query)) continue;
		LVITEMW item{};
		item.mask = LVIF_TEXT | LVIF_PARAM;
		item.iItem = ListView_GetItemCount(list);
		item.pszText = const_cast<LPWSTR>(row.key.c_str());
		item.lParam = (row.scope == ShortcutScope::Main) ? static_cast<LPARAM>(row.commandId) : 0;
		const int index = ListView_InsertItem(list, &item);
		if (index >= 0) {
			ListView_SetItemText(list, index, 1, const_cast<LPWSTR>(row.command.c_str()));
			ListView_SetItemText(list, index, 2, const_cast<LPWSTR>(row.location.c_str()));
		}
	}
	SendMessageW(list, WM_SETREDRAW, TRUE, 0);
	InvalidateRect(list, nullptr, TRUE);
	WCHAR summary[128]{};
	swprintf_s(summary, data.chinese
		? L"显示 %d / %u 项 · 双击主窗口命令可直接执行"
		: L"%d of %u shortcuts · Double-click a main command to run",
		ListView_GetItemCount(list), static_cast<unsigned>(data.rows.size()));
	SetDlgItemTextW(hwnd, IDC_SHORTCUT_COUNT, summary);
}

LRESULT CALLBACK ShortcutListHeaderProc(HWND list, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) noexcept {
	if (message == WM_NCDESTROY) {
		RemoveWindowSubclass(list, ShortcutListHeaderProc, id);
	} else if (message == WM_NOTIFY && PersonalTheme_IsDark()) {
		const auto *hdr = reinterpret_cast<const NMHDR *>(lParam);
		if (hdr->code == NM_CUSTOMDRAW && hdr->hwndFrom == ListView_GetHeader(list)) {
			auto *draw = reinterpret_cast<NMCUSTOMDRAW *>(lParam);
			if (draw->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
			if (draw->dwDrawStage == CDDS_ITEMPREPAINT) {
				const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
				SetDCBrushColor(draw->hdc, RGB(42, 42, 42));
				FillRect(draw->hdc, &draw->rc, brush);
				SetDCBrushColor(draw->hdc, RGB(66, 66, 66));
				RECT rightSep{draw->rc.right - 1, draw->rc.top + 3, draw->rc.right, draw->rc.bottom - 3};
				RECT bottomSep{draw->rc.left, draw->rc.bottom - 1, draw->rc.right, draw->rc.bottom};
				FillRect(draw->hdc, &rightSep, brush);
				FillRect(draw->hdc, &bottomSep, brush);
				WCHAR text[128]{};
				HDITEMW item{HDI_TEXT};
				item.pszText = text;
				item.cchTextMax = COUNTOF(text);
				Header_GetItem(hdr->hwndFrom, static_cast<int>(draw->dwItemSpec), &item);
				RECT labelRect = draw->rc;
				labelRect.left += 6;
				labelRect.right -= 4;
				SetBkMode(draw->hdc, TRANSPARENT);
				SetTextColor(draw->hdc, RGB(235, 235, 235));
				const HGDIOBJ oldFont = SelectObject(draw->hdc,
					reinterpret_cast<HFONT>(SendMessageW(hdr->hwndFrom, WM_GETFONT, 0, 0)));
				DrawTextW(draw->hdc, text, -1, &labelRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
				SelectObject(draw->hdc, oldFont);
				return CDRF_SKIPDEFAULT;
			}
		}
	}
	return DefSubclassProc(list, message, wParam, lParam);
}

void UpdateShortcutColumnWidths(HWND list) noexcept {
	RECT bounds{};
	GetClientRect(list, &bounds);
	const int usable = std::max(120, static_cast<int>(bounds.right) - GetSystemMetrics(SM_CXVSCROLL) - 2);
	const int w0 = usable * 26 / 100;
	const int w1 = usable * 54 / 100;
	const int w2 = std::max(60, usable - w0 - w1);
	ListView_SetColumnWidth(list, 0, w0);
	ListView_SetColumnWidth(list, 1, w1);
	ListView_SetColumnWidth(list, 2, w2);
}

void LayoutShortcutsDialog(HWND hwnd) noexcept {
	RECT client{};
	GetClientRect(hwnd, &client);
	const int dpi = GetWindowDPI(hwnd);
	const int pad = MulDiv(11, dpi, USER_DEFAULT_SCREEN_DPI);
	const int topY = MulDiv(13, dpi, USER_DEFAULT_SCREEN_DPI);
	const int rowH = MulDiv(24, dpi, USER_DEFAULT_SCREEN_DPI);
	const int btnW = MulDiv(88, dpi, USER_DEFAULT_SCREEN_DPI);
	const int btnH = MulDiv(26, dpi, USER_DEFAULT_SCREEN_DPI);
	const int scopeLabelW = MulDiv(54, dpi, USER_DEFAULT_SCREEN_DPI);
	const int scopeW = MulDiv(135, dpi, USER_DEFAULT_SCREEN_DPI);
	const int queryLabelW = MulDiv(56, dpi, USER_DEFAULT_SCREEN_DPI);

	const HWND query = GetDlgItem(hwnd, IDC_SHORTCUT_QUERY);
	const HWND scope = GetDlgItem(hwnd, IDC_SHORTCUT_SCOPE);
	const HWND list = GetDlgItem(hwnd, IDC_SHORTCUT_LIST);
	const HWND count = GetDlgItem(hwnd, IDC_SHORTCUT_COUNT);
	const HWND closeBtn = GetDlgItem(hwnd, IDOK);
	if (!query || !scope || !list || !count || !closeBtn) return;

	const int scopeX = std::max(pad, static_cast<int>(client.right) - pad - scopeW);
	const int queryX = pad + queryLabelW;
	const int queryW = std::max(100, scopeX - scopeLabelW - pad - queryX);
	SetWindowPos(query, nullptr, queryX, topY, queryW, rowH, SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos(scope, nullptr, scopeX, topY, scopeW, rowH * 6, SWP_NOZORDER | SWP_NOACTIVATE);
	// Move scope static label right before scope combo if found
	if (HWND scopeLabel = GetWindow(scope, GW_HWNDPREV)) {
		SetWindowPos(scopeLabel, nullptr, scopeX - scopeLabelW, topY + MulDiv(4, dpi, USER_DEFAULT_SCREEN_DPI),
			scopeLabelW - MulDiv(4, dpi, USER_DEFAULT_SCREEN_DPI), rowH, SWP_NOZORDER | SWP_NOACTIVATE);
	}

	const int listTop = topY + rowH + pad;
	const int footerY = std::max(listTop + 60, static_cast<int>(client.bottom) - pad - btnH);
	const int listH = std::max(60, footerY - pad - listTop);
	const int listW = std::max(200, static_cast<int>(client.right) - 2 * pad);
	SetWindowPos(list, nullptr, pad, listTop, listW, listH, SWP_NOZORDER | SWP_NOACTIVATE);
	UpdateShortcutColumnWidths(list);

	SetWindowPos(count, nullptr, pad, footerY + MulDiv(5, dpi, USER_DEFAULT_SCREEN_DPI),
		std::max(100, listW - btnW - pad), rowH, SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos(closeBtn, nullptr, client.right - pad - btnW, footerY, btnW, btnH, SWP_NOZORDER | SWP_NOACTIVATE);
}

void CopySelectedShortcut(HWND owner, HWND list) noexcept {
	const int sel = ListView_GetNextItem(list, -1, LVNI_SELECTED);
	if (sel < 0) return;
	WCHAR key[128]{}, cmd[256]{};
	ListView_GetItemText(list, sel, 0, key, COUNTOF(key));
	ListView_GetItemText(list, sel, 1, cmd, COUNTOF(cmd));
	std::wstring line = key;
	line += L'\t';
	line += cmd;
	if (!OpenClipboard(owner)) return;
	EmptyClipboard();
	const size_t bytes = (line.size() + 1) * sizeof(WCHAR);
	HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
	if (memory) {
		if (void *dst = GlobalLock(memory)) {
			memcpy(dst, line.c_str(), bytes);
			GlobalUnlock(memory);
			if (SetClipboardData(CF_UNICODETEXT, memory)) memory = nullptr;
		}
		if (memory) GlobalFree(memory);
	}
	CloseClipboard();
}

INT_PTR CALLBACK KeyboardShortcutsDlgProc(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam) {
	auto *data = reinterpret_cast<const ShortcutDialog *>(GetWindowLongPtrW(hwnd, DWLP_USER));
	switch (umsg) {
	case WM_GETMINMAXINFO: {
		auto *info = reinterpret_cast<MINMAXINFO *>(lParam);
		const int dpi = GetWindowDPI(hwnd);
		info->ptMinTrackSize.x = MulDiv(560, dpi, USER_DEFAULT_SCREEN_DPI);
		info->ptMinTrackSize.y = MulDiv(360, dpi, USER_DEFAULT_SCREEN_DPI);
		return TRUE;
	}
	case WM_SIZE:
		LayoutShortcutsDialog(hwnd);
		return TRUE;
	case WM_CONTEXTMENU:
		if (data && reinterpret_cast<HWND>(wParam) == GetDlgItem(hwnd, IDC_SHORTCUT_LIST)) {
			const HWND list = reinterpret_cast<HWND>(wParam);
			if (ListView_GetNextItem(list, -1, LVNI_SELECTED) >= 0) {
				HMENU menu = CreatePopupMenu();
				if (menu) {
					AppendMenuW(menu, MF_STRING, 1, data->chinese ? L"复制快捷键\tCtrl+C" : L"Copy Shortcut\tCtrl+C");
					POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
					if (pt.x == -1 && pt.y == -1) GetCursorPos(&pt);
					const UINT chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
					DestroyMenu(menu);
					if (chosen == 1) CopySelectedShortcut(hwnd, list);
				}
			}
			return TRUE;
		}
		break;
	case WM_NOTIFY:
		if (data && reinterpret_cast<const NMHDR *>(lParam)->idFrom == IDC_SHORTCUT_LIST
			&& reinterpret_cast<const NMHDR *>(lParam)->code == LVN_KEYDOWN) {
			const auto *kd = reinterpret_cast<const NMLVKEYDOWN *>(lParam);
			if (kd->wVKey == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
				CopySelectedShortcut(hwnd, kd->hdr.hwndFrom);
				return TRUE;
			}
		}
		if (data && reinterpret_cast<const NMHDR *>(lParam)->idFrom == IDC_SHORTCUT_LIST
			&& reinterpret_cast<const NMHDR *>(lParam)->code == NM_DBLCLK) {
			const HWND list = reinterpret_cast<const NMHDR *>(lParam)->hwndFrom;
			const int sel = ListView_GetNextItem(list, -1, LVNI_SELECTED);
			if (sel >= 0) {
				LVITEMW item{LVIF_PARAM, sel};
				if (ListView_GetItem(list, &item) && item.lParam > 0) {
					const UINT cmdId = static_cast<UINT>(item.lParam);
					const HWND parent = GetParent(hwnd);
					EndDialog(hwnd, IDOK);
					if (parent) PostMessageW(parent, WM_COMMAND, cmdId, 0);
					return TRUE;
				}
			}
		}
		break;
	case WM_INITDIALOG: {
		data = reinterpret_cast<const ShortcutDialog *>(lParam);
		SetWindowLongPtrW(hwnd, DWLP_USER, lParam);
		CenterDlgInParent(hwnd);
		const bool chinese = data->chinese;
		const HWND list = GetDlgItem(hwnd, IDC_SHORTCUT_LIST);
		SetWindowSubclass(list, ShortcutListHeaderProc, 0, 0);
		const auto colors = PersonalTheme_DialogColors();
		ListView_SetBkColor(list, colors.field);
		ListView_SetTextBkColor(list, colors.field);
		ListView_SetTextColor(list, colors.text);
		const bool dark = PersonalTheme_IsDark();
		DarkMode_SetDarkTitleBar(hwnd, dark);
		DarkMode_SetDarkTitleBar(list, dark);
		SetWindowTheme(list, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
		if (HWND query = GetDlgItem(hwnd, IDC_SHORTCUT_QUERY)) {
			DarkMode_SetDarkTitleBar(query, dark);
			SetWindowTheme(query, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
		}
		if (HWND scope = GetDlgItem(hwnd, IDC_SHORTCUT_SCOPE)) {
			DarkMode_SetDarkTitleBar(scope, dark);
			SetWindowTheme(scope, dark ? L"DarkMode_CFD" : nullptr, nullptr);
		}
		if (HWND closeBtn = GetDlgItem(hwnd, IDOK)) {
			SetWindowTheme(closeBtn, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
		}
		ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
		const LPCWSTR titles[] = {chinese ? L"快捷键" : L"Shortcut", chinese ? L"操作 / 菜单位置" : L"Action / menu path",
			chinese ? L"范围" : L"Scope"};
		for (int i = 0; i < COUNTOF(titles); ++i) {
			LVCOLUMNW column{};
			column.mask = LVCF_TEXT | LVCF_WIDTH;
			column.pszText = const_cast<LPWSTR>(titles[i]);
			column.cx = 100;
			ListView_InsertColumn(list, i, &column);
		}
		SendDlgItemMessageW(hwnd, IDC_SHORTCUT_SCOPE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(chinese ? L"全部" : L"All"));
		for (ShortcutScope scope : {ShortcutScope::Main, ShortcutScope::Editor, ShortcutScope::Find, ShortcutScope::Global}) {
			SendDlgItemMessageW(hwnd, IDC_SHORTCUT_SCOPE, CB_ADDSTRING, 0,
				reinterpret_cast<LPARAM>(ShortcutScopeName(scope, chinese)));
		}
		SendDlgItemMessageW(hwnd, IDC_SHORTCUT_SCOPE, CB_SETCURSEL, 0, 0);
		LayoutShortcutsDialog(hwnd);
		FillShortcutList(hwnd, *data);
		return TRUE;
	}
	case WM_COMMAND:
		if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
			EndDialog(hwnd, LOWORD(wParam));
			return TRUE;
		}
		if (data && ((LOWORD(wParam) == IDC_SHORTCUT_QUERY && HIWORD(wParam) == EN_CHANGE)
			|| (LOWORD(wParam) == IDC_SHORTCUT_SCOPE && HIWORD(wParam) == CBN_SELCHANGE))) {
			FillShortcutList(hwnd, *data);
			return TRUE;
		}
		break;
	}
	return FALSE;
}

} // namespace

void DisplayKeyboardShortcuts(HWND hwnd, HMENU menu, HACCEL mainKeys, HACCEL findKeys) {
	const bool chinese = Personal_IsChineseUI();
	ShortcutDialog data{{}, chinese};
	std::map<UINT, std::wstring> labels;
	CollectShortcutMenuLabels(menu, {}, labels);
	if (HMENU popups = LoadMenuW(g_hInstance, MAKEINTRESOURCEW(IDR_POPUPMENU))) {
		CollectShortcutMenuLabels(popups, {}, labels);
		DestroyMenu(popups);
	}

	const struct { UINT id; LPCWSTR english; LPCWSTR chinese; } extraNames[] = {
		{IDM_GLOBAL_SEARCH, L"Global Search", L"全局搜索"},
		{IDM_TAB_REOPEN, L"Reopen closed tab", L"重新打开已关闭标签"},
		{IDM_TAB_CLOSE, L"Close current tab", L"关闭当前标签页"},
		{IDM_TAB_PREV, L"Switch to previous tab", L"切换到上一个标签页"},
		{IDM_TAB_NEXT, L"Switch to next tab", L"切换到下一个标签页"},
		{CMD_CTRLENTER, L"Insert a line break with reversed auto-indent", L"以相反的自动缩进行为插入换行"},
		{CMD_CTRLTAB, L"Insert a literal tab character", L"插入制表符"},
		{CMD_DECLINELIMIT, L"Decrease the long-line limit", L"减小长行限制"},
		{CMD_DECREASENUM, L"Decrease the number", L"减小数字"},
		{CMD_DEFAULTWINPOS, L"Restore the default window position", L"恢复默认窗口位置"},
		{CMD_ESCAPE, L"Dismiss suggestions or run the configured Esc action", L"关闭提示或执行已设置的 Esc 操作"},
		{CMD_FINDNEXTSEL, L"Find the next occurrence of the selection", L"查找下一处相同选区文本"},
		{CMD_FINDPREVSEL, L"Find the previous occurrence of the selection", L"查找上一处相同选区文本"},
		{CMD_INCLINELIMIT, L"Increase the long-line limit", L"增大长行限制"},
		{CMD_INCREASENUM, L"Increase the number", L"增大数字"},
		{CMD_SHIFTESC, L"Exit the editor", L"退出编辑器"},
		{CMD_TAB_COMPLETION, L"Complete a suggestion or indent", L"接受补全或缩进"},
		{IDACC_FIND, L"Switch to Find", L"切换到查找"},
		{IDACC_REPLACE, L"Switch to Replace", L"切换到替换"},
		{IDACC_FINDNEXT, L"Find next", L"查找下一个"},
		{IDACC_FINDPREV, L"Find previous", L"查找上一个"},
		{IDACC_REPLACENEXT, L"Replace next", L"替换下一处"},
		{IDACC_SAVEFIND, L"Save the current search text", L"保存当前查找文本"},
		{IDACC_SELTONEXT, L"Select to the next match", L"选到下一个匹配项"},
		{IDACC_SELTOPREV, L"Select to the previous match", L"选到上一个匹配项"},
	};
	for (const auto &name : extraNames) labels.try_emplace(name.id, chinese ? name.chinese : name.english);

	HACCEL fallbackMain = nullptr;
	if (!mainKeys) {
		fallbackMain = LoadAcceleratorsW(g_exeInstance, MAKEINTRESOURCEW(IDR_MAINWND));
		mainKeys = fallbackMain;
	}
	HACCEL fallbackFind = nullptr;
	if (!findKeys) {
		fallbackFind = LoadAcceleratorsW(g_exeInstance, MAKEINTRESOURCEW(IDR_ACCFINDREPLACE));
		findKeys = fallbackFind;
	}
	LoadShortcutAccelerators(data, mainKeys, ShortcutScope::Main, labels);
	const auto menuPriority = [chinese](const std::wstring &cmd) -> int {
		const size_t sep = cmd.find(L" › ");
		if (sep == std::wstring::npos) return 100;
		const std::wstring top = cmd.substr(0, sep);
		const LPCWSTR order[] = {
			chinese ? L"文件" : L"File",
			chinese ? L"编辑" : L"Edit",
			chinese ? L"搜索" : L"Search",
			chinese ? L"查看" : L"View",
			chinese ? L"文档" : L"Document",
			chinese ? L"设置" : L"Settings",
			chinese ? L"工具" : L"Tools",
			chinese ? L"帮助" : L"Help",
		};
		for (int i = 0; i < COUNTOF(order); ++i) {
			if (top == order[i]) return i;
		}
		return 50;
	};
	std::stable_sort(data.rows.begin(), data.rows.end(), [&](const ShortcutRow &a, const ShortcutRow &b) {
		const int pa = menuPriority(a.command);
		const int pb = menuPriority(b.command);
		if (pa != pb) return pa < pb;
		return a.command < b.command;
	});
	LoadShortcutAccelerators(data, findKeys, ShortcutScope::Find, labels);
	if (fallbackMain) DestroyAcceleratorTable(fallbackMain);
	if (fallbackFind) DestroyAcceleratorTable(fallbackFind);
	data.rows.push_back({ShortcutScope::Find, L"Esc", chinese ? L"关闭查找或替换窗口" : L"Close the find or replace dialog",
		ShortcutScopeName(ShortcutScope::Find, chinese)});
	for (const auto scope : {ShortcutScope::Editor, ShortcutScope::Global}) {
		const auto extra = scope == ShortcutScope::Editor
			? std::span{EditorKeys, std::size(EditorKeys)} : std::span{GlobalSearchKeys, std::size(GlobalSearchKeys)};
		for (const auto &item : extra) {
			data.rows.push_back({scope, item.key, chinese ? item.chinese : item.english, ShortcutScopeName(scope, chinese)});
		}
	}
	ThemedDialogBoxParam(g_hInstance, MAKEINTRESOURCEW(IDD_KEYBOARD_SHORTCUTS), hwnd, KeyboardShortcutsDlgProc,
		reinterpret_cast<LPARAM>(&data));
}
