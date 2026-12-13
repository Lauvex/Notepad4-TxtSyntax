// This file is part of Notepad4.
// See License.txt for details about distribution and modification.
/*
dark mode implementation based on following library and article:
https://github.com/ysc3839/win32-darkmode
https://github.com/ozone10/win32-darkmodelib
UAHMenuBar	https://github.com/adzm/win32-custom-menubar-aero-theme

https://www.zabkat.com/blog/darkmode-listview.htm
https://github.com/zufuliu/notepad4-test/tree/main/darkmode
*/

#include <windows.h>
#include <windowsx.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <uxtheme.h>
#include <vsstyle.h>
#include <vssym32.h>
#include <dlgs.h>
#include "config.h"
#include "Sci_Position.h"
#include "Helpers.h"
#include "DarkMode.h"
#include "Notepad4.h"
#include "Dialogs.h"
#include "Styles.h"
#include <algorithm>
#include "Personal/Theme/PersonalThemes.h"

extern HWND hwndMain;
extern HWND hwndEdit;
extern HTHEME hThemeMenu;
UINT g_DarkModeStatus = DarkModeStatus_None;

namespace { // API

// 1903 18362
enum class PreferredAppMode {
	Default,
	AllowDark,
	ForceDark,
	ForceLight,
	Max
};

enum WINDOWCOMPOSITIONATTRIB {
	WCA_UNDEFINED = 0,
	WCA_NCRENDERING_ENABLED = 1,
	WCA_NCRENDERING_POLICY = 2,
	WCA_TRANSITIONS_FORCEDISABLED = 3,
	WCA_ALLOW_NCPAINT = 4,
	WCA_CAPTION_BUTTON_BOUNDS = 5,
	WCA_NONCLIENT_RTL_LAYOUT = 6,
	WCA_FORCE_ICONIC_REPRESENTATION = 7,
	WCA_EXTENDED_FRAME_BOUNDS = 8,
	WCA_HAS_ICONIC_BITMAP = 9,
	WCA_THEME_ATTRIBUTES = 10,
	WCA_NCRENDERING_EXILED = 11,
	WCA_NCADORNMENTINFO = 12,
	WCA_EXCLUDED_FROM_LIVEPREVIEW = 13,
	WCA_VIDEO_OVERLAY_ACTIVE = 14,
	WCA_FORCE_ACTIVEWINDOW_APPEARANCE = 15,
	WCA_DISALLOW_PEEK = 16,
	WCA_CLOAK = 17,
	WCA_CLOAKED = 18,
	WCA_ACCENT_POLICY = 19,
	WCA_FREEZE_REPRESENTATION = 20,
	WCA_EVER_UNCLOAKED = 21,
	WCA_VISUAL_OWNER = 22,
	WCA_HOLOGRAPHIC = 23,
	WCA_EXCLUDED_FROM_DDA = 24,
	WCA_PASSIVEUPDATEMODE = 25,
	WCA_USEDARKMODECOLORS = 26,
	WCA_LAST = 27
};

struct WINDOWCOMPOSITIONATTRIBDATA {
	WINDOWCOMPOSITIONATTRIB Attrib;
	PVOID pvData;
	SIZE_T cbData;
};

// constexpr DWORD DWMWA_USE_IMMERSIVE_DARK_MODE = 20;
// using DwmSetWindowAttributeSig = HRESULT (WINAPI *)(HWND hwnd, DWORD dwAttribute, LPCVOID pvAttribute, DWORD cbAttribute) noexcept;
using SetWindowCompositionAttributeSig = BOOL (WINAPI *)(HWND hwnd, WINDOWCOMPOSITIONATTRIBDATA*) noexcept;
// 1809 17763
using AllowDarkModeForWindowSig = BOOL (WINAPI *)(HWND hwnd, BOOL allow) noexcept; // ordinal 133
using FlushMenuThemesSig = void (WINAPI *)() noexcept; // ordinal 136
using RefreshImmersiveColorPolicyStateSig = void (WINAPI *)() noexcept; // ordinal 104
using IsDarkModeAllowedForWindowSig = BOOL (WINAPI *)(HWND hwnd) noexcept; // ordinal 137
// 1903 18362
using SetPreferredAppModeSig = PreferredAppMode (WINAPI *)(PreferredAppMode appMode) noexcept; // ordinal 135, in 1903

// DwmSetWindowAttributeSig fnDwmSetWindowAttribute = nullptr;
SetWindowCompositionAttributeSig fnSetWindowCompositionAttribute = nullptr;
AllowDarkModeForWindowSig fnAllowDarkModeForWindow = nullptr;
SetPreferredAppModeSig fnSetPreferredAppMode = nullptr;
FlushMenuThemesSig fnFlushMenuThemes = nullptr;
RefreshImmersiveColorPolicyStateSig fnRefreshImmersiveColorPolicyState = nullptr;
IsDarkModeAllowedForWindowSig fnIsDarkModeAllowedForWindow = nullptr;

constexpr DWORD win10Build1809 = 17763;
constexpr DWORD win10Build1903 = 18362;
// constexpr DWORD win10Build2004 = 19041;
constexpr DWORD win11Build21H2 = 22000;
constexpr DWORD win11Build24H2 = 26100;
constexpr DWORD win11Build25H2 = 26200;

constexpr bool CheckBuildNumber(DWORD buildNumber) noexcept {
	return buildNumber >= win10Build1809;
}

LPCWSTR getDarkModeThemeName() noexcept {
	return DarkMode_SupportDarkTheme() ? L"DarkMode_DarkTheme" : L"DarkMode_Explorer";
}

bool IsColorSchemeChangeMessage(LPARAM lParam) noexcept {
	return !IS_INTRESOURCE(lParam) && StrCaseEqual(AsPointer<LPCWSTR>(lParam), L"ImmersiveColorSet");
}

bool DarkMode_AppsUseDarkMode() noexcept {
	if (DarkMode_IsSupported()) {
		// fnShouldAppsUseDarkMode (ordinal 132) is not reliable on 1903+?
		DWORD size = sizeof(DWORD);
		DWORD mode = FALSE;
		const auto status = RegGetValueW(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &mode, &size);
		if (status == ERROR_SUCCESS && mode == FALSE) {
			return true;
		}
	}
	return false;
}

}

namespace { // Color

enum {
	DarkColor_BackgroundColor = RGB(0x2D, 0x2D, 0x2D),
	DarkColor_CtrlBackgroundColor = RGB(0x38, 0x38, 0x38),
	DarkColor_HotBackgroundColor = RGB(0x45, 0x45, 0x45),
	DarkColor_DlgBackgroundColor = RGB(0x25, 0x25, 0x26),
	DarkColor_ErrorBackgroundColor = DarkColor_BackgroundColor,

	DarkColor_EdgeColor = RGB(0x55, 0x55, 0x55),
	DarkColor_HotEdgeColor = RGB(0x9B, 0x9B, 0x9B),
	DarkColor_DisabledEdgeColor = RGB(0x48, 0x48, 0x48),
	DarkColor_HighlightColor = RGB(0x60, 0xCD, 0xFF),

	DarkColor_TextColor = RGB(0xD4, 0xD4, 0xD4),
	DarkColor_DarkerTextColor = RGB(0xC0, 0xC0, 0xC0),
	DarkColor_DisabledTextColor = RGB(0x80, 0x80, 0x80),
	DarkColor_LinkTextColor = RGB(0x56, 0x9C, 0xD6),

	DarkColor_ViewTextColor = DarkColor_TextColor,
	DarkColor_ViewBackgroundColor = RGB(0x1E, 0x1E, 0x1E),
	DarkColor_GridLinesColor = RGB(0x3C, 0x3C, 0x3C),
	DarkColor_HeaderDividerColor = RGB(0x64, 0x64, 0x64),

	DarkColor_HeaderTextColor = DarkColor_TextColor,
	DarkColor_HeaderBackgroundColor = DarkColor_BackgroundColor,
	DarkColor_HeaderHotBackgroundColor = DarkColor_HotBackgroundColor,
	DarkColor_HeaderEdgeColor = DarkColor_EdgeColor,

	DarkColor_WINDOWTEXT = DarkColor_TextColor,
	DarkColor_WINDOW = DarkColor_ViewBackgroundColor,
	DarkColor_BTNFACE = DarkColor_GridLinesColor,
};

enum {
	DarkBrush_BackgroundBrush,
	DarkBrush_CtrlBackgroundBrush,
	DarkBrush_HotBackgroundBrush,
	DarkBrush_DlgBackgroundBrush,
	DarkBrush_EdgeBrush,
	DarkPen_EdgePen,
	DarkPen_HotEdgePen,
	DarkBrushPen_Total,
};

HGDIOBJ darkObject[DarkBrushPen_Total]{};
void InitDarkBrushAndPen() noexcept {
	darkObject[DarkBrush_BackgroundBrush] = CreateSolidBrush(DarkColor_BackgroundColor);
	darkObject[DarkBrush_CtrlBackgroundBrush] = CreateSolidBrush(DarkColor_CtrlBackgroundColor);
	darkObject[DarkBrush_HotBackgroundBrush] = CreateSolidBrush(DarkColor_HotBackgroundColor);
	darkObject[DarkBrush_DlgBackgroundBrush] = CreateSolidBrush(DarkColor_DlgBackgroundColor);
	darkObject[DarkBrush_EdgeBrush] = CreateSolidBrush(DarkColor_EdgeColor);
	darkObject[DarkPen_EdgePen] = CreatePen(PS_SOLID, 1, DarkColor_EdgeColor);
	darkObject[DarkPen_HotEdgePen] = CreatePen(PS_SOLID, 1, DarkColor_HotEdgeColor);
}

HBRUSH GetDarkBrush(UINT index) noexcept {
	return static_cast<HBRUSH>(darkObject[index]);
}

HPEN GetDarkPen(UINT index) noexcept {
	return static_cast<HPEN>(darkObject[index]);
}

}

namespace { // Paint

enum {
	MenuBarItemTextBufferSize = 128,
	ButtonTextBufferSize = MAX_PATH,
	GroupBoxTextBufferSize = MAX_PATH,
	StatusBarItemTextBufferSize = MAX_PATH + 128, // see FileIO()
};

constexpr int kWin11CornerRoundness = 4;
constexpr wchar_t kTriangleDown = 0x23F7; // U+23F7 Black Medium Down-Pointing Triangle

[[nodiscard]] bool isRectValid(const RECT& rc) noexcept {
	return rc.right > rc.left && rc.bottom > rc.top;
}

[[nodiscard]] bool isAnimationEnabled() noexcept {
	BOOL isEnabled = FALSE;
	return SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &isEnabled, FALSE) && isEnabled;
}

void paintRoundRect(HDC hdc, const RECT &rect, HPEN hPen, HBRUSH hBrush, int width, int height) noexcept {
	HBRUSH holdBrush = SelectBrush(hdc, hBrush);
	HPEN oldPen = SelectPen(hdc, hPen);
	RoundRect(hdc, rect.left, rect.top, rect.right, rect.bottom, width, height);
	SelectObject(hdc, holdBrush);
	SelectBrush(hdc, oldPen);
}

void paintFrameRect(HDC hdc, const RECT &rect, HPEN hPen) noexcept {
	paintRoundRect(hdc, rect, hPen, static_cast<HBRUSH>(GetStockObject(NULL_BRUSH)), 0, 0);
}

