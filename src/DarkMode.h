// This file is part of Notepad4.
// See License.txt for details about distribution and modification.
#pragma once

enum DialogRefData {
	DialogRefData_CenterParent,
	DialogRefData_MessageBox,
	DialogRefData_RightBottom,
	DialogRefData_DefaultPosition,
	DialogRefData_ThemeOnly,
	DialogRefData_CustomizeToolbar,
	DialogRefData_MaxValue,
};

void DialogHook_Start(DWORD_PTR dwRefData) noexcept;
void DialogHook_Stop() noexcept;
int ShowCenteredMessageBox(HWND owner, LPCWSTR text, LPCWSTR title, UINT flags) noexcept;
void DarkMode_Init() noexcept;
void DarkMode_Cleanup() noexcept;
void DarkMode_InitDialog(HWND hwnd, DWORD_PTR dwRefData = DialogRefData_CenterParent) noexcept;
void DarkMode_ApplyDialogTheme(HWND hwnd) noexcept;
void DarkMode_RefreshDialogs(HWND owner) noexcept;
HWND Dialog_SetCommandSource(HWND source) noexcept;
HWND Dialog_CommandParent(HWND owner) noexcept;
void DarkMode_InitTreeView(HWND hwndTV) noexcept;
void DarkMode_InitFileListView(HWND hwndLV) noexcept;
