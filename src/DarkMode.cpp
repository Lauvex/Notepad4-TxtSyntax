// This file is part of Notepad4.
// See License.txt for details about distribution and modification.

#include <windows.h>
#include <windowsx.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <vsstyle.h>
#include <vssym32.h>
#include "config.h"
#include "Helpers.h"
#include "DarkMode.h"
#include "Dialogs.h"
#include "Personal/Theme/PersonalThemes.h"

namespace { // DialogHook

struct DialogHook {
	HHOOK hook;
	DWORD_PTR dwRefData;

	void Start() noexcept {
		hook = SetWindowsHookEx(WH_CBT, DialogHook::HookProc, nullptr, GetCurrentThreadId());
	}
	void Stop() noexcept {
		HHOOK current = hook;
		if (current) {
			hook = nullptr;
			UnhookWindowsHookEx(current);
		}
	}
	static LRESULT CALLBACK HookProc(int nCode, WPARAM wParam, LPARAM lParam) noexcept;
};

DialogHook dialogHook {nullptr, DialogRefData_CenterParent};
HWND dialogCommandSource;
constexpr UINT_PTR DialogThemeSubclass = 0;

LRESULT CALLBACK DialogThemeProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) noexcept {
	if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, DialogThemeProc, id);
	const bool active = Chrome_GetPalette().enabled;
	if (active && message >= WM_CTLCOLORMSGBOX && message <= WM_CTLCOLORSTATIC) {
		const LRESULT result = DefSubclassProc(hwnd, message, wParam, lParam);
		// A dialog may supply its own brush for swatches and other special controls.
		if (result && result != reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_3DFACE))
			&& result != reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW))
			&& result != reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE))) return result;
		UINT colorMessage = message;
		if (message == WM_CTLCOLORSTATIC) {
			WCHAR name[16]{};
			GetClassNameW(reinterpret_cast<HWND>(lParam), name, COUNTOF(name));
			if (StrCaseEqual(name, WC_EDITW)) colorMessage = WM_CTLCOLOREDIT;
		}
		return PersonalTheme_ControlColor(colorMessage, reinterpret_cast<HDC>(wParam));
	}
	if (active && message == WM_NOTIFY) {
		const LRESULT result = PersonalTheme_DrawButton(reinterpret_cast<const NMHDR *>(lParam));
		if (result != -1) return result;
	}
	return DefSubclassProc(hwnd, message, wParam, lParam);
}

LRESULT CALLBACK DialogGroupProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) noexcept {
	if (message == WM_NCDESTROY) RemoveWindowSubclass(hwnd, DialogGroupProc, id);
	if (!Chrome_GetPalette().enabled) return DefSubclassProc(hwnd, message, wParam, lParam);
	if (message == WM_ERASEBKGND) return TRUE;
	if (message != WM_PAINT && message != WM_PRINTCLIENT) return DefSubclassProc(hwnd, message, wParam, lParam);
	PAINTSTRUCT paint{};
	HDC dc = message == WM_PAINT ? BeginPaint(hwnd, &paint) : reinterpret_cast<HDC>(wParam);
	const int saved = SaveDC(dc);
	if (const HFONT font = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0))) SelectObject(dc, font);
	WCHAR label[256]{};
	GetWindowTextW(hwnd, label, COUNTOF(label));
	RECT caption{};
	DrawTextW(dc, label, -1, &caption, DT_SINGLELINE | DT_CALCRECT);
	RECT border{};
	GetClientRect(hwnd, &border);
	border.top += caption.bottom / 2;
	const auto colors = PersonalTheme_DialogColors();
	const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
	SetDCBrushColor(dc, colors.border);
	FrameRect(dc, &border, brush);
	const int inset = MulDiv(7, GetWindowDPI(hwnd), USER_DEFAULT_SCREEN_DPI);
	OffsetRect(&caption, inset, 0);
	RECT behind = caption;
	InflateRect(&behind, 3, 0);
	SetDCBrushColor(dc, colors.panel);
	FillRect(dc, &behind, brush);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, colors.text);
	DrawTextW(dc, label, -1, &caption, DT_SINGLELINE | ((SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0));
	RestoreDC(dc, saved);
	if (message == WM_PAINT) EndPaint(hwnd, &paint);
	return 0;
}