struct BufferedPaint {
	HDC hMemDC = nullptr;
	HBITMAP hMemBmp = nullptr;
	HBITMAP hOldBmp = nullptr;
	SIZE szBuffer{};
	bool ensureBuffer(HDC hdc, const RECT &rcClient) noexcept {
		const int width = rcClient.right - rcClient.left;
		const int height = rcClient.bottom - rcClient.top;
		if (szBuffer.cx != width || szBuffer.cy != height) {
			releaseBuffer();
			hMemDC = CreateCompatibleDC(hdc);
			if (hMemDC == nullptr) {
				return false;
			}
			hMemBmp = CreateCompatibleBitmap(hdc, width, height);
			hOldBmp = static_cast<HBITMAP>(SelectObject(hMemDC, hMemBmp));
			szBuffer = { width, height };
		}
		return hMemDC != nullptr && hMemBmp != nullptr;
	}
	void releaseBuffer() const noexcept {
		if (hMemDC != nullptr) {
			SelectObject(hMemDC, hOldBmp);
			DeleteObject(hMemBmp);
			DeleteDC(hMemDC);
		}
	}
	bool BeginPaint(HWND hwnd, HDC hdc, const PAINTSTRUCT &ps, RECT &rcClient) {
		if (isRectValid(ps.rcPaint)) {
			GetClientRect(hwnd, &rcClient);
			if (ensureBuffer(hdc, rcClient)) {
				SaveDC(hMemDC);
				IntersectClipRect(hMemDC,
					ps.rcPaint.left, ps.rcPaint.top,
					ps.rcPaint.right, ps.rcPaint.bottom
				);
				return true;
			}
		}
		return false;
	}
	void EndPaint(HDC hdc, const PAINTSTRUCT &ps) const noexcept {
		RestoreDC(hMemDC, -1);
		BitBlt(hdc,
			ps.rcPaint.left, ps.rcPaint.top,
			ps.rcPaint.right - ps.rcPaint.left,
			ps.rcPaint.bottom - ps.rcPaint.top,
			hMemDC,
			ps.rcPaint.left, ps.rcPaint.top,
			SRCCOPY);
	}
};

}

namespace { // UAHMenuBar

// window messages related to menu bar drawing
#define WM_UAHDESTROYWINDOW		0x0090 // handled by DefWindowProc
// #define WM_UAHDRAWMENU		0x0091 // lParam is UAHMENU
// #define WM_UAHDRAWMENUITEM	0x0092 // lParam is UAHDRAWMENUITEM
#define WM_UAHINITMENU			0x0093 // handled by DefWindowProc
#define WM_UAHMEASUREMENUITEM	0x0094 // lParam is UAHMEASUREMENUITEM
#define WM_UAHNCPAINTMENUPOPUP	0x0095 // handled by DefWindowProc

// describes the sizes of the menu bar or menu item
union UAHMENUITEMMETRICS {
	// cx appears to be 14 / 0xE less than rcItem's width!
	// cy 0x14 seems stable, i wonder if it is 4 less than rcItem's height which is always 24 atm
	struct {
		DWORD cx;
		DWORD cy;
	} rgsizeBar[2];
	struct {
		DWORD cx;
		DWORD cy;
	} rgsizePopup[4];
};

// not really used in our case but part of the other structures
struct UAHMENUPOPUPMETRICS {
	DWORD rgcx[4];
	DWORD fUpdateMaxWidths : 2; // from kernel symbols, padded to full dword
};

// hmenu is the main window menu; hdc is the context to draw in
struct UAHMENU {
	HMENU hmenu;
	HDC hdc;
	DWORD dwFlags; // no idea what these mean, in my testing it's either 0x00000a00 or sometimes 0x00000a10
};

// menu items are always referred to by iPosition here
struct UAHMENUITEM {
	[[maybe_unused]] int iPosition; // 0-based position of menu item in menubar
	UAHMENUITEMMETRICS umim;
	UAHMENUPOPUPMETRICS umpm;
};

// the DRAWITEMSTRUCT contains the states of the menu items, as well as
// the position index of the item in the menu, which is duplicated in
// the UAHMENUITEM's iPosition as well
struct UAHDRAWMENUITEM {
	DRAWITEMSTRUCT dis; // itemID looks uninitialized
	UAHMENU um;
	UAHMENUITEM umi;
};

// the MEASUREITEMSTRUCT is intended to be filled with the size of the item
// height appears to be ignored, but width can be modified
struct UAHMEASUREMENUITEM {
	MEASUREITEMSTRUCT mis;
	UAHMENU um;
	UAHMENUITEM umi;
};

void FillSolidRect(HDC hdc, const RECT &rc, COLORREF color) noexcept {
	SetDCBrushColor(hdc, color);
	FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void paintMenuBar(HWND hwnd, HDC hdc) noexcept {
	// get the menubar rect
	MENUBARINFO mbi{};
	mbi.cbSize = sizeof(MENUBARINFO);
	GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi);

	RECT rcWindow{};
	GetWindowRect(hwnd, &rcWindow);

	// the rcBar is offset by the window rect
	RECT rcBar{ mbi.rcBar };
	OffsetRect(&rcBar, -rcWindow.left, -rcWindow.top);

	rcBar.top -= 1;

	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (shell.active) {
		FillSolidRect(hdc, rcBar, shell.chromeBack);
	} else {
		FillRect(hdc, &rcBar, GetDarkBrush(DarkBrush_BackgroundBrush));
	}
}

void paintMenuBarItems(UAHDRAWMENUITEM& UDMI, HTHEME hTheme) noexcept {
	// get the menu item string
	WCHAR buffer[MenuBarItemTextBufferSize];
	memset(buffer, 0, sizeof(int));
	MENUITEMINFO mii{};
	mii.cbSize = sizeof(MENUITEMINFO);
	mii.fMask = MIIM_STRING;
	mii.dwTypeData = buffer;
	mii.cch = COUNTOF(buffer);

	GetMenuItemInfoW(UDMI.um.hmenu, static_cast<UINT>(UDMI.umi.iPosition), TRUE, &mii);

	// get the item state for drawing

	DWORD dwFlags = DT_CENTER | DT_SINGLELINE | DT_VCENTER;

	int iTextStateId = MBI_NORMAL;
	int iBackgroundStateId = MBI_NORMAL;
	if ((UDMI.dis.itemState & ODS_SELECTED) != 0) {
		// clicked
		iTextStateId = MBI_PUSHED;
		iBackgroundStateId = MBI_PUSHED;
	} else if ((UDMI.dis.itemState & ODS_HOTLIGHT) != 0) {
		// hot tracking
		iTextStateId = ((UDMI.dis.itemState & ODS_INACTIVE) != 0) ? MBI_DISABLEDHOT : MBI_HOT;
		iBackgroundStateId = MBI_HOT;
	} else if ((UDMI.dis.itemState & (ODS_GRAYED | ODS_DISABLED | ODS_INACTIVE)) != 0) {
		// disabled / grey text / inactive
		iTextStateId = MBI_DISABLED;
		iBackgroundStateId = MBI_DISABLED;
	// } else if ((UDMI.dis.itemState & ODS_DEFAULT) != 0) {
	// 	// normal display
	// 	iTextStateId = MBI_NORMAL;
	// 	iBackgroundStateId = MBI_NORMAL;
	}

	if ((UDMI.dis.itemState & ODS_NOACCEL) != 0) {
		dwFlags |= DT_HIDEPREFIX;
	}

	const PersonalShellColors shell = PersonalTheme_ShellColors();
	switch (iBackgroundStateId) {
	case MBI_NORMAL:
	case MBI_DISABLED:
		if (shell.active) {
			FillSolidRect(UDMI.um.hdc, UDMI.dis.rcItem, shell.chromeBack);
		} else {
			FillRect(UDMI.um.hdc, &UDMI.dis.rcItem, GetDarkBrush(DarkBrush_BackgroundBrush));
		}
		break;

	case MBI_HOT:
	case MBI_DISABLEDHOT:
		if (shell.active) {
			FillSolidRect(UDMI.um.hdc, UDMI.dis.rcItem, shell.chromeHot);
		} else {
			FillRect(UDMI.um.hdc, &UDMI.dis.rcItem, GetDarkBrush(DarkBrush_HotBackgroundBrush));
		}
		break;

	case MBI_PUSHED:
	case MBI_DISABLEDPUSHED:
		if (shell.active) {
			FillSolidRect(UDMI.um.hdc, UDMI.dis.rcItem, shell.chromePressed);
		} else {
			FillRect(UDMI.um.hdc, &UDMI.dis.rcItem, GetDarkBrush(DarkBrush_CtrlBackgroundBrush));
		}
		break;

	default:
		DrawThemeBackground(hTheme, UDMI.um.hdc, MENU_BARITEM, iBackgroundStateId, &UDMI.dis.rcItem, nullptr);
		break;
	}

	DTTOPTS dttopts{};
	dttopts.dwSize = sizeof(DTTOPTS);
	dttopts.dwFlags = DTT_TEXTCOLOR;
	switch (iTextStateId) {
	case MBI_NORMAL:
	case MBI_HOT:
	case MBI_PUSHED:
		dttopts.crText = shell.active ? shell.chromeText : DarkColor_TextColor;
		break;

	case MBI_DISABLED:
	case MBI_DISABLEDHOT:
	case MBI_DISABLEDPUSHED:
		dttopts.crText = shell.active ? shell.chromeDisabledText : DarkColor_DisabledTextColor;
		break;

	default:
		break;
	}

	DrawThemeTextEx(hTheme, UDMI.um.hdc, MENU_BARITEM, iTextStateId, buffer, static_cast<int>(mii.cch), dwFlags, &UDMI.dis.rcItem, &dttopts);
}

}

LRESULT DarkMode_DrawUAHMenu(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam) noexcept {
	if (DarkMode_IsActive() || PersonalTheme_ShellColors().active) {
		if (umsg == WM_UAHDRAWMENU) {
			auto* pUDM = AsPointer<UAHMENU *>(lParam);
			paintMenuBar(hwnd, pUDM->hdc);
			return 0;
		}
		if (hThemeMenu == nullptr) {
			hThemeMenu = OpenThemeData(hwnd, VSCLASS_MENU);
		}
		if (hThemeMenu) {
			auto* pUDMI = AsPointer<UAHDRAWMENUITEM *>(lParam);
			paintMenuBarItems(*pUDMI, hThemeMenu);
			return 0;
		}
	}
	return DefWindowProc(hwnd, umsg, wParam, lParam);
}

void DarkMode_DrawUAHMenuNCBottomLine(HWND hwnd) noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (!DarkMode_IsActive() && !shell.active) {
		return;
	}
	MENUBARINFO mbi{};
	mbi.cbSize = sizeof(MENUBARINFO);
	if (!GetMenuBarInfo(hwnd, OBJID_MENU, 0, &mbi)) {
		return;
	}

	RECT rcClient{};
	GetClientRect(hwnd, &rcClient);
	MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT *>(&rcClient), 2);

	RECT rcWindow{};
	GetWindowRect(hwnd, &rcWindow);

	OffsetRect(&rcClient, -rcWindow.left, -rcWindow.top);

	// the rcBar is offset by the window rect
	RECT rcAnnoyingLine{ rcClient };
	rcAnnoyingLine.bottom = rcAnnoyingLine.top;
	rcAnnoyingLine.top--;

	HDC hdc = GetWindowDC(hwnd);
	if (shell.active) {
		FillSolidRect(hdc, rcAnnoyingLine, shell.chromeBack);
	} else {
		FillRect(hdc, &rcAnnoyingLine, GetDarkBrush(DarkBrush_BackgroundBrush));
	}
	ReleaseDC(hwnd, hdc);
}

