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
	L"Notepad4 Tango Warm Dark.ini",
	L"Notepad4 Gruvbox Dark.ini",
	L"Notepad4 Gruvbox Light.ini",
	L"Notepad4 One Dark.ini",
	L"Notepad4 GitHub Light.ini",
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
		|| theme == StyleTheme_TangoWarmDark
		|| theme == StyleTheme_GruvboxDark
		|| theme == StyleTheme_OneDark;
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