BOOL CALLBACK ThemeDialogControl(HWND control, LPARAM darkMode) noexcept {
	const bool dark = darkMode != 0;
	WCHAR name[32]{};
	GetClassNameW(control, name, COUNTOF(name));
	const auto colors = PersonalTheme_DialogColors();
	if (StrCaseEqual(name, WC_TREEVIEWW)) {
		SetWindowTheme(control, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
		TreeView_SetBkColor(control, colors.field);
		TreeView_SetTextColor(control, colors.text);
		TreeView_SetLineColor(control, colors.border);
	} else if (StrCaseEqual(name, WC_LISTVIEWW)) {
		SetWindowTheme(control, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
		ListView_SetBkColor(control, colors.field);
		ListView_SetTextBkColor(control, colors.field);
		ListView_SetTextColor(control, colors.text);
	} else if (StrCaseEqual(name, WC_COMBOBOXW)) {
		SetWindowTheme(control, dark ? L"DarkMode_CFD" : nullptr, nullptr);
	} else if (StrCaseEqual(name, WC_EDITW) || StrCaseEqual(name, WC_BUTTONW) || StrCaseEqual(name, WC_LISTBOXW)
		|| StrCaseEqual(name, WC_HEADERW) || StrCaseEqual(name, WC_TABCONTROLW)) {
		SetWindowTheme(control, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
		if (StrCaseEqual(name, WC_BUTTONW) && (GetWindowLongPtrW(control, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX) {
			SetWindowSubclass(control, DialogGroupProc, 0, 0);
		}
	}
	return TRUE;
}

LRESULT CALLBACK InitDialogSubProc(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	if (umsg == WM_INITDIALOG || umsg == WM_DESTROY) {
		RemoveWindowSubclass(hwnd, InitDialogSubProc, uIdSubclass);
	}
	const LRESULT result = DefSubclassProc(hwnd, umsg, wParam, lParam);
	if (umsg == WM_INITDIALOG) {
		if (dwRefData > DialogRefData_MaxValue) {
			SetWindowSubclass(hwnd, FileDialog::SubProc, 0, dwRefData);
			DarkMode_ApplyDialogTheme(hwnd);
		} else {
			DarkMode_InitDialog(hwnd, dwRefData);
		}
	}
	return result;
}

LRESULT CALLBACK DialogHook::HookProc(int nCode, WPARAM wParam, LPARAM lParam) noexcept {
	if (nCode == HCBT_CREATEWND) {
		const auto *lpcs = AsPointer<const CBT_CREATEWND *>(lParam)->lpcs;
		if (lpcs->lpszClass == WC_DIALOG) {
			const auto current = dialogHook;
			memset(&dialogHook, 0, sizeof(dialogHook));
			UnhookWindowsHookEx(current.hook);
			HWND hwnd = AsPointer<HWND>(wParam);
			SetWindowSubclass(hwnd, InitDialogSubProc, 0, current.dwRefData);
		}
	}
	return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

}

void DialogHook_Start(DWORD_PTR dwRefData) noexcept {
	dialogHook.dwRefData = dwRefData;
	dialogHook.Start();
}

void DialogHook_Stop() noexcept {
	dialogHook.Stop();
}

int ShowCenteredMessageBox(HWND owner, LPCWSTR text, LPCWSTR title, UINT flags) noexcept {
	DialogHook_Start(DialogRefData_MessageBox);
	const int result = MessageBoxW(Dialog_CommandParent(owner), text, title, flags);
	DialogHook_Stop();
	return result;
}

HWND Dialog_SetCommandSource(HWND source) noexcept {
	const HWND old = dialogCommandSource;
	dialogCommandSource = source;
	return old;
}

HWND Dialog_CommandParent(HWND owner) noexcept {
	return owner && dialogCommandSource && IsWindow(dialogCommandSource)
		&& GetAncestor(dialogCommandSource, GA_ROOTOWNER) == owner ? dialogCommandSource : owner;
}

void DarkMode_Init() noexcept {
}

void DarkMode_Cleanup() noexcept {
}

void DarkMode_ApplyDialogTheme(HWND hwnd) noexcept {
	SetWindowSubclass(hwnd, DialogThemeProc, DialogThemeSubclass, 0);
	PersonalTheme_ApplyFrame(hwnd);
	EnumChildWindows(hwnd, ThemeDialogControl, PersonalTheme_IsDark());
	RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void DarkMode_RefreshDialogs(HWND owner) noexcept {
	EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM root) -> BOOL {
		DWORD_PTR data = 0;
		if (GetAncestor(window, GA_ROOTOWNER) == reinterpret_cast<HWND>(root)
			&& GetWindowSubclass(window, DialogThemeProc, DialogThemeSubclass, &data)) DarkMode_ApplyDialogTheme(window);
		return TRUE;
	}, reinterpret_cast<LPARAM>(owner));
}

NP2_noinline
void DarkMode_InitDialog(HWND hwnd, DWORD_PTR dwRefData) noexcept {
	DarkMode_ApplyDialogTheme(hwnd);
	if (dwRefData >= DialogRefData_DefaultPosition) {
		return;
	}
	if (dwRefData != DialogRefData_RightBottom) {
		CenterDlgInParent(hwnd);
		if (dwRefData == DialogRefData_MessageBox) {
			SnapToDefaultButton(hwnd);
		}
	} else {
		SetToRightBottom(hwnd);
	}
}

NP2_noinline
void DarkMode_InitTreeView(HWND hwndTV) noexcept {
	InitWindowCommon(hwndTV);
	TreeView_SetExtendedStyle(hwndTV, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
	SetWindowTheme(hwndTV, L"Explorer", nullptr);
}

NP2_noinline
void DarkMode_InitFileListView(HWND hwndLV) noexcept {
	InitWindowCommon(hwndLV);
	ListView_SetExtendedListViewStyle(hwndLV, /*LVS_EX_FULLROWSELECT|*/LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
	// SetWindowTheme(hwndLV, L"Explorer", nullptr);

	LVCOLUMN lvc{};
	lvc.mask = LVCF_FMT | LVCF_TEXT;
	lvc.fmt = LVCFMT_LEFT;
	ListView_InsertColumn(hwndLV, 0, &lvc);
}