namespace { // Button, GroupBox

constexpr bool buttonNeedsSubclass(DWORD type) noexcept {
	return type == BS_GROUPBOX
		|| type == BS_CHECKBOX || type == BS_AUTOCHECKBOX
		|| type == BS_3STATE || type == BS_AUTO3STATE
		|| type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON;
}

constexpr bool isGroupBox(UINT_PTR uIdSubclass) noexcept {
	return uIdSubclass == BS_GROUPBOX;
}

void renderButton(HWND hwnd, HDC hdc, HTHEME hTheme, DWORD style, DWORD nState, int iPartId, int iStateId, COLORREF textColor) noexcept {
	bool isFontCreated = false;
	HFONT hFont = nullptr;
	LOGFONT lf;
	if (SUCCEEDED(GetThemeFont(hTheme, hdc, iPartId, iStateId, TMT_FONT, &lf))) {
		hFont = CreateFontIndirect(&lf);
		isFontCreated = hFont != nullptr;
	}
	if (!isFontCreated) {
		hFont = GetWindowFont(hwnd);
	}

	DWORD dtFlags = DT_LEFT;
	if (style & BS_MULTILINE) {
		dtFlags |= DT_WORDBREAK;
	} else {
		dtFlags |= DT_SINGLELINE;
	}
	if (style & BS_CENTER) {
		dtFlags |= DT_CENTER;
	} else if (style & BS_RIGHT) {
		dtFlags |= DT_RIGHT;
	}
	if ((style & BS_VCENTER) != 0 || (style & (BS_MULTILINE | BS_BOTTOM | BS_TOP)) == 0) {
		dtFlags |= DT_VCENTER;
	} else if (style & BS_BOTTOM) {
		dtFlags |= DT_BOTTOM;
	}

	const auto uiState = static_cast<DWORD>(SendMessage(hwnd, WM_QUERYUISTATE, 0, 0));
	// hide prefix
	if ((uiState & UISF_HIDEACCEL) != 0) {
		dtFlags |= DT_HIDEPREFIX;
	}

	// Text and box part
	WCHAR buffer[ButtonTextBufferSize];
	memset(buffer, 0, sizeof(int));
	const int bufferLen = GetWindowText(hwnd, buffer, COUNTOF(buffer));
	RECT rcClient{};
	GetClientRect(hwnd, &rcClient);

	SIZE szBox{};
	GetThemePartSize(hTheme, hdc, iPartId, iStateId, nullptr, TS_DRAW, &szBox);

	RECT rcText{};
	GetThemeBackgroundContentRect(hTheme, hdc, iPartId, iStateId, &rcClient, &rcText);

	RECT rcBackground{ rcClient };
	if (!(style & BS_MULTILINE)) {
		rcBackground.top += (rcText.bottom - rcText.top - szBox.cy) / 2;
	}
	rcBackground.bottom = rcBackground.top + szBox.cy;
	rcBackground.right = rcBackground.left + szBox.cx;
	rcText.left = rcBackground.right + 3;

	HFONT hOldFont = SelectFont(hdc, hFont);
	DrawThemeParentBackground(hwnd, hdc, &rcClient);
	DrawThemeBackground(hTheme, hdc, iPartId, iStateId, &rcBackground, nullptr); // draw box

	DTTOPTS dtto{};
	dtto.dwSize = sizeof(DTTOPTS);
	dtto.dwFlags = DTT_TEXTCOLOR;
	dtto.crText = textColor;
	DrawThemeTextEx(hTheme, hdc, iPartId, iStateId, buffer, bufferLen, dtFlags, &rcText, &dtto);

	// Focus rect
	if (((nState & BST_FOCUS) == BST_FOCUS) && ((uiState & UISF_HIDEFOCUS) == 0)) {
		dtto.dwFlags |= DTT_CALCRECT;
		DrawThemeTextEx(hTheme, hdc, iPartId, iStateId, buffer, bufferLen, dtFlags | DT_CALCRECT, &rcText, &dtto);
		const RECT rcFocus{ rcText.left - 1, rcText.top, rcText.right + 1, rcText.bottom + 1 };
		DrawFocusRect(hdc, &rcFocus);
	}

	SelectFont(hdc, hOldFont);
	if (isFontCreated) {
		DeleteObject(hFont);
	}
}

DWORD paintButton(HWND hwnd, HDC hdc, HTHEME hTheme, DWORD prevStateId) noexcept {
	const DWORD style = GetWindowStyle(hwnd);
	const BOOL isEnabled = IsWindowEnabled(hwnd);
	const auto nState = static_cast<DWORD>(SendMessage(hwnd, BM_GETSTATE, 0, 0));
	const COLORREF textColor = isEnabled ? DarkColor_TextColor : DarkColor_DisabledTextColor;

	int iPartId = 0;
	DWORD iStateId = 0;

	// `enum CHECKBOXSTATES` in vsstyle.h
	constexpr int checkedOffset = CBS_CHECKEDNORMAL - CBS_UNCHECKEDNORMAL;
	constexpr int mixedOffset = CBS_MIXEDNORMAL - CBS_UNCHECKEDNORMAL;

	switch (style & BS_TYPEMASK) {
	case BS_CHECKBOX:
	case BS_AUTOCHECKBOX:
	case BS_3STATE:
	case BS_AUTO3STATE:
		iPartId = BP_CHECKBOX;
		if (!isEnabled) {
			iStateId = CBS_UNCHECKEDDISABLED;
		} else if ((nState & BST_PUSHED) == BST_PUSHED) {
			iStateId = CBS_UNCHECKEDPRESSED;
		} else if ((nState & BST_HOT) == BST_HOT) {
			iStateId = CBS_UNCHECKEDHOT;
		} else {
			iStateId = CBS_UNCHECKEDNORMAL;
		}
		if ((nState & BST_CHECKED) == BST_CHECKED) {
			iStateId += checkedOffset;
		} else if ((nState & BST_INDETERMINATE) == BST_INDETERMINATE) {
			iStateId += mixedOffset;
		}
		break;

	case BS_RADIOBUTTON:
	case BS_AUTORADIOBUTTON:
		iPartId = BP_RADIOBUTTON;
		if (!isEnabled) {
			iStateId = RBS_UNCHECKEDDISABLED;
		} else if ((nState & BST_PUSHED) == BST_PUSHED) {
			iStateId = RBS_UNCHECKEDPRESSED;
		} else if ((nState & BST_HOT) == BST_HOT) {
			iStateId = RBS_UNCHECKEDHOT;
		} else {
			iStateId = RBS_UNCHECKEDNORMAL;
		}
		if ((nState & BST_CHECKED) == BST_CHECKED) {
			iStateId += RBS_CHECKEDNORMAL - RBS_UNCHECKEDNORMAL;
		}
		break;

	default: // should never happen
		iPartId = BP_CHECKBOX;
		iStateId = CBS_UNCHECKEDDISABLED;
		break;
	}

	if (!isAnimationEnabled()) {
		renderButton(hwnd, hdc, hTheme, style, nState, iPartId, iStateId, textColor);
		return iStateId;
	}

	if (BufferedPaintRenderAnimation(hwnd, hdc)) {
		return prevStateId;
	}

	// Animation part - hover transition
	BP_ANIMATIONPARAMS animParams{};
	animParams.cbSize = sizeof(BP_ANIMATIONPARAMS);
	animParams.style = BPAS_LINEAR;
	if (iStateId != prevStateId) {
		GetThemeTransitionDuration(hTheme, iPartId, prevStateId, iStateId, TMT_TRANSITIONDURATIONS, &animParams.dwDuration);
	}

	RECT rcClient{};
	GetClientRect(hwnd, &rcClient);

	HDC hdcFrom = nullptr;
	HDC hdcTo = nullptr;
	if (HANIMATIONBUFFER hbpAnimation = BeginBufferedAnimation(hwnd, hdc, &rcClient, BPBF_COMPATIBLEBITMAP, nullptr, &animParams, &hdcFrom, &hdcTo)) {
		if (hdcFrom != nullptr) {
			renderButton(hwnd, hdcFrom, hTheme, style, nState, iPartId, prevStateId, textColor);
		}
		if (hdcTo != nullptr) {
			renderButton(hwnd, hdcTo, hTheme, style, nState, iPartId, iStateId, textColor);
		}
		EndBufferedAnimation(hbpAnimation, TRUE);
	} else {
		renderButton(hwnd, hdc, hTheme, style, nState, iPartId, iStateId, textColor);
	}
	return iStateId;
}

void paintGroupBox(HWND hwnd, HDC hdc, HTHEME hTheme) noexcept {
	const DWORD style = GetWindowStyle(hwnd);
	const BOOL isEnabled = IsWindowEnabled(hwnd);
	constexpr int iPartId = BP_GROUPBOX;
	const int iStateId = isEnabled ? GBS_NORMAL : GBS_DISABLED;

	bool isFontCreated = false;
	HFONT hFont = nullptr;
	LOGFONT lf;
	if (SUCCEEDED(GetThemeFont(hTheme, hdc, iPartId, iStateId, TMT_FONT, &lf))) {
		hFont = CreateFontIndirect(&lf);
		isFontCreated = hFont != nullptr;
	}
	if (!isFontCreated) {
		hFont = GetWindowFont(hwnd);
	}

	WCHAR buffer[GroupBoxTextBufferSize];
	memset(buffer, 0, sizeof(int));
	const int bufferLen = GetWindowText(hwnd, buffer, COUNTOF(buffer));
	const bool isCenter = (style & BS_CENTER) != 0;
	RECT rcClient{};
	GetClientRect(hwnd, &rcClient);
	rcClient.bottom -= 1;

	RECT rcText{ rcClient };
	RECT rcBackground{ rcClient };
	int textLen = bufferLen;
	if (textLen == 0) {
		// There is no text, use "M" to get metrics to move top edge down
		textLen = 1;
		buffer[0] = L'M';
		buffer[1] = L'\0';
	}

	// Text rectangle part
	SIZE szText{};
	HFONT hOldFont = SelectFont(hdc, hFont);
	GetTextExtentPoint32(hdc, buffer, textLen, &szText);
	rcBackground.top += szText.cy / 2U;
	if (bufferLen != 0) {
		const int centerPosX = isCenter ? ((rcClient.right - rcClient.left - szText.cx) / 2) : 7;
		rcText.left += centerPosX;
		rcText.bottom = rcText.top + szText.cy;
		rcText.right = rcText.left + szText.cx + 4;
		ExcludeClipRect(hdc, rcText.left, rcText.top, rcText.right, rcText.bottom);
	}

	RECT rcContent = rcBackground;
	GetThemeBackgroundContentRect(hTheme, hdc, BP_GROUPBOX, iStateId, &rcBackground, &rcContent);
	ExcludeClipRect(hdc, rcContent.left, rcContent.top, rcContent.right, rcContent.bottom);
	paintFrameRect(hdc, rcBackground, GetDarkPen(DarkPen_EdgePen)); // main frame
	SelectClipRgn(hdc, nullptr);

	// Text part
	if (bufferLen != 0) {
		InflateRect(&rcText, -2, 0);
		DTTOPTS dtto{};
		dtto.dwSize = sizeof(DTTOPTS);
		dtto.dwFlags = DTT_TEXTCOLOR;
		dtto.crText = isEnabled ? DarkColor_TextColor : DarkColor_DisabledTextColor;
		DWORD dtFlags = isCenter ? (DT_CENTER | DT_SINGLELINE) : (DT_LEFT | DT_SINGLELINE);
		if (SendMessage(hwnd, WM_QUERYUISTATE, 0, 0) != 0) {
			dtFlags |= DT_HIDEPREFIX;
		}
		DrawThemeTextEx(hTheme, hdc, BP_GROUPBOX, iStateId, buffer, bufferLen, dtFlags, &rcText, &dtto);
	}

	SelectFont(hdc, hOldFont);
	if (isFontCreated) {
		DeleteObject(hFont);
	}
}

LRESULT CALLBACK ButtonSubclass(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	if (umsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hwnd, ButtonSubclass, uIdSubclass);
	} else if (DarkMode_IsActive()) {
		switch (umsg) {
		case WM_ERASEBKGND:
			return TRUE;

		case WM_PRINTCLIENT:
		case WM_PAINT:
			if (auto hTheme = OpenThemeData(hwnd, VSCLASS_BUTTON)) {
				PAINTSTRUCT ps{};
				auto hdc = AsPointer<HDC>(wParam);
				if (hdc == nullptr) {
					hdc = BeginPaint(hwnd, &ps);
				}
				if (isGroupBox(uIdSubclass)) {
					paintGroupBox(hwnd, hdc, hTheme);
				} else {
					const DWORD prevStateId = static_cast<DWORD>(dwRefData);
					const DWORD iStateId = paintButton(hwnd, hdc, hTheme, prevStateId);
					if (iStateId != prevStateId) {
						SetWindowSubclass(hwnd, ButtonSubclass, uIdSubclass, iStateId);
					}
				}
				if (ps.hdc != nullptr) {
					EndPaint(hwnd, &ps);
				}
				CloseThemeData(hTheme);
				return 0;
			}
			break;

		case WM_SIZE:
		case WM_DESTROY:
			if (!isGroupBox(uIdSubclass) && isAnimationEnabled()) {
				BufferedPaintStopAllAnimations(hwnd);
			}
			break;

		case WM_ENABLE:
			if (isGroupBox(uIdSubclass)) {
				RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE);
			} else {
				// Skip the button's normal WNDPROC so it won't redraw out of WM_PAINT
				const auto result = DefSubclassProc(hwnd, umsg, wParam, lParam);
				InvalidateRect(hwnd, nullptr, FALSE);
				return result;
			}
			break;

		case WM_UPDATEUISTATE:
			if (!isGroupBox(uIdSubclass) && (HIWORD(wParam) & (UISF_HIDEACCEL | UISF_HIDEFOCUS)) != 0) {
				InvalidateRect(hwnd, nullptr, FALSE);
			}
			break;

		default:
			break;
		}
	}
	return DefSubclassProc(hwnd, umsg, wParam, lParam);
}

}

