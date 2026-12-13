// This file is part of Notepad4 TxtSyntax.
// See License.txt for details about distribution and modification.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"
#include "Notepad4.h"
#include "Styles.h"
#include "Personal/Theme/PersonalThemes.h"

extern LANGID uiLanguage;
extern WCHAR szIniFile[MAX_PATH];

namespace {

constexpr LPCWSTR kThemePresetFiles[] = {
	nullptr, // StyleTheme_Light -> szIniFile
	L"Notepad4 DarkTheme.ini",
	L"Notepad4 Solarized Light.ini",
	L"Notepad4 Pine Light.ini",
	L"Notepad4 Gruvbox Light.ini",
	L"Notepad4 One Dark.ini",
	L"Notepad4 Gruvbox Dark.ini",
	L"Notepad4 Pine Dark.ini",
};

} // namespace

bool Personal_IsChineseUI() noexcept {
	const LANGID language = uiLanguage == LANG_USER_DEFAULT ? GetUserDefaultUILanguage() : uiLanguage;
	return PRIMARYLANGID(language) == LANG_CHINESE
		&& SUBLANGID(language) != SUBLANG_CHINESE_TRADITIONAL
		&& SUBLANGID(language) != SUBLANG_CHINESE_HONGKONG
		&& SUBLANGID(language) != SUBLANG_CHINESE_MACAU;
}

bool StyleTheme_IsDark(int theme) noexcept {
	return theme == StyleTheme_Dark
		|| theme == StyleTheme_OneDark
		|| theme == StyleTheme_GruvboxDark
		|| theme == StyleTheme_PineDark;
}

bool PersonalTheme_IsDark() noexcept {
	return StyleTheme_IsDark(styleThemeActive);
}

PersonalDialogColors PersonalTheme_DialogColors() noexcept {
	if (PersonalTheme_IsDark()) {
		return {RGB(38, 38, 38), RGB(28, 28, 28), RGB(245, 245, 245), RGB(106, 106, 106)};
	}
	return {GetSysColor(COLOR_3DFACE), GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_3DSHADOW)};
}

PersonalShellColors PersonalTheme_ShellColors() noexcept {
	switch (styleThemeActive) {
	case StyleTheme_SolarizedLight:
		return {true, RGB(0xEE, 0xE8, 0xD5), RGB(0x58, 0x6E, 0x75), RGB(0xEE, 0xE8, 0xD5), RGB(0xE3, 0xDC, 0xC6), RGB(0xD8, 0xD0, 0xB8), RGB(0x58, 0x6E, 0x75), RGB(0x93, 0xA1, 0xA1), RGB(0xD4, 0xCC, 0xB4)};
	case StyleTheme_PineLight:
		return {true, RGB(0xE4, 0xEC, 0xE5), RGB(0x26, 0x38, 0x2E), RGB(0xE4, 0xEC, 0xE5), RGB(0xD6, 0xE2, 0xD8), RGB(0xC8, 0xD8, 0xCB), RGB(0x26, 0x38, 0x2E), RGB(0x6A, 0x7F, 0x73), RGB(0xC5, 0xD4, 0xC8)};
	case StyleTheme_GruvboxLight:
		return {true, RGB(0xEB, 0xDB, 0xB2), RGB(0x3C, 0x38, 0x36), RGB(0xEB, 0xDB, 0xB2), RGB(0xDF, 0xCD, 0x9F), RGB(0xD5, 0xC0, 0x8D), RGB(0x3C, 0x38, 0x36), RGB(0x7C, 0x6F, 0x64), RGB(0xCE, 0xBC, 0x8E)};
	case StyleTheme_OneDark:
		return {true, RGB(0x21, 0x25, 0x2B), RGB(0xAB, 0xB2, 0xBF), RGB(0x21, 0x25, 0x2B), RGB(0x2C, 0x31, 0x3A), RGB(0x35, 0x3B, 0x45), RGB(0xAB, 0xB2, 0xBF), RGB(0x63, 0x6B, 0x78), RGB(0x3A, 0x40, 0x4B)};
	case StyleTheme_GruvboxDark:
		return {true, RGB(0x1D, 0x20, 0x21), RGB(0xEB, 0xDB, 0xB2), RGB(0x1D, 0x20, 0x21), RGB(0x32, 0x30, 0x2F), RGB(0x3C, 0x38, 0x36), RGB(0xEB, 0xDB, 0xB2), RGB(0x92, 0x83, 0x74), RGB(0x45, 0x40, 0x3D)};
	case StyleTheme_PineDark:
		return {true, RGB(0x18, 0x1D, 0x1A), RGB(0xD5, 0xE2, 0xDA), RGB(0x18, 0x1D, 0x1A), RGB(0x26, 0x30, 0x2A), RGB(0x30, 0x3D, 0x35), RGB(0xD5, 0xE2, 0xDA), RGB(0x6D, 0x80, 0x75), RGB(0x34, 0x42, 0x39)};
	default:
		return {};
	}
}

COLORREF Chrome_MixColor(COLORREF first, COLORREF second, int secondPercent) noexcept {
	const int p = std::clamp(secondPercent, 0, 100);
	const int q = 100 - p;
	const auto mix = [p, q](int a, int b) noexcept {
		return static_cast<BYTE>((a * q + b * p + 50) / 100);
	};
	return RGB(
		mix(GetRValue(first), GetRValue(second)),
		mix(GetGValue(first), GetGValue(second)),
		mix(GetBValue(first), GetBValue(second)));
}

LPCWSTR ThemePreset_GetPath(int theme, bool installed) noexcept {
	UNREFERENCED_PARAMETER(installed);
	static WCHAR themePath[MAX_PATH]{};
	if (theme <= StyleTheme_Light || theme > StyleTheme_Max) {
		return szIniFile;
	}
	const LPCWSTR fileName = kThemePresetFiles[theme];
	if (!fileName) {
		return szIniFile;
	}
	lstrcpynW(themePath, szIniFile, MAX_PATH);
	lstrcpyW(PathFindFileNameW(themePath), fileName);
	if (!PathFileExistsW(themePath)) {
		WCHAR shipped[MAX_PATH]{};
		lstrcpynW(shipped, szExeRealPath, MAX_PATH);
		lstrcpyW(PathFindFileNameW(shipped), fileName);
		if (PathFileExistsW(shipped)) {
			CopyFileW(shipped, themePath, TRUE);
		}
	}
	return themePath;
}

bool ThemePreset_Exists(int theme) noexcept {
	return theme >= StyleTheme_Light && theme <= StyleTheme_Max;
}
