#include "TabOpenRouter.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"

TabStartupLock::TabStartupLock(LPCWSTR windowClass, bool enabled) noexcept {
	if (!enabled) return;
	WCHAR name[96]{};
	wsprintfW(name, L"Local\\Notepad4-TxtSyntax.TabStartup.%s", windowClass);
	mutex = CreateMutexW(nullptr, FALSE, name);
	if (mutex) {
		const DWORD result = WaitForSingleObject(mutex, 10000);
		owned = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
	}
}

TabStartupLock::~TabStartupLock() noexcept {
	Release();
	if (mutex) CloseHandle(mutex);
}

void TabStartupLock::Release() noexcept {
	if (owned) {
		ReleaseMutex(mutex);
		owned = false;
	}
}

HWND TabSession_FindWindow(LPCWSTR windowClass) noexcept {
	HWND window = nullptr;
	while ((window = FindWindowExW(nullptr, window, windowClass, nullptr)) != nullptr) {
		if (GetPropW(window, TabSessionWindowProperty)) return window;
	}
	return nullptr;
}

bool TabSession_Send(HWND window, const std::vector<std::wstring> &files) noexcept {
	if (!window || files.empty()) return false;
	std::wstring payload;
	for (const auto &file : files) {
		payload.append(file);
		payload.push_back(L'\0');
	}
	payload.push_back(L'\0');
	COPYDATASTRUCT message{TabSessionFilesMessage, static_cast<DWORD>(payload.size() * sizeof(WCHAR)), payload.data()};
	DWORD_PTR received = 0;
	if (!SendMessageTimeoutW(window, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&message),
		SMTO_ABORTIFHUNG | SMTO_BLOCK, 2500, &received) || !received) return false;
	if (IsIconic(window)) ShowWindowAsync(window, SW_RESTORE);
	SetForegroundWindow(window);
	return true;
}

bool TabSession_Receive(const COPYDATASTRUCT &message, std::vector<std::wstring> &files) noexcept {
	if (!message.lpData || message.cbData < 3 * sizeof(WCHAR) || message.cbData > 1024 * 1024
		|| message.cbData % sizeof(WCHAR)) return false;
	LPCWSTR current = static_cast<LPCWSTR>(message.lpData);
	const LPCWSTR end = current + message.cbData / sizeof(WCHAR);
	if (end[-1] || end[-2]) return false;
	std::vector<std::wstring> parsed;
	while (current < end - 1) {
		const LPCWSTR next = std::find(current, end, L'\0');
		if (next == current || next - current >= MAX_PATH || next == end) return false;
		parsed.emplace_back(current, next);
		current = next + 1;
	}
	if (parsed.empty()) return false;
	for (auto &file : parsed) files.push_back(std::move(file));
	return true;
}

std::wstring TabSession_ResolvePath(LPCWSTR file, LPCWSTR workingDirectory) {
	WCHAR expanded[MAX_PATH]{};
	WCHAR path[MAX_PATH]{};
	if (ExpandEnvironmentStringsEx(file, expanded)) file = expanded;
	if (!PathCombineW(path, workingDirectory, file)) return file;
	return path;
}