namespace { // StatusBar, ResizeGrip

void paintStatusBar(HWND hwnd, HDC hdc, RECT &rcClient) noexcept {
	struct {
		int horizontal = 0; // horizontal not used
		int vertical = 0;
		int between = 0;
	} borders{};

	SendMessage(hwnd, SB_GETBORDERS, 0, AsInteger<LPARAM>(&borders));

	const PersonalShellColors shell = PersonalTheme_ShellColors();
	HPEN oldPen = nullptr;
	if (shell.active) {
		oldPen = SelectPen(hdc, static_cast<HPEN>(GetStockObject(DC_PEN)));
		SetDCPenColor(hdc, shell.chromeBorder);
	} else {
		oldPen = SelectPen(hdc, GetDarkPen(DarkPen_EdgePen));
	}
	const auto hFont = GetWindowFont(hwnd);
	const auto hOldFont = SelectFont(hdc, hFont);

	SetBkMode(hdc, TRANSPARENT);
	SetTextColor(hdc, shell.active ? shell.chromeText : DarkColor_TextColor);
	if (shell.active) {
		FillSolidRect(hdc, rcClient, shell.chromeBack);
		const POINT topEdge[] = { { rcClient.left, rcClient.top }, { rcClient.right, rcClient.top } };
		Polyline(hdc, topEdge, COUNTOF(topEdge));
	} else {
		FillRect(hdc, &rcClient, GetDarkBrush(DarkBrush_BackgroundBrush));
	}

	const bool hasSizeGrip = !IsZoomed(hwndMain);
	const bool isSimple = SendMessage(hwnd, SB_ISSIMPLE, 0, 0) != FALSE;
	// Simple text is set with SB_SIMPLEID, but retrieved through part 0.
	const auto nParts = isSimple ? 1 : static_cast<int>(SendMessage(hwnd, SB_GETPARTS, 0, 0));

	SIZE szGrip{};
	HTHEME hTheme = nullptr;
	if (hasSizeGrip) {
		hTheme = OpenThemeData(hwnd, VSCLASS_STATUS);
		if (hTheme) {
			GetThemePartSize(hTheme, hdc, SP_GRIPPER, 0, &rcClient, TS_DRAW, &szGrip);
		}
	}

	RECT rcPart{};
	RECT rcIntersect{};
	// no edge before size grip
	const int iLastDiv = nParts - (hasSizeGrip ? 1 : 0);
	// Don't draw edge if there is only one part without size grip.
	const bool drawEdge = !isSimple && (nParts >= 2 || !hasSizeGrip);
	for (int i = 0; i < nParts; ++i) {
		if (isSimple) {
			// SB_GETRECT only exposes normal parts, even when simple mode is active.
			rcPart = rcClient;
			rcPart.right -= szGrip.cx;
		} else {
			SendMessage(hwnd, SB_GETRECT, i, AsInteger<LPARAM>(&rcPart));
		}
		if (!IntersectRect(&rcIntersect, &rcPart, &rcClient)) {
			continue;
		}

		if (drawEdge && (i < iLastDiv)) {
			const POINT edges[] = {
				{ rcPart.right - borders.between, rcPart.top + 1 },
				{ rcPart.right - borders.between, rcPart.bottom - 3 }
			};
			Polyline(hdc, edges, COUNTOF(edges));
		}

		rcPart.left += borders.between;
		rcPart.right -= borders.vertical;

		WCHAR str[StatusBarItemTextBufferSize];
		memset(str, 0, sizeof(int));
		const LRESULT retValLen = SendMessage(hwnd, SB_GETTEXT, i, AsInteger<LPARAM>(str));
		const DWORD cchText = LOWORD(retValLen);
		str[cchText] = L'\0';

		DrawText(hdc, str, cchText, &rcPart, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
	}

#if 0 // for horizontal edge
	const POINT edgeHor[] = {
		{rcClient.left, rcClient.top},
		{rcClient.right, rcClient.top}
	};
	Polyline(hdc, edgeHor, COUNTOF(edgeHor));
#endif

	// draw optional size grip
	if (hTheme) {
		RECT rcGrip{ rcClient };
		rcGrip.left = rcGrip.right - szGrip.cx;
		rcGrip.top = rcGrip.bottom - szGrip.cy;
		DrawThemeBackground(hTheme, hdc, SP_GRIPPER, 0, &rcGrip, nullptr);
		CloseThemeData(hTheme);
	}

	SelectPen(hdc, oldPen);
	SelectFont(hdc, hOldFont);
}

void paintResizeGrip(HWND hwnd, HDC hdc) noexcept {
	RECT rc{};
	GetClientRect(hwnd, &rc);
	FillRect(hdc, &rc, GetDarkBrush(DarkBrush_DlgBackgroundBrush));

	// Dialog grips are scrollbar controls; use the same themed gripper as the status bar.
	if (HTHEME hTheme = OpenThemeData(hwnd, VSCLASS_STATUS)) {
		SIZE szGrip{};
		GetThemePartSize(hTheme, hdc, SP_GRIPPER, 0, &rc, TS_DRAW, &szGrip);
		RECT rcGrip{ rc };
		rcGrip.left = rcGrip.right - szGrip.cx;
		rcGrip.top = rcGrip.bottom - szGrip.cy;
		DrawThemeBackground(hTheme, hdc, SP_GRIPPER, 0, &rcGrip, nullptr);
		CloseThemeData(hTheme);
	}
}

LRESULT CALLBACK StatusBarSubclass(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	auto * const paint = AsPointer<BufferedPaint *>(dwRefData);
	if (umsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hwnd, StatusBarSubclass, uIdSubclass);
		paint->releaseBuffer();
		NP2HeapFree(paint);
	} else {
		const PersonalShellColors shell = PersonalTheme_ShellColors();
		if (DarkMode_IsActive() || shell.active) {
			switch (umsg) {
			case WM_ERASEBKGND: {
				RECT rc{};
				GetClientRect(hwnd, &rc);
				if (shell.active) {
					FillSolidRect(AsPointer<HDC>(wParam), rc, shell.chromeBack);
				} else {
					FillRect(AsPointer<HDC>(wParam), &rc, GetDarkBrush(DarkBrush_BackgroundBrush));
				}
				return TRUE;
			}

			case WM_PAINT: {
				PAINTSTRUCT ps{};
				RECT rcClient{};
				HDC hdc = BeginPaint(hwnd, &ps);
				if (paint->BeginPaint(hwnd, hdc, ps, rcClient)) {
					paintStatusBar(hwnd, paint->hMemDC, rcClient);
					paint->EndPaint(hdc, ps);
				}
				EndPaint(hwnd, &ps);
				return 0;
			}

			default:
				break;
			}
		}
	}
	return DefSubclassProc(hwnd, umsg, wParam, lParam);
}

LRESULT CALLBACK ResizeGripSubclass(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	UNREFERENCED_PARAMETER(dwRefData);
	if (umsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hwnd, ResizeGripSubclass, uIdSubclass);
	} else if (DarkMode_IsActive()) {
		switch (umsg) {
		case WM_ERASEBKGND:
			return TRUE;

		case WM_PRINTCLIENT:
		case WM_PAINT: {
			PAINTSTRUCT ps{};
			auto hdc = AsPointer<HDC>(wParam);
			if (hdc == nullptr) {
				hdc = BeginPaint(hwnd, &ps);
			}
			paintResizeGrip(hwnd, hdc);
			if (ps.hdc != nullptr) {
				EndPaint(hwnd, &ps);
			}
			return 0;
		}

		default:
			break;
		}
	}
	return DefSubclassProc(hwnd, umsg, wParam, lParam);
}

}

namespace { // Rebar, Toolbar

LRESULT CALLBACK RebarSubclass(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	UNREFERENCED_PARAMETER(dwRefData);
	if (umsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hwnd, RebarSubclass, uIdSubclass);
	} else if (umsg == WM_ERASEBKGND) {
		const PersonalShellColors shell = PersonalTheme_ShellColors();
		if (DarkMode_IsActive() || shell.active) {
			RECT rc{};
			GetClientRect(hwnd, &rc);
			if (shell.active) {
				FillSolidRect(AsPointer<HDC>(wParam), rc, shell.chromeBack);
			} else {
				FillRect(AsPointer<HDC>(wParam), &rc, GetDarkBrush(DarkBrush_DlgBackgroundBrush));
			}
			return TRUE;
		}
	}
	return DefSubclassProc(hwnd, umsg, wParam, lParam);
}

LRESULT prePaintToolbarItem(LPNMTBCUSTOMDRAW lptbcd) noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	// Set colors
	if (shell.active) {
		lptbcd->hbrMonoDither = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
		lptbcd->hbrLines = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
		lptbcd->hpenLines = static_cast<HPEN>(GetStockObject(DC_PEN));
		lptbcd->clrText = shell.chromeText;
		lptbcd->clrTextHighlight = shell.chromeText;
		lptbcd->clrBtnFace = shell.chromeBack;
		lptbcd->clrBtnHighlight = shell.chromePressed;
		lptbcd->clrHighlightHotTrack = shell.chromeHot;
	} else {
		lptbcd->hbrMonoDither = GetDarkBrush(DarkBrush_BackgroundBrush);
		lptbcd->hbrLines = GetDarkBrush(DarkBrush_EdgeBrush);
		lptbcd->hpenLines = GetDarkPen(DarkPen_EdgePen);
		lptbcd->clrText = DarkColor_DarkerTextColor;
		lptbcd->clrTextHighlight = DarkColor_TextColor;
		lptbcd->clrBtnFace = DarkColor_BackgroundColor;
		lptbcd->clrBtnHighlight = DarkColor_CtrlBackgroundColor;
		lptbcd->clrHighlightHotTrack = DarkColor_HotBackgroundColor;
	}
	lptbcd->nStringBkMode = TRANSPARENT;
	lptbcd->nHLStringBkMode = TRANSPARENT;

	// Get styles and rectangles
	const bool isHot = (lptbcd->nmcd.uItemState & CDIS_HOT) == CDIS_HOT;
	const bool isChecked = (lptbcd->nmcd.uItemState & CDIS_CHECKED) == CDIS_CHECKED;

	RECT rcItem{ lptbcd->nmcd.rc };
	RECT rcDrop{};

	TBBUTTONINFOW tbi{};
	tbi.cbSize = sizeof(TBBUTTONINFOW);
	tbi.dwMask = TBIF_IMAGE | TBIF_STYLE;
	HWND hwnd = lptbcd->nmcd.hdr.hwndFrom;
	SendMessage(hwnd, TB_GETBUTTONINFO, lptbcd->nmcd.dwItemSpec, AsInteger<LPARAM>(&tbi));

	const bool isIcon = tbi.iImage != I_IMAGENONE;
	const bool isDropDown = ((tbi.fsStyle & BTNS_DROPDOWN) != 0) && isIcon; // has 2 "buttons"
	if (isDropDown) {
		const auto idx = SendMessage(hwnd, TB_COMMANDTOINDEX, lptbcd->nmcd.dwItemSpec, 0);
		SendMessage(hwnd, TB_GETITEMDROPDOWNRECT, static_cast<WPARAM>(idx), AsInteger<LPARAM>(&rcDrop));
		rcItem.right = rcDrop.left;
	}

	// Paint part
	if (isHot || isChecked) { // hot must have higher priority to overwrite checked state
		HDC hdc = lptbcd->nmcd.hdc;
		HPEN pen = nullptr;
		HBRUSH brush = nullptr;
		if (shell.active) {
			pen = static_cast<HPEN>(GetStockObject(DC_PEN));
			brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
			SetDCPenColor(hdc, shell.chromeBorder);
			SetDCBrushColor(hdc, isHot ? shell.chromeHot : shell.chromePressed);
		} else {
			pen = isHot ? GetDarkPen(DarkPen_HotEdgePen) : GetDarkPen(DarkPen_EdgePen);
			brush = isHot ? GetDarkBrush(DarkBrush_HotBackgroundBrush) : GetDarkBrush(DarkBrush_CtrlBackgroundBrush);
		}
		constexpr UINT maskHot = ~static_cast<UINT>(CDIS_CHECKED | CDIS_HOT); // clears states to use custom highlight;
		constexpr UINT maskChecked = ~static_cast<UINT>(CDIS_CHECKED); // clears state to use custom highlight
		lptbcd->nmcd.uItemState &= (isHot ? maskHot : maskChecked);

		if (!isIcon) {
			FillRect(hdc, &rcItem, brush);
		} else {
			const int roundness = DarkMode_IsWindows11() ? kWin11CornerRoundness + 1 : 0;
			paintRoundRect(hdc, rcItem, pen, brush, roundness, roundness);
			if (isDropDown) {
				paintRoundRect(hdc, rcDrop, pen, brush, roundness, roundness);
			}
		}
	}

	LRESULT retVal = TBCDRF_USECDCOLORS;
	if ((lptbcd->nmcd.uItemState & CDIS_SELECTED) != 0) {
		retVal |= TBCDRF_NOBACKGROUND;
	}
	if (isDropDown) {
		retVal |= CDRF_NOTIFYPOSTPAINT;
	}

	return retVal;
}

