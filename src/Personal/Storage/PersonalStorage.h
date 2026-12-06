#pragma once

#include <windows.h>

// Personal backup features are intentionally isolated from the editor's file I/O.

bool PersonalStorage_GetDataFolder(LPWSTR path, LPCWSTR subfolder, bool create) noexcept;
struct WebDAVSettings;
void PersonalStorage_BackupOnExit(const WebDAVSettings *cloud) noexcept;
using PersonalStorage_ApplySettings = void (*)(HWND window, bool editor, bool themes) noexcept;
void PersonalStorage_ShowConfigManager(HINSTANCE instance, HWND parent, const WebDAVSettings &cloud,
	bool &cloudEnabled, bool &backupOnExit, PersonalStorage_ApplySettings applySettings) noexcept;
bool PersonalStorage_ResetSettings() noexcept;
void PersonalStorage_ApplyPendingImport() noexcept;

struct WebDAVSettings {
	WCHAR url[1024]{};
	WCHAR user[128]{};
	WCHAR proxy[512]{};
};

bool PersonalStorage_ConfigureWebDAV(HINSTANCE instance, HWND parent, WebDAVSettings &settings) noexcept;
