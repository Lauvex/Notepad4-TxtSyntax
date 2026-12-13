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
		return {true, RGB(0xEE, 0xE8, 0xD5), RGB(0x18, 0x22, 0x26), RGB(0xEE, 0xE8, 0xD5), RGB(0xE0, 0xD7, 0xBE), RGB(0xD3, 0xC9, 0xAE), RGB(0x18, 0x22, 0x26), RGB(0x52, 0x60, 0x66), RGB(0xC9, 0xBF, 0xA4)};
	case StyleTheme_PineLight:
		return {true, RGB(0xE4, 0xEC, 0xE5), RGB(0x10, 0x1C, 0x15), RGB(0xE4, 0xEC, 0xE5), RGB(0xD3, 0xE0, 0xD5), RGB(0xC3, 0xD4, 0xC6), RGB(0x10, 0x1C, 0x15), RGB(0x4A, 0x5D, 0x52), RGB(0xBA, 0xCA, 0xBD)};
	case StyleTheme_GruvboxLight:
		return {true, RGB(0xEB, 0xDB, 0xB2), RGB(0x1C, 0x1A, 0x19), RGB(0xEB, 0xDB, 0xB2), RGB(0xDD, 0xC9, 0x99), RGB(0xD0, 0xB9, 0x84), RGB(0x1C, 0x1A, 0x19), RGB(0x5A, 0x50, 0x47), RGB(0xC5, 0xB1, 0x82)};
	case StyleTheme_OneDark:
		return {true, RGB(0x21, 0x25, 0x2B), RGB(0xE8, 0xEE, 0xF7), RGB(0x21, 0x25, 0x2B), RGB(0x2E, 0x34, 0x3E), RGB(0x38, 0x3F, 0x4B), RGB(0xE8, 0xEE, 0xF7), RGB(0x8B, 0x95, 0xA5), RGB(0x3A, 0x40, 0x4B)};
	case StyleTheme_GruvboxDark:
		return {true, RGB(0x1D, 0x20, 0x21), RGB(0xFB, 0xF1, 0xC7), RGB(0x1D, 0x20, 0x21), RGB(0x32, 0x30, 0x2F), RGB(0x3C, 0x38, 0x36), RGB(0xFB, 0xF1, 0xC7), RGB(0xB0, 0xA0, 0x8E), RGB(0x45, 0x40, 0x3D)};
	case StyleTheme_PineDark:
		return {true, RGB(0x18, 0x1D, 0x1A), RGB(0xEE, 0xF6, 0xF1), RGB(0x18, 0x1D, 0x1A), RGB(0x27, 0x31, 0x2B), RGB(0x31, 0x3E, 0x36), RGB(0xEE, 0xF6, 0xF1), RGB(0x93, 0xA8, 0x9C), RGB(0x34, 0x42, 0x39)};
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