LRESULT postPaintToolbarItem(const NMTBCUSTOMDRAW *lptbcd) noexcept {
	TBBUTTONINFOW tbi{};
	tbi.cbSize = sizeof(TBBUTTONINFOW);
	tbi.dwMask = TBIF_IMAGE;
	HWND hwnd = lptbcd->nmcd.hdr.hwndFrom;
	const auto dwItemSpec = lptbcd->nmcd.dwItemSpec;
	SendMessage(hwnd, TB_GETBUTTONINFO, dwItemSpec, AsInteger<LPARAM>(&tbi));

	if (tbi.iImage == I_IMAGENONE) {
		return CDRF_DODEFAULT;
	}

	RECT rcArrow{};
	const auto idx = SendMessage(hwnd, TB_COMMANDTOINDEX, dwItemSpec, 0);
	SendMessage(hwnd, TB_GETITEMDROPDOWNRECT, static_cast<WPARAM>(idx), AsInteger<LPARAM>(&rcArrow));
	rcArrow.left += 1;
	rcArrow.bottom -= MulDiv(3, g_uCurrentDPI, USER_DEFAULT_SCREEN_DPI);

	HDC hdc = lptbcd->nmcd.hdc;
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	SetBkMode(hdc, TRANSPARENT);
	SetTextColor(hdc, shell.active ? shell.chromeText : DarkColor_TextColor);

	HFONT hFont = GetWindowFont(hwnd);
	HFONT hOldFont = SelectFont(hdc, hFont);
	constexpr UINT dtFlags = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP | DT_NOPREFIX;
	constexpr WCHAR text[] = {kTriangleDown, L'\0'};
	DrawText(hdc, text, 1, &rcArrow, dtFlags);
	SelectFont(hdc, hOldFont);

	return CDRF_DODEFAULT;
}

}

COLORREF DarkMode_GetRebarBackColor() noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (shell.active) {
		return shell.chromeBack;
	}
	return DarkMode_IsActive()? static_cast<COLORREF>(DarkColor_DlgBackgroundColor) : GetSysColor(COLOR_3DFACE);
}

LRESULT DarkMode_ToolbarCustomDraw(LPARAM lParam) noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (DarkMode_IsActive() || shell.active) {
		auto * const lptbcd = AsPointer<LPNMTBCUSTOMDRAW>(lParam);
		switch (lptbcd->nmcd.dwDrawStage) {
		case CDDS_PREPAINT:
			if (shell.active) {
				FillSolidRect(lptbcd->nmcd.hdc, lptbcd->nmcd.rc, shell.chromeBack);
			} else {
				FillRect(lptbcd->nmcd.hdc, &lptbcd->nmcd.rc, GetDarkBrush(DarkBrush_BackgroundBrush));
			}
			return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;

		case CDDS_ITEMPREPAINT:
			return prePaintToolbarItem(lptbcd);

		case CDDS_ITEMPOSTPAINT:
			return postPaintToolbarItem(lptbcd);

		default:
			break;
		}
	}
	return FALSE;
}

namespace { // Window

constexpr UINT cmbFontColor = cmb4;
constexpr UINT stcFontSample = stc5;
HRESULT DarkDialogDrawItem(HWND hwnd, LPARAM lParam) noexcept {
	const auto &drawItem = *AsPointer<const DRAWITEMSTRUCT *>(lParam);
	if ((drawItem.itemState & ODS_SELECTED) && (drawItem.CtlType == ODT_COMBOBOX || GetFocus() == drawItem.hwndItem)) {
		return S_FALSE; // Windows already uses the system selection colors.
	}
	constexpr COLORREF backColor = RGB(0xFF, 0xFF, 0xFF);
	if (GetSysColor(COLOR_WINDOW) != backColor) {
		return S_FALSE;
	}

	HDC hMemDC = nullptr;
	BP_PAINTPARAMS params{};
	params.cbSize = sizeof(BP_PAINTPARAMS);
	params.dwFlags = BPPF_NOCLIP;
	const auto paint = BeginBufferedPaint(drawItem.hDC, &drawItem.rcItem, BPBF_TOPDOWNDIB, &params, &hMemDC);
	if (!paint) {
		return S_FALSE;
	}
	RGBQUAD *pixels = nullptr;
	int stride = 0;
	if (GetBufferedPaintBits(paint, &pixels, &stride) != S_OK) {
		EndBufferedPaint(paint, FALSE);
		return S_FALSE;
	}

	DRAWITEMSTRUCT native = drawItem;
	native.hDC = hMemDC;
	native.itemAction = ODA_DRAWENTIRE;
	SelectObject(hMemDC, GetCurrentObject(drawItem.hDC, OBJ_FONT));
	FillRect(hMemDC, &native.rcItem, GetSysColorBrush(COLOR_WINDOW));
	DefSubclassProc(hwnd, WM_DRAWITEM, native.CtlID, AsInteger<LPARAM>(&native));

	// Map the native color coverage onto the dialog's neutral dark palette.
	constexpr BYTE darkBack = GetRValue(DarkColor_CtrlBackgroundColor);
	constexpr UINT normal = (GetRValue(DarkColor_TextColor) - darkBack)*0x0101;
	constexpr UINT disabled = (GetRValue(DarkColor_DisabledTextColor) - darkBack)*0x0101;
	const UINT darkText = (native.itemState & ODS_DISABLED)? disabled : normal;
	BYTE colorMap[256];
	UINT increment = (darkBack << 16) + 0x80*0x0101;
#if defined(__clang__)
	#pragma clang loop vectorize(disable)
#elif defined(__GNUC__)
	#pragma GCC novector
#endif
	for (UINT i = 0; i < COUNTOF(colorMap); i++) {
		// set colorMap[0xFF ^ i] instead of colorMap[i] to prevent auto vectorize generate large code
		colorMap[0xFF - i] = static_cast<BYTE>(increment >> 16);
		increment += darkText;
	}

	const int height = native.rcItem.bottom - native.rcItem.top;
	int cxExclude = 0;
	int cyExclude = 0;
	if (native.CtlType == ODT_COMBOBOX && native.CtlID == cmbFontColor) {
		const UINT dpi = GetWindowDPI(hwnd);
		cxExclude = MulDiv(28, dpi, USER_DEFAULT_SCREEN_DPI) + ((native.itemState & ODS_COMBOBOXEDIT)? 5 : 3);
		cyExclude = height - 1;
	}

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < stride; x++) {
			auto &pixel = pixels[0];
			++pixels;
			if (pixel.rgbReserved == 0) {
				if (x != 0 && x < cxExclude && y != 0 && y < cyExclude) {
					continue;
				}
				pixel.rgbRed = colorMap[pixel.rgbRed];
				pixel.rgbGreen = colorMap[pixel.rgbGreen];
				pixel.rgbBlue = colorMap[pixel.rgbBlue];
			} else if (pixel.rgbReserved != 255) {
				// image alpha merge with white background => alpha merge with darkBack
				const BYTE delta = ((0xFF ^ darkBack) * (255 ^ pixel.rgbReserved)) >> 8;
				pixel.rgbRed -= delta;
				pixel.rgbGreen -= delta;
				pixel.rgbBlue -= delta;
			}
		}
	}
	if (native.itemState & ODS_SELECTED) {
		// draw selection rectangle
		FrameRect(hMemDC, &native.rcItem, GetSysColorBrush(COLOR_HIGHLIGHT));
	}
	return EndBufferedPaint(paint, TRUE);
}

HRESULT DrawChooseFontSample(HWND dialog) noexcept {
	HWND hwndSample = GetDlgItem(dialog, stcFontSample);
	WCHAR text[64];
	if (const int textLen = GetWindowText(hwndSample, text, COUNTOF(text))) {
		LOGFONT lf;
		memset(&lf, 0, LF_FACESIZE); // offsetof(LOGFONT, lfFaceName) + sizeof(LONG)
		SendMessage(dialog, WM_CHOOSEFONT_GETLOGFONT, 0, AsInteger<LPARAM>(&lf));
		if (HFONT previewFont = CreateFontIndirect(&lf)) {
			RECT rect{};
			GetWindowRect(hwndSample, &rect);
			MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&rect), 2);
			HWND hwndColor = GetDlgItem(dialog, cmbFontColor);
			const auto selection = SendMessage(hwndColor, CB_GETCURSEL, 0, 0);
			const auto textColor = static_cast<COLORREF>(SendMessage(hwndColor, CB_GETITEMDATA, selection, 0));
			PAINTSTRUCT ps{};
			HDC hdc = BeginPaint(dialog, &ps);
			HFONT hOldFont = SelectFont(hdc, previewFont);
			SetBkMode(hdc, TRANSPARENT);
			SetTextColor(hdc, textColor);
			FillRect(hdc, &rect, GetDarkBrush(DarkBrush_CtrlBackgroundBrush));
			DrawText(hdc, text, textLen, &rect, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
			SelectFont(hdc, hOldFont);
			EndPaint(dialog, &ps);
			DeleteObject(previewFont);
			return S_OK;
		}
	}
	return S_FALSE;
}

