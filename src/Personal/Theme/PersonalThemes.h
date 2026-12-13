#pragma once

#include "EditLexer.h"

// 个人版统一的 UI 语言判断：简体中文返回 true，英文/繁中/港澳返回 false。
bool Personal_IsChineseUI() noexcept;

struct PersonalDialogColors {
	COLORREF panel, field, text, border;
};

bool PersonalTheme_IsDark() noexcept;
PersonalDialogColors PersonalTheme_DialogColors() noexcept;
COLORREF Chrome_MixColor(COLORREF first, COLORREF second, int secondPercent) noexcept;

LPCWSTR ThemePreset_GetPath(int theme, bool installed = true) noexcept;
bool ThemePreset_Exists(int theme) noexcept;
