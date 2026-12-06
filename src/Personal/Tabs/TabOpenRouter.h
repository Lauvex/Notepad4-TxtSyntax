// Startup coordination and file handoff for Notepad4's tabbed mode.
#pragma once

#include <windows.h>
#include <string>
#include <vector>

inline constexpr wchar_t TabSessionWindowProperty[] = L"Notepad4.TxtSyntax.Tabs";
inline constexpr ULONG_PTR TabSessionFilesMessage = 0x4E345446;
constexpr UINT TabSessionDispatchMessage = WM_APP + 9;

class TabStartupLock {
public:
	explicit TabStartupLock(LPCWSTR windowClass, bool enabled) noexcept;
	~TabStartupLock() noexcept;
	void Release() noexcept;

	TabStartupLock(const TabStartupLock &) = delete;
	TabStartupLock &operator=(const TabStartupLock &) = delete;

private:
	HANDLE mutex = nullptr;
	bool owned = false;
};

HWND TabSession_FindWindow(LPCWSTR windowClass) noexcept;
bool TabSession_Send(HWND window, const std::vector<std::wstring> &files) noexcept;
bool TabSession_Receive(const COPYDATASTRUCT &message, std::vector<std::wstring> &files) noexcept;
std::wstring TabSession_ResolvePath(LPCWSTR file, LPCWSTR workingDirectory);