LRESULT CALLBACK DarkDialogProc(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	if (umsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hwnd, DarkDialogProc, uIdSubclass);
	} else if (DarkMode_IsActive()) {
		switch (umsg) {
		case WM_CTLCOLORSTATIC:
		case WM_CTLCOLORDLG:
		case WM_CTLCOLORLISTBOX:
		// case WM_CTLCOLORBTN:
		// case WM_CTLCOLORMSGBOX:
		case WM_CTLCOLOREDIT: {
			COLORREF back = DarkColor_DlgBackgroundColor;
			COLORREF text = DarkColor_TextColor;
			UINT index = DarkBrush_DlgBackgroundBrush;
			if (umsg == WM_CTLCOLOREDIT || umsg == WM_CTLCOLORLISTBOX) {
				back = DarkColor_CtrlBackgroundColor;
				index = DarkBrush_CtrlBackgroundBrush;
			} else if (umsg == WM_CTLCOLORSTATIC) {
				HWND hwndCtrl = AsPointer<HWND>(lParam);
				WCHAR className[16]{};
				const UINT len = GetClassName(hwndCtrl, className, COUNTOF(className));
				if (StrEqualLen(className, len, WC_LINK)) {
					text = IsWindowEnabled(hwndCtrl) ? DarkColor_LinkTextColor : DarkColor_DisabledTextColor;
				} else {
					auto lpDialogFunc = AsPointer<WNDPROC>(GetWindowLongPtr(hwnd, DWLP_DLGPROC));
					static_assert(sizeof(INT_PTR) == sizeof(LRESULT));
					if (const auto result = CallWindowProc(lpDialogFunc, hwnd, umsg, wParam, lParam)) {
						if (dwRefData == DialogRefData_MessageBox) {
							back = DarkColor_BackgroundColor;
							index = DarkBrush_BackgroundBrush;
						} else {
							return result;
						}
					}
				}
			}

			HDC hdc = AsPointer<HDC>(wParam);
			SetTextColor(hdc, text);
			SetBkColor(hdc, back);
			return AsInteger<LONG_PTR>(GetDarkBrush(index));
		}

		case WM_PRINTCLIENT:
			return TRUE;

		case WM_PAINT:
			if (dwRefData == DialogRefData_MessageBox) {
				PAINTSTRUCT ps{};
				HDC hdc = BeginPaint(hwnd, &ps);
				RECT rc{};
				rc.bottom = 26;
				MapDialogRect(hwnd, &rc);
				const int bottom = rc.bottom;
				// Keep the footer anchored to the client during partial repaints.
				GetClientRect(hwnd, &rc);
				const LONG clientBottom = rc.bottom;
				rc.bottom = max<LONG>(rc.top, rc.bottom - bottom);
				FillRect(hdc, &rc, GetDarkBrush(DarkBrush_BackgroundBrush));
				rc.top = rc.bottom;
				rc.bottom = clientBottom;
				FillRect(hdc, &rc, GetDarkBrush(DarkBrush_DlgBackgroundBrush));
				EndPaint(hwnd, &ps);
				return 0;
			}
			if (dwRefData == DialogRefData_ChooseFont && DrawChooseFontSample(hwnd) == S_OK) {
				return 0;
			}
			break;

		case WM_DRAWITEM:
			if (dwRefData == DialogRefData_CustomizeToolbar || dwRefData == DialogRefData_ChooseFont) {
				if (DarkDialogDrawItem(hwnd, lParam) == S_OK) {
					return TRUE;
				}
			}
			break;

		default:
			break;
		}
	}
	return DefSubclassProc(hwnd, umsg, wParam, lParam);
}

enum DarkEnumFlag {
	DarkEnumFlag_None = 0,
	DarkEnumFlag_Active = 1,
	DarkEnumFlag_NeedDarkTheme = 2,
	DarkEnumFlag_HandleTreeList = 4,
};

struct LinkItemLite {
	UINT mask;
	int iLink;
	UINT state;
	UINT stateMask;
	// exclude unused szID and szUrl to reduce stack usage
};
// static_assert(sizeof(LinkItemLite) == offsetof(LITEM, szID));

struct DarkEnumParam {
	LPCWSTR theme;
	LPCWSTR explorerTheme;
	UINT flag;
	COLORREF textColor;
	COLORREF backColor;
};

BOOL CALLBACK DarkEnumChildProc(HWND hwnd, LPARAM lParam) noexcept {
	WCHAR className[16]{};
	const UINT len = GetClassName(hwnd, className, COUNTOF(className));
	const DarkEnumParam &enumParam = *AsPointer<const DarkEnumParam *>(lParam);
	LPCWSTR theme = enumParam.theme;
	if (StrEqualLen(className, len, WC_BUTTON)) {
		SetWindowTheme(hwnd, theme, nullptr);
		if (enumParam.flag & DarkEnumFlag_NeedDarkTheme) {
			const DWORD style = GetWindowStyle(hwnd);
			if ((style & BS_PUSHLIKE) == 0 && buttonNeedsSubclass(style & BS_TYPEMASK)) {
				SetWindowSubclass(hwnd, ButtonSubclass, style & BS_TYPEMASK, 0);
			}
		}
	} else if (StrEqualLen(className, len, WC_EDIT)) {
		if (enumParam.flag & DarkEnumFlag_NeedDarkTheme) {
			const DWORD style = GetWindowStyle(hwnd);
			if ((style & (WS_HSCROLL | WS_VSCROLL)) == 0) {
				theme = L"DarkMode_CFD";
			}
		}
		SetWindowTheme(hwnd, theme, nullptr);
	} else if (StrEqualLen(className, len, WC_LISTBOX)) {
		if (fnAllowDarkModeForWindow) {
			fnAllowDarkModeForWindow(hwnd, (enumParam.flag & DarkEnumFlag_Active) != 0);
		}
		SetWindowTheme(hwnd, enumParam.explorerTheme, nullptr);
	} else if (StrCaseEqual(className, L"RICHEDIT50W")
		|| (StrEqualLen(className, len, WC_STATIC) && (GetWindowStyle(hwnd) & (WS_VSCROLL | WS_HSCROLL)) != 0)) {
		if (fnAllowDarkModeForWindow) {
			fnAllowDarkModeForWindow(hwnd, (enumParam.flag & DarkEnumFlag_Active) != 0);
		}
		SetWindowTheme(hwnd, enumParam.explorerTheme, nullptr);
	} else if (StrEqualLen(className, len, WC_LINK)) {
		LinkItemLite item{};
		item.mask = LIF_ITEMINDEX | LIF_STATE;
		item.stateMask = LIS_DEFAULTCOLORS;
		item.state = (enumParam.flag & DarkEnumFlag_Active) * LIS_DEFAULTCOLORS;
		while (SendMessage(hwnd, LM_SETITEM, 0, AsInteger<LPARAM>(&item))) {
			++item.iLink;
		}
	} else if (StrEqualLen(className, len, WC_COMBOBOX)) {
		COMBOBOXINFO info;
		info.cbSize = sizeof(COMBOBOXINFO);
		if (GetComboBoxInfo(hwnd, &info)) {
			SetWindowTheme(info.hwndList, theme, nullptr);
		}
		if (enumParam.flag & DarkEnumFlag_NeedDarkTheme) {
			theme = L"DarkMode_CFD";
		}
		SetWindowTheme(hwnd, theme, nullptr);
	} else if (StrEqualLen(className, len, WC_SCROLLBAR)) {
		SetWindowSubclass(hwnd, ResizeGripSubclass, 0, 0);
	} else if ((enumParam.flag & DarkEnumFlag_HandleTreeList) && StrEqualLen(className, len, WC_TREEVIEW)) {
		theme = enumParam.explorerTheme;
		const COLORREF textColor = enumParam.textColor;
		const COLORREF backColor = enumParam.backColor;
		SetWindowTheme(hwnd, theme, nullptr);
		TreeView_SetTextColor(hwnd, textColor);
		TreeView_SetBkColor(hwnd, backColor);
		if (HWND hwndCtrl = TreeView_GetToolTips(hwnd)) {
			SetWindowTheme(hwndCtrl, theme, nullptr);
		}
	} else if ((enumParam.flag & DarkEnumFlag_HandleTreeList) && StrEqualLen(className, len, WC_LISTVIEW)) {
		theme = enumParam.explorerTheme;
		const COLORREF textColor = enumParam.textColor;
		const COLORREF backColor = enumParam.backColor;
		SetWindowTheme(hwnd, theme, nullptr);
		ListView_SetTextColor(hwnd, textColor);
		ListView_SetTextBkColor(hwnd, backColor);
		ListView_SetBkColor(hwnd, backColor);
		if (HWND hwndCtrl = ListView_GetToolTips(hwnd)) {
			SetWindowTheme(hwndCtrl, theme, nullptr);
		}
	}
	return TRUE;
}

BOOL CALLBACK RefreshTopLevelProc(HWND hwnd, LPARAM lParam) noexcept {
	if (hwnd != hwndMain && (GetWindowStyle(hwnd) & WS_DLGFRAME)) {
		DWORD_PTR dwRefData = 0;
		const BOOL managed = GetWindowSubclass(hwnd, DarkDialogProc, 0, &dwRefData);
		if (managed || GetWindowInstance(hwnd) == g_exeInstance) {
			if (!managed) {
				SetWindowSubclass(hwnd, DarkDialogProc, 0, dwRefData);
			}
			const DarkEnumParam &enumParam = *AsPointer<const DarkEnumParam *>(lParam);
			DarkMode_SetDarkTitleBar(hwnd, enumParam.flag & DarkEnumFlag_Active);
			EnumChildWindows(hwnd, DarkEnumChildProc, lParam);
			RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_FRAME);
		}
	}
	return TRUE;
}

}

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

