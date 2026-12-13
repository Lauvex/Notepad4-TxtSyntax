#pragma once

#include "EditLexer.h"

// 个人版统一的 UI 语言判断：简体中文返回 true，英文/繁中/港澳返回 false。
bool Personal_IsChineseUI() noexcept;

struct PersonalDialogColors {
	COLORREF panel, field, text, border;
};

struct PersonalShellColors {
	bool active;
	COLORREF captionBack;
	COLORREF captionText;
	COLORREF chromeBack;
	COLORREF chromeHot;
	COLORREF chromePressed;
	COLORREF chromeText;
	COLORREF chromeDisabledText;
	COLORREF chromeBorder;
};

bool PersonalTheme_IsDark() noexcept;
PersonalDialogColors PersonalTheme_DialogColors() noexcept;
PersonalShellColors PersonalTheme_ShellColors() noexcept;
COLORREF Chrome_MixColor(COLORREF first, COLORREF second, int secondPercent) noexcept;

LPCWSTR ThemePreset_GetPath(int theme, bool installed = true) noexcept;
bool ThemePreset_Exists(int theme) noexcept;
LPCWSTR PersonalTheme_FallbackStyle(int theme, LPCWSTR section, LPCWSTR key) noexcept;