LPCWSTR PersonalTheme_FallbackStyle(int theme, LPCWSTR section, LPCWSTR key) noexcept {
	if (!section || !key) {
		return nullptr;
	}
	struct FallbackPalette {
		LPCWSTR defStyle;
		LPCWSTR margin;
		LPCWSTR curLine;
		LPCWSTR caret;
		LPCWSTR brace;
		LPCWSTR txtDef;
		LPCWSTR txtH1;
		LPCWSTR txtComment;
		LPCWSTR txtLink;
		LPCWSTR txtVar;
		LPCWSTR txtNum;
		LPCWSTR txtOp;
		LPCWSTR txtStr;
		LPCWSTR txtRegex;
		LPCWSTR txtSym;
	};
	const FallbackPalette *pal = nullptr;
	static constexpr FallbackPalette kSolarizedLight{
		L"font:$(Text); fore:#2F3E46; back:#FDF6E3", L"size:-2; fore:#586E75; back:#EEE8D5",
		L"back:#E8DFC4; alpha:40", L"fore:#2F3E46; back:#2F3E46", L"fore:#9A6E00; alpha:70",
		L"fore:#2F3E46; back:#FDF6E3", L"bold; fore:#9A6E00", L"fore:#6F8A00",
		L"fore:#1F8A84", L"fore:#1F6F97", L"fore:#B03060", L"fore:#A5461A",
		L"fore:#B03026", L"fore:#5C63B8", L"fore:#586E75"
	};
	static constexpr FallbackPalette kPineLight{
		L"font:$(Text); fore:#26382E; back:#F4F7F4", L"size:-2; fore:#556B5E; back:#E4ECE5",
		L"back:#E6EFE7; alpha:80", L"fore:#2E6F4E; back:#2E6F4E", L"fore:#2E6F4E; alpha:50",
		L"fore:#26382E; back:#F4F7F4", L"bold; fore:#1F5C42", L"fore:#556B5E",
		L"fore:#1E6A75", L"fore:#9E473D", L"fore:#9A6324", L"fore:#5A6B41",
		L"fore:#2B6E44", L"fore:#6E4C85", L"fore:#556B5E"
	};
	static constexpr FallbackPalette kGruvboxLight{
		L"font:$(Text); fore:#3C3836; back:#FBF1C7", L"size:-2; fore:#665C54; back:#EBDBB2",
		L"back:#EBDBB2; alpha:55", L"fore:#3C3836; back:#3C3836", L"fore:#AF3A03; alpha:60",
		L"fore:#3C3836; back:#FBF1C7", L"bold; fore:#B57614", L"fore:#7C6F64",
		L"fore:#427B58", L"fore:#076678", L"fore:#8F3F71", L"fore:#AF3A03",
		L"fore:#79740E", L"fore:#8F3F71", L"fore:#665C54"
	};
	static constexpr FallbackPalette kOneDark{
		L"font:$(Text); fore:#ABB2BF; back:#282C34", L"size:-2; fore:#636B78; back:#21252B",
		L"back:#2C313A; alpha:60", L"fore:#528BFF; back:#528BFF", L"fore:#528BFF; alpha:70",
		L"fore:#ABB2BF; back:#282C34", L"bold; fore:#61AFEF", L"fore:#5C6370",
		L"fore:#56B6C2", L"fore:#E06C75", L"fore:#D19A66", L"fore:#E5C07B",
		L"fore:#98C379", L"fore:#C678DD", L"fore:#7F848E"
	};
	static constexpr FallbackPalette kGruvboxDark{
		L"font:$(Text); fore:#EBDBB2; back:#282828", L"size:-2; fore:#928374; back:#32302F",
		L"back:#3C3836; alpha:45", L"fore:#EBDBB2; back:#EBDBB2", L"fore:#FABD2F; alpha:70",
		L"fore:#EBDBB2; back:#282828", L"bold; fore:#FABD2F", L"fore:#928374",
		L"fore:#83A598", L"fore:#FB4934", L"fore:#D3869B", L"fore:#FE8019",
		L"fore:#B8BB26", L"fore:#D3869B", L"fore:#A89984"
	};
	static constexpr FallbackPalette kPineDark{
		L"font:$(Text); fore:#D5E2DA; back:#1E2421", L"size:-2; fore:#6D8075; back:#181D1A",
		L"back:#26302A; alpha:70", L"fore:#78B892; back:#78B892", L"fore:#78B892; alpha:60",
		L"fore:#D5E2DA; back:#1E2421", L"bold; fore:#8FD1AA", L"fore:#6D8075",
		L"fore:#6FB8C2", L"fore:#D9847A", L"fore:#D6A86E", L"fore:#B5C47C",
		L"fore:#87C496", L"fore:#B99AD1", L"fore:#8DA396"
	};
	switch (theme) {
	case StyleTheme_SolarizedLight: pal = &kSolarizedLight; break;
	case StyleTheme_PineLight:      pal = &kPineLight; break;
	case StyleTheme_GruvboxLight:   pal = &kGruvboxLight; break;
	case StyleTheme_OneDark:        pal = &kOneDark; break;
	case StyleTheme_GruvboxDark:    pal = &kGruvboxDark; break;
	case StyleTheme_PineDark:       pal = &kPineDark; break;
	default: return nullptr;
	}
	if (lstrcmpiW(section, L"Global Styles") == 0) {
		if (lstrcmpiW(key, L"Default Code Style") == 0) return pal->defStyle;
		if (lstrcmpiW(key, L"Default Text Style") == 0) return pal->defStyle;
		if (lstrcmpiW(key, L"Margin and Line Number") == 0) return pal->margin;
		if (lstrcmpiW(key, L"Current Line") == 0) return pal->curLine;
		if (lstrcmpiW(key, L"Caret") == 0) return pal->caret;
		if (lstrcmpiW(key, L"Matching Brace") == 0) return pal->brace;
		return nullptr;
	}
	if (lstrcmpiW(section, L"TXT Syntax") == 0) {
		if (lstrcmpiW(key, L"Default") == 0) return pal->txtDef;
		if (lstrcmpiW(key, L"Header 1") == 0) return pal->txtH1;
		if (lstrcmpiW(key, L"Comment") == 0) return pal->txtComment;
		if (lstrcmpiW(key, L"Link") == 0) return pal->txtLink;
		if (lstrcmpiW(key, L"Variable") == 0) return pal->txtVar;
		if (lstrcmpiW(key, L"Number") == 0) return pal->txtNum;
		if (lstrcmpiW(key, L"Operator") == 0) return pal->txtOp;
		if (lstrcmpiW(key, L"String") == 0) return pal->txtStr;
		if (lstrcmpiW(key, L"Regex") == 0) return pal->txtRegex;
		if (lstrcmpiW(key, L"Symbol") == 0) return pal->txtSym;
	}
	return nullptr;
}