LRESULT CALLBACK InitDialogSubProc(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	if (umsg == WM_INITDIALOG || umsg == WM_DESTROY) {
		RemoveWindowSubclass(hwnd, InitDialogSubProc, uIdSubclass);
	}
	const LRESULT result = DefSubclassProc(hwnd, umsg, wParam, lParam);
	if (umsg == WM_INITDIALOG) {
		if (dwRefData > DialogRefData_MaxValue) {
			SetWindowSubclass(hwnd, FileDialog::SubProc, 0, dwRefData);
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

void DarkMode_Init(const OSVERSIONINFOW &version) noexcept {
	const DWORD buildNumber = version.dwBuildNumber;
	if (version.dwMajorVersion == 10 && version.dwMinorVersion == 0 && CheckBuildNumber(buildNumber)) {
		fnSetWindowCompositionAttribute = DLLFunctionEx<SetWindowCompositionAttributeSig>(L"user32.dll", "SetWindowCompositionAttribute");
		HMODULE hUxtheme = GetModuleHandleW(L"uxtheme.dll");
		fnRefreshImmersiveColorPolicyState = DLLFunction<RefreshImmersiveColorPolicyStateSig>(hUxtheme, MAKEINTRESOURCEA(104));
		fnAllowDarkModeForWindow = DLLFunction<AllowDarkModeForWindowSig>(hUxtheme, MAKEINTRESOURCEA(133));

		fnSetPreferredAppMode = DLLFunction<SetPreferredAppModeSig>(hUxtheme, MAKEINTRESOURCEA(135));
		fnFlushMenuThemes = DLLFunction<FlushMenuThemesSig>(hUxtheme, MAKEINTRESOURCEA(136));
		fnIsDarkModeAllowedForWindow = DLLFunction<IsDarkModeAllowedForWindowSig>(hUxtheme, MAKEINTRESOURCEA(137));

		if (fnRefreshImmersiveColorPolicyState &&
			fnAllowDarkModeForWindow &&
			fnSetPreferredAppMode &&
			fnFlushMenuThemes &&
			fnIsDarkModeAllowedForWindow) {
			g_DarkModeStatus = DarkModeStatus_Supported;

			if (buildNumber > win11Build25H2) {
				g_DarkModeStatus |= DarkModeStatus_IsWindows11 | DarkModeStatus_SupportDarkTheme;
			} else if (buildNumber >= win11Build24H2) {
				g_DarkModeStatus |= DarkModeStatus_IsWindows11;
				constexpr DWORD minWin11Revision = 6899; // 2025-10-14
				DWORD size = sizeof(DWORD);
				DWORD revision = 0;
				const auto status = RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, nullptr, &revision, &size);
				if (status == ERROR_SUCCESS && revision >= minWin11Revision) {
					g_DarkModeStatus |= DarkModeStatus_SupportDarkTheme;
				}
			} else if (buildNumber >= win11Build21H2) {
				g_DarkModeStatus |= DarkModeStatus_IsWindows11;
			} else if (buildNumber < win10Build1903) {
				g_DarkModeStatus |= DarkModeStatus_PriorWindows10_1903;
			}
			// if (buildNumber >= win10Build2004) {
			// 	fnDwmSetWindowAttribute = DLLFunctionEx<DwmSetWindowAttributeSig>(L"dwmapi.dll", "DwmSetWindowAttribute");
			// }
		}
	}
}

NP2_noinline
void DarkMode_SetAppDarkMode(BOOL dark) noexcept {
	if (dark) {
		if (!(g_DarkModeStatus & DarkModeStatus_PriorWindows10_1903)) {
			dark = static_cast<BOOL>(PreferredAppMode::ForceDark);
		}
		if (!(g_DarkModeStatus & DarkModeStatus_GlobalInitialized)) {
			g_DarkModeStatus |= DarkModeStatus_GlobalInitialized;
			InitDarkBrushAndPen();
		}
	}
	fnSetPreferredAppMode(static_cast<PreferredAppMode>(dark));
	fnFlushMenuThemes();
}

HBRUSH DarkMode_GetBackgroundBrush() noexcept {
	return DarkMode_IsActive()? GetDarkBrush(DarkBrush_BackgroundBrush) : AsPointer<HBRUSH, ULONG_PTR>(COLOR_3DFACE + 1);
}

NP2_noinline
void DarkMode_SetDarkTitleBar(HWND hwnd, BOOL dark) noexcept {
	// if (fnDwmSetWindowAttribute) {
	// 	fnDwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
	// } else
	{
		fnAllowDarkModeForWindow(hwnd, dark);
		if (dark) {
			dark = fnIsDarkModeAllowedForWindow(hwnd);
		}
		if (g_DarkModeStatus & DarkModeStatus_PriorWindows10_1903) {
			SetPropW(hwnd, L"UseImmersiveDarkModeColors", AsPointer<HANDLE>(static_cast<INT_PTR>(dark)));
		} else if (fnSetWindowCompositionAttribute) {
			WINDOWCOMPOSITIONATTRIBDATA data = { WCA_USEDARKMODECOLORS, &dark, sizeof(dark) };
			fnSetWindowCompositionAttribute(hwnd, &data);
		}
	}
	if (hwnd == hwndMain && DarkMode_IsWindows11()) {
		using DwmSetWindowAttributeFn = HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD) noexcept;
		static DwmSetWindowAttributeFn fnDwmSetAttr = []() noexcept -> DwmSetWindowAttributeFn {
			if (HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
				return reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
			}
			return nullptr;
		}();
		if (fnDwmSetAttr) {
			constexpr DWORD kDwmwaCaptionColor = 35;
			constexpr DWORD kDwmwaTextColor = 36;
			constexpr COLORREF kDwmwaColorDefault = 0xFFFFFFFFu;
			const PersonalShellColors shell = PersonalTheme_ShellColors();
			const COLORREF caption = shell.active ? shell.captionBack : kDwmwaColorDefault;
			const COLORREF text = shell.active ? shell.captionText : kDwmwaColorDefault;
			fnDwmSetAttr(hwnd, kDwmwaCaptionColor, &caption, sizeof(caption));
			fnDwmSetAttr(hwnd, kDwmwaTextColor, &text, sizeof(text));
		}
	}
	if (!DarkMode_IsWindows11()) {
		// flash the window to fix title bar paint on Win10
		SendMessage(hwnd, WM_NCACTIVATE, FALSE, 0);
		SendMessage(hwnd, WM_NCACTIVATE, TRUE, 0);
	}
}

void DarkMode_Cleanup() noexcept {
	for (auto obj : darkObject) {
		if (obj) {
			DeleteObject(obj);
		}
	}
}

void DarkMode_HandleSettingChange(HWND hwnd, LPARAM lParam) noexcept {
	if (hThemeMenu) {
		CloseThemeData(hThemeMenu);
		hThemeMenu = nullptr;
	}
	if (DarkMode_IsSupported() && IsColorSchemeChangeMessage(lParam)) {
		fnRefreshImmersiveColorPolicyState();
		Style_OnStyleThemeChanged(hwnd, styleThemeSetting);
	}
}

NP2_noinline
int DarkMode_ResolveStyleTheme(int theme) noexcept {
	if (theme < StyleTheme_Light) {
		theme = DarkMode_AppsUseDarkMode()? StyleTheme_Dark : StyleTheme_Light;
	}
	if (StyleTheme_IsDark(theme) && DarkMode_IsSupported()) {
		g_DarkModeStatus |= DarkModeStatus_Active;
	} else {
		g_DarkModeStatus &= ~DarkModeStatus_Active;
	}
	return theme;
}

NP2_noinline
void DarkMode_OnDarkModeChange(HWND hwnd) noexcept {
	const BOOL dark = DarkMode_IsActive();
	DarkEnumParam param {};
	HBRUSH hbrBackground;
	if (dark) {
		hbrBackground = GetDarkBrush(DarkBrush_BackgroundBrush);
		param.theme = getDarkModeThemeName();
		param.explorerTheme = L"DarkMode_Explorer";
		param.textColor = DarkColor_ViewTextColor;
		param.backColor = DarkColor_ViewBackgroundColor;
		param.flag = DarkMode_SupportDarkTheme()? (DarkEnumFlag_Active | DarkEnumFlag_HandleTreeList) : (DarkEnumFlag_Active | DarkEnumFlag_HandleTreeList | DarkEnumFlag_NeedDarkTheme);
	} else {
		hbrBackground = AsPointer<HBRUSH, ULONG_PTR>(COLOR_3DFACE + 1);
		param.theme = L"Explorer";
		param.explorerTheme = L"Explorer";
		param.flag = DarkEnumFlag_HandleTreeList;
		param.textColor = GetSysColor(COLOR_WINDOWTEXT);
		param.backColor = GetSysColor(COLOR_WINDOW);
	}

	DarkMode_SetAppDarkMode(dark);
	SetClassLongPtr(hwnd, GCLP_HBRBACKGROUND, AsInteger<LONG_PTR>(hbrBackground));
	DarkMode_SetDarkTitleBar(hwnd, dark);
	MsgThemeChanged(hwnd, 0, 0);
	SetWindowTheme(hwndEdit, param.explorerTheme, nullptr);
	RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_FRAME);
	EnumThreadWindows(GetCurrentThreadId(), RefreshTopLevelProc, AsInteger<LPARAM>(&param));
}

void DarkMode_ApplyToBars(HWND hwndToolbar, HWND hwndReBar, HWND hwndStatus) noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (DarkMode_IsActive() || shell.active) {
		DWORD_PTR refData = 0;
		if (!GetWindowSubclass(hwndReBar, RebarSubclass, 0, &refData)) {
			SetWindowSubclass(hwndReBar, RebarSubclass, 0, 0);
		}
		COLORSCHEME scheme{};
		scheme.dwSize = sizeof(COLORSCHEME);
		const COLORREF chromeBack = shell.active ? shell.chromeBack : static_cast<COLORREF>(DarkColor_BackgroundColor);
		scheme.clrBtnHighlight = chromeBack;
		scheme.clrBtnShadow = chromeBack;
		SendMessage(hwndToolbar, TB_SETCOLORSCHEME, 0, AsInteger<LPARAM>(&scheme));
		if (auto hwndCtrl = SendMessage(hwndToolbar, TB_GETTOOLTIPS, 0, 0)) {
			SetWindowTheme(AsPointer<HWND>(hwndCtrl), DarkMode_IsActive() ? L"DarkMode_Explorer" : L"Explorer", nullptr);
		}
		if (!GetWindowSubclass(hwndStatus, StatusBarSubclass, 0, &refData)) {
			auto * const paint = static_cast<BufferedPaint *>(NP2HeapAlloc(sizeof(BufferedPaint)));
			SetWindowSubclass(hwndStatus, StatusBarSubclass, 0, AsInteger<DWORD_PTR>(paint));
		}
	}
}

NP2_noinline
void DarkMode_InitDialog(HWND hwnd, DWORD_PTR dwRefData) noexcept {
	if (DarkMode_IsActive()) {
		DarkEnumParam param {};
		param.theme = getDarkModeThemeName();
		param.explorerTheme = L"DarkMode_Explorer";
		param.textColor = DarkColor_ViewTextColor;
		param.backColor = DarkColor_ViewBackgroundColor;
		param.flag = DarkMode_SupportDarkTheme()? DarkEnumFlag_Active : (DarkEnumFlag_Active | DarkEnumFlag_NeedDarkTheme);

		DarkMode_SetDarkTitleBar(hwnd, TRUE);
		SetWindowSubclass(hwnd, DarkDialogProc, 0, dwRefData);
		EnumChildWindows(hwnd, DarkEnumChildProc, AsInteger<LPARAM>(&param));
	} else if (DarkMode_IsSupported() && (dwRefData == DialogRefData_MessageBox || dwRefData > DialogRefData_DefaultPosition)) {
		// subclass system dialog to allow toggle dark mode
		SetWindowSubclass(hwnd, DarkDialogProc, 0, dwRefData);
	}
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
	const bool dark = DarkMode_IsActive();
	LPCWSTR theme = dark ? L"DarkMode_Explorer" : L"Explorer";
	SetWindowTheme(hwndTV, theme, nullptr);
	if (dark) {
		TreeView_SetTextColor(hwndTV, DarkColor_ViewTextColor);
		TreeView_SetBkColor(hwndTV, DarkColor_ViewBackgroundColor);
		if (HWND hwndCtrl = TreeView_GetToolTips(hwndTV)) {
			SetWindowTheme(hwndCtrl, theme, nullptr);
		}
	}
}

