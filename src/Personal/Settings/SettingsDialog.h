#pragma once

#include <windows.h>

void SettingsDialog_Show(HWND owner, const HMENU &mainMenu);
bool SettingsDialog_HandleMessage(MSG *message) noexcept;
bool SettingsDialog_KeepMenuOpen(UINT command) noexcept;
void SettingsDialog_Refresh();
