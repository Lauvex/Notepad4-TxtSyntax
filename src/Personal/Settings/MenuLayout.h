#pragma once

#include <windows.h>
#include <string>

inline constexpr bool MenuLayout_DefaultGrouped = true;

// Builds a fresh menu from the localized official resource. The custom layout
// only moves menu items; command IDs and their handlers stay shared.
HMENU MenuLayout_Create(HINSTANCE resourceInstance, bool custom) noexcept;
std::wstring MenuLayout_GetLabel(const wchar_t *text);