NP2_noinline
void DarkMode_InitFileListView(HWND hwndLV) noexcept {
	InitWindowCommon(hwndLV);
	ListView_SetExtendedListViewStyle(hwndLV, /*LVS_EX_FULLROWSELECT|*/LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
	if (DarkMode_IsActive()) {
		ListView_SetTextColor(hwndLV, DarkColor_ViewTextColor);
		ListView_SetTextBkColor(hwndLV, DarkColor_ViewBackgroundColor);
		ListView_SetBkColor(hwndLV, DarkColor_ViewBackgroundColor);
		SetWindowTheme(hwndLV, L"DarkMode_Explorer", nullptr);
		if (HWND hwndCtrl = ListView_GetToolTips(hwndLV)) {
			SetWindowTheme(hwndCtrl, L"DarkMode_Explorer", nullptr);
		}
	}

	LVCOLUMN lvc{};
	lvc.mask = LVCF_FMT | LVCF_TEXT;
	lvc.fmt = LVCFMT_LEFT;
	ListView_InsertColumn(hwndLV, 0, &lvc);
}

namespace { // Main Editor Themed ScrollBars

struct EditScrollBarState {
	int hotBar = 0;       // 0, SB_VERT, SB_HORZ
	int dragBar = 0;      // 0, SB_VERT, SB_HORZ
	int dragOffset = 0;   // cursor offset inside thumb
	int dragTrackStart = 0;
	int dragTrackSpan = 0;
	int dragThumbSpan = 0;
	int dragMinPos = 0;
	int dragMaxScrollPos = 0;
	bool trackingLeave = false;
};

struct EditScrollGeom {
	bool visible = false;
	bool enabled = false;
	RECT bar{};
	RECT arrowStart{};
	RECT arrowEnd{};
	RECT track{};
	RECT thumb{};
	int thumbStart = 0;
	int thumbEnd = 0;
};

EditScrollGeom getEditScrollGeom(HWND hwnd, LONG objId, const RECT &rcWin, bool vertical) noexcept {
	EditScrollGeom g{};
	SCROLLBARINFO sbi{};
	sbi.cbSize = sizeof(sbi);
	if (!GetScrollBarInfo(hwnd, objId, &sbi)) {
		return g;
	}
	if (sbi.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)) {
		return g;
	}
	if (sbi.rcScrollBar.right <= sbi.rcScrollBar.left || sbi.rcScrollBar.bottom <= sbi.rcScrollBar.top) {
		return g;
	}
	g.visible = true;
	g.enabled = !(sbi.rgstate[0] & STATE_SYSTEM_UNAVAILABLE);
	g.bar = sbi.rcScrollBar;
	OffsetRect(&g.bar, -rcWin.left, -rcWin.top);
	const int btn = sbi.dxyLineButton;
	if (vertical) {
		g.arrowStart = { g.bar.left, g.bar.top, g.bar.right, g.bar.top + btn };
		g.arrowEnd = { g.bar.left, g.bar.bottom - btn, g.bar.right, g.bar.bottom };
		g.track = { g.bar.left, g.bar.top + btn, g.bar.right, g.bar.bottom - btn };
		g.thumbStart = sbi.xyThumbTop;
		g.thumbEnd = sbi.xyThumbBottom;
		g.thumb = { g.bar.left, g.bar.top + g.thumbStart, g.bar.right, g.bar.top + g.thumbEnd };
	} else {
		g.arrowStart = { g.bar.left, g.bar.top, g.bar.left + btn, g.bar.bottom };
		g.arrowEnd = { g.bar.right - btn, g.bar.top, g.bar.right, g.bar.bottom };
		g.track = { g.bar.left + btn, g.bar.top, g.bar.right - btn, g.bar.bottom };
		g.thumbStart = sbi.xyThumbTop;
		g.thumbEnd = sbi.xyThumbBottom;
		g.thumb = { g.bar.left + g.thumbStart, g.bar.top, g.bar.left + g.thumbEnd, g.bar.bottom };
	}
	return g;
}

void drawScrollArrow(HDC hdc, const RECT &rc, int dir, COLORREF color) noexcept {
	// dir: 0=up, 1=down, 2=left, 3=right
	const int cx = (rc.left + rc.right) / 2;
	const int cy = (rc.top + rc.bottom) / 2;
	const int half = std::max(2, std::min<int>(rc.right - rc.left, rc.bottom - rc.top) / 5);
	const int h = std::max(2, half - 1);
	POINT pts[3]{};
	switch (dir) {
	case 0: pts[0] = { cx, cy - h }; pts[1] = { cx - half, cy + h }; pts[2] = { cx + half, cy + h }; break;
	case 1: pts[0] = { cx, cy + h }; pts[1] = { cx - half, cy - h }; pts[2] = { cx + half, cy - h }; break;
	case 2: pts[0] = { cx - h, cy }; pts[1] = { cx + h, cy - half }; pts[2] = { cx + h, cy + half }; break;
	default: pts[0] = { cx + h, cy }; pts[1] = { cx - h, cy - half }; pts[2] = { cx - h, cy + half }; break;
	}
	const HPEN oldPen = SelectPen(hdc, static_cast<HPEN>(GetStockObject(NULL_PEN)));
	const HBRUSH oldBrush = SelectBrush(hdc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
	SetDCBrushColor(hdc, color);
	Polygon(hdc, pts, 3);
	SelectBrush(hdc, oldBrush);
	SelectPen(hdc, oldPen);
}

void paintSingleScrollBar(HDC hdc, const EditScrollGeom &g, const PersonalShellColors &shell, bool dark, bool vertical, bool hot, bool dragging, int dpi) noexcept {
	if (!g.visible) {
		return;
	}
	FillSolidRect(hdc, g.bar, shell.chromeBack);
	// 内侧 1px 柔和分隔线
	if (vertical) {
		const RECT line{ g.bar.left, g.bar.top, g.bar.left + 1, g.bar.bottom };
		FillSolidRect(hdc, line, shell.chromeBorder);
	} else {
		const RECT line{ g.bar.left, g.bar.top, g.bar.right, g.bar.top + 1 };
		FillSolidRect(hdc, line, shell.chromeBorder);
	}

	const COLORREF arrowColor = g.enabled
		? Chrome_MixColor(shell.chromeBack, shell.chromeText, (hot || dragging) ? 75 : 38)
		: Chrome_MixColor(shell.chromeBack, shell.chromeText, 18);
	drawScrollArrow(hdc, g.arrowStart, vertical ? 0 : 2, arrowColor);
	drawScrollArrow(hdc, g.arrowEnd, vertical ? 1 : 3, arrowColor);

	if (!g.enabled || g.thumbEnd <= g.thumbStart) {
		return;
	}

	const int pad = std::max(2, MulDiv(3, dpi, USER_DEFAULT_SCREEN_DPI));
	RECT rcThumb = g.thumb;
	if (vertical) {
		rcThumb.left += pad + 1;
		rcThumb.right -= pad;
	} else {
		rcThumb.top += pad + 1;
		rcThumb.bottom -= pad;
	}
	if (rcThumb.right <= rcThumb.left || rcThumb.bottom <= rcThumb.top) {
		return;
	}

	const int pct = dragging ? (dark ? 64 : 58) : hot ? (dark ? 48 : 44) : (dark ? 30 : 28);
	const COLORREF thumbColor = Chrome_MixColor(shell.chromeBack, shell.chromeText, pct);
	const int roundness = std::min<int>(rcThumb.right - rcThumb.left, rcThumb.bottom - rcThumb.top);
	const HPEN oldPen = SelectPen(hdc, static_cast<HPEN>(GetStockObject(NULL_PEN)));
	const HBRUSH oldBrush = SelectBrush(hdc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
	SetDCBrushColor(hdc, thumbColor);
	RoundRect(hdc, rcThumb.left, rcThumb.top, rcThumb.right, rcThumb.bottom, roundness, roundness);
	SelectBrush(hdc, oldBrush);
	SelectPen(hdc, oldPen);
}

void paintEditScrollBars(HWND hwnd, int hotBar, int dragBar) noexcept {
	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (!shell.active) {
		return;
	}
	RECT rcWin{};
	if (!GetWindowRect(hwnd, &rcWin)) {
		return;
	}
	const EditScrollGeom gv = getEditScrollGeom(hwnd, OBJID_VSCROLL, rcWin, true);
	const EditScrollGeom gh = getEditScrollGeom(hwnd, OBJID_HSCROLL, rcWin, false);
	if (!gv.visible && !gh.visible) {
		return;
	}
	HDC hdc = GetWindowDC(hwnd);
	if (!hdc) {
		return;
	}
	const bool dark = PersonalTheme_IsDark();
	const int dpi = static_cast<int>(g_uCurrentDPI ? g_uCurrentDPI : USER_DEFAULT_SCREEN_DPI);
	paintSingleScrollBar(hdc, gv, shell, dark, true, hotBar == SB_VERT, dragBar == SB_VERT, dpi);
	paintSingleScrollBar(hdc, gh, shell, dark, false, hotBar == SB_HORZ, dragBar == SB_HORZ, dpi);
	if (gv.visible && gh.visible) {
		const RECT rcCorner{ gv.bar.left, gh.bar.top, gv.bar.right, gh.bar.bottom };
		FillSolidRect(hdc, rcCorner, shell.chromeBack);
	}
	ReleaseDC(hwnd, hdc);
}

LRESULT CALLBACK EditScrollBarSubclass(HWND hwnd, UINT umsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept {
	auto * const state = AsPointer<EditScrollBarState *>(dwRefData);
	if (umsg == WM_NCDESTROY) {
		RemoveWindowSubclass(hwnd, EditScrollBarSubclass, uIdSubclass);
		NP2HeapFree(state);
		return DefSubclassProc(hwnd, umsg, wParam, lParam);
	}

	const PersonalShellColors shell = PersonalTheme_ShellColors();
	if (!shell.active) {
		if (state->dragBar) {
			state->dragBar = 0;
			ReleaseCapture();
		}
		state->hotBar = 0;
		state->trackingLeave = false;
		return DefSubclassProc(hwnd, umsg, wParam, lParam);
	}

	switch (umsg) {
	case WM_NCPAINT:
		paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
		return 0;

	case WM_NCMOUSEMOVE: {
		const int bar = (wParam == HTVSCROLL) ? SB_VERT : (wParam == HTHSCROLL) ? SB_HORZ : 0;
		if (bar != 0 && !state->trackingLeave) {
			TRACKMOUSEEVENT tme{ sizeof(tme), TME_NONCLIENT | TME_LEAVE, hwnd, 0 };
			state->trackingLeave = TrackMouseEvent(&tme) != FALSE;
		}
		if (bar != state->hotBar) {
			state->hotBar = bar;
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
		}
		if (bar != 0) {
			return 0;
		}
		break;
	}

	case WM_NCMOUSELEAVE:
		state->trackingLeave = false;
		if (state->hotBar != 0) {
			state->hotBar = 0;
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
		}
		break;

	case WM_NCLBUTTONDOWN:
	case WM_NCLBUTTONDBLCLK: {
		const int bar = (wParam == HTVSCROLL) ? SB_VERT : (wParam == HTHSCROLL) ? SB_HORZ : 0;
		if (bar == 0) {
			break;
		}
		const bool vertical = (bar == SB_VERT);
		RECT rcWin{};
		GetWindowRect(hwnd, &rcWin);
		const EditScrollGeom g = getEditScrollGeom(hwnd, vertical ? OBJID_VSCROLL : OBJID_HSCROLL, rcWin, vertical);
		if (!g.visible || !g.enabled) {
			return 0;
		}
		POINT pt{ GET_X_LPARAM(lParam) - rcWin.left, GET_Y_LPARAM(lParam) - rcWin.top };
		const UINT scrollMsg = vertical ? WM_VSCROLL : WM_HSCROLL;
		if (PtInRect(&g.arrowStart, pt)) {
			SendMessage(hwnd, scrollMsg, SB_LINEUP, 0);
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
			return 0;
		}
		if (PtInRect(&g.arrowEnd, pt)) {
			SendMessage(hwnd, scrollMsg, SB_LINEDOWN, 0);
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
			return 0;
		}
		if (g.thumbEnd > g.thumbStart && PtInRect(&g.thumb, pt)) {
			SCROLLINFO si{ sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS };
			if (!GetScrollInfo(hwnd, bar, &si)) {
				return 0;
			}
			const int maxScrollPos = std::max(si.nMin, si.nMax - static_cast<int>(si.nPage) + 1);
			if (maxScrollPos <= si.nMin) {
				return 0;
			}
			state->dragBar = bar;
			state->dragTrackStart = vertical ? g.track.top : g.track.left;
			state->dragTrackSpan = vertical ? (g.track.bottom - g.track.top) : (g.track.right - g.track.left);
			state->dragThumbSpan = g.thumbEnd - g.thumbStart;
			state->dragMinPos = si.nMin;
			state->dragMaxScrollPos = maxScrollPos;
			state->dragOffset = (vertical ? pt.y : pt.x) - (vertical ? g.thumb.top : g.thumb.left);
			SetCapture(hwnd);
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
			return 0;
		}
		if (PtInRect(&g.track, pt)) {
			const bool before = vertical ? (pt.y < g.thumb.top) : (pt.x < g.thumb.left);
			SendMessage(hwnd, scrollMsg, before ? SB_PAGEUP : SB_PAGEDOWN, 0);
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
			return 0;
		}
		return 0;
	}

	case WM_MOUSEMOVE:
		if (state->dragBar != 0) {
			const bool vertical = (state->dragBar == SB_VERT);
			RECT rcWin{};
			GetWindowRect(hwnd, &rcWin);
			POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
			ClientToScreen(hwnd, &pt);
			const int coord = (vertical ? (pt.y - rcWin.top) : (pt.x - rcWin.left)) - state->dragOffset;
			const int avail = state->dragTrackSpan - state->dragThumbSpan;
			int target = state->dragMinPos;
			if (avail > 0) {
				const int delta = std::clamp(coord - state->dragTrackStart, 0, avail);
				target = state->dragMinPos + static_cast<int>(
					(static_cast<long long>(delta) * (state->dragMaxScrollPos - state->dragMinPos) + avail / 2) / avail);
			}
			// 2613 = SCI_SETFIRSTVISIBLELINE, 2397 = SCI_SETXOFFSET
			SendMessage(hwnd, vertical ? 2613u : 2397u, static_cast<WPARAM>(target), 0);
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
			return 0;
		}
		break;

	case WM_LBUTTONUP:
	case WM_CAPTURECHANGED:
		if (state->dragBar != 0) {
			state->dragBar = 0;
			if (umsg == WM_LBUTTONUP && GetCapture() == hwnd) {
				ReleaseCapture();
			}
			paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
			if (umsg == WM_LBUTTONUP) {
				return 0;
			}
		}
		break;

	case WM_PAINT:
	case WM_VSCROLL:
	case WM_HSCROLL:
	case WM_MOUSEWHEEL:
	case WM_MOUSEHWHEEL:
	case WM_SIZE:
	case WM_KEYDOWN: {
		const LRESULT res = DefSubclassProc(hwnd, umsg, wParam, lParam);
		paintEditScrollBars(hwnd, state->hotBar, state->dragBar);
		return res;
	}

	default:
		break;
	}

	return DefSubclassProc(hwnd, umsg, wParam, lParam);
}

}

void DarkMode_AttachEditScrollBar(HWND hwnd) noexcept {
	if (!hwnd) {
		return;
	}
	DWORD_PTR refData = 0;
	if (!GetWindowSubclass(hwnd, EditScrollBarSubclass, 0, &refData)) {
		auto * const state = static_cast<EditScrollBarState *>(NP2HeapAlloc(sizeof(EditScrollBarState)));
		if (state) {
			SetWindowSubclass(hwnd, EditScrollBarSubclass, 0, AsInteger<DWORD_PTR>(state));
		}
	}
}
