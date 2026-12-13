// 纯 UI 层：WebDAV 连接设置对话框与备份/恢复管理对话框（全部网络请求异步执行）。
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <commdlg.h>
#include <uxtheme.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "Personal/Storage/PersonalStorage.h"
#include "Personal/Storage/WebDavClient.h"
#include "Personal/Storage/ConfigArchive.h"
#include "Personal/Theme/PersonalThemes.h"
#include "Helpers.h"
#include "DarkMode.h"
#include "Styles.h"
#include "resource.h"

namespace {

constexpr UINT WM_APP_WEBDAV_TEST_DONE = WM_APP + 31;
constexpr UINT WM_APP_CLOUD_DONE = WM_APP + 32;

LPCWSTR LocalText(LPCWSTR english, LPCWSTR chinese) noexcept {
	return Personal_IsChineseUI() ? chinese : english;
}

struct DialogChildAnchor {
	HWND hwnd = nullptr;
	RECT initialRect{};
	int id = 0;
	enum class Mode { TopLeft, TopRight, TopStretchW, MiddleStretchBoth, BottomLeft, BottomRight, BottomStretchW } mode = Mode::TopLeft;
};

struct DialogResizeState {
	SIZE initialClient{};
	UINT initialDpi = USER_DEFAULT_SCREEN_DPI;
	std::vector<DialogChildAnchor> anchors;
};

void CaptureDialogAnchors(HWND dialog, DialogResizeState &state, HWND versionsList = nullptr) {
	state.anchors.clear();
	RECT client{};
	GetClientRect(dialog, &client);
	state.initialClient = {client.right, client.bottom};
	state.initialDpi = GetWindowDPI(dialog);
	RECT splitRect{};
	if (versionsList) {
		GetWindowRect(versionsList, &splitRect);
		MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&splitRect), 2);
	}
	for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
		RECT rc{};
		GetWindowRect(child, &rc);
		MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&rc), 2);
		const int id = GetDlgCtrlID(child);
		DialogChildAnchor::Mode mode = DialogChildAnchor::Mode::TopLeft;
		if (versionsList) {
			if (child == versionsList) {
				mode = DialogChildAnchor::Mode::MiddleStretchBoth;
			} else if (rc.top >= splitRect.bottom) {
				if (id == IDC_CONFIG_DELETE_VERSION || id == IDC_CONFIG_CREATE_VERSION
					|| id == IDC_CONFIG_RESTORE_VERSION || id == IDCANCEL) {
					mode = DialogChildAnchor::Mode::BottomRight;
				} else if (id == IDC_CONFIG_HISTORY_STATUS || (rc.right - rc.left) > state.initialClient.cx * 55 / 100) {
					mode = DialogChildAnchor::Mode::BottomStretchW;
				} else {
					mode = DialogChildAnchor::Mode::BottomLeft;
				}
			} else {
				if (id == IDC_CONFIG_CONNECTION || id == IDC_CONFIG_REFRESH) {
					mode = DialogChildAnchor::Mode::TopRight;
				} else if ((rc.right - rc.left) > state.initialClient.cx * 75 / 100) {
					mode = DialogChildAnchor::Mode::TopStretchW;
				}
			}
		} else {
			// WebDAV dialog: 按钮贴右下，编辑框和状态文本随宽度拉伸。
			if (id == IDC_WEBDAV_TEST || id == IDOK || id == IDCANCEL) {
				mode = DialogChildAnchor::Mode::BottomRight;
			} else {
				mode = DialogChildAnchor::Mode::TopStretchW;
			}
		}
		state.anchors.push_back({child, rc, id, mode});
	}
}

void RescaleDialogAnchors(DialogResizeState &state, UINT newDpi) noexcept {
	if (!newDpi || !state.initialDpi || newDpi == state.initialDpi) return;
	const UINT oldDpi = state.initialDpi;
	state.initialClient.cx = MulDiv(state.initialClient.cx, static_cast<int>(newDpi), static_cast<int>(oldDpi));
	state.initialClient.cy = MulDiv(state.initialClient.cy, static_cast<int>(newDpi), static_cast<int>(oldDpi));
	for (auto &a : state.anchors) {
		a.initialRect.left = MulDiv(a.initialRect.left, static_cast<int>(newDpi), static_cast<int>(oldDpi));
		a.initialRect.top = MulDiv(a.initialRect.top, static_cast<int>(newDpi), static_cast<int>(oldDpi));
		a.initialRect.right = MulDiv(a.initialRect.right, static_cast<int>(newDpi), static_cast<int>(oldDpi));
		a.initialRect.bottom = MulDiv(a.initialRect.bottom, static_cast<int>(newDpi), static_cast<int>(oldDpi));
	}
	state.initialDpi = newDpi;
}

void ApplyDialogAnchors(HWND dialog, const DialogResizeState &state) noexcept {
	if (state.initialClient.cx <= 0 || state.initialClient.cy <= 0 || state.anchors.empty()) return;
	RECT client{};
	GetClientRect(dialog, &client);
	const int dx = static_cast<int>(client.right) - state.initialClient.cx;
	const int dy = static_cast<int>(client.bottom) - state.initialClient.cy;
	HDWP batch = BeginDeferWindowPos(static_cast<int>(state.anchors.size()));
	for (const auto &a : state.anchors) {
		if (!IsWindow(a.hwnd)) continue;
		int x = a.initialRect.left;
		int y = a.initialRect.top;
		int w = a.initialRect.right - a.initialRect.left;
		int h = a.initialRect.bottom - a.initialRect.top;
		switch (a.mode) {
		case DialogChildAnchor::Mode::TopLeft: break;
		case DialogChildAnchor::Mode::TopRight: x += dx; break;
		case DialogChildAnchor::Mode::TopStretchW: w = std::max(40, w + dx); break;
		case DialogChildAnchor::Mode::MiddleStretchBoth: w = std::max(80, w + dx); h = std::max(60, h + dy); break;
		case DialogChildAnchor::Mode::BottomLeft: y += dy; break;
		case DialogChildAnchor::Mode::BottomRight: x += dx; y += dy; break;
		case DialogChildAnchor::Mode::BottomStretchW: y += dy; w = std::max(60, w + dx); break;
		}
		constexpr UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
		if (batch) batch = DeferWindowPos(batch, a.hwnd, nullptr, x, y, w, h, flags);
		else SetWindowPos(a.hwnd, nullptr, x, y, w, h, flags);
	}
	if (batch) EndDeferWindowPos(batch);
}

void ApplyStorageDialogTheme(HWND dialog) noexcept {
	const bool dark = StyleTheme_IsDark(styleThemeActive);
	DarkMode_SetDarkTitleBar(dialog, dark);
	for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
		WCHAR cls[24]{};
		GetClassNameW(child, cls, COUNTOF(cls));
		if (StrCaseEqual(cls, WC_LISTBOXW) || StrCaseEqual(cls, WC_BUTTONW) || StrCaseEqual(cls, WC_EDITW)) {
			DarkMode_SetDarkTitleBar(child, dark);
			SetWindowTheme(child, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
		}
	}
	RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

// =============================================================================
// WebDAV 连接设置对话框（异步连接测试）
// =============================================================================

struct WebDAVTestResult {
	bool readable = false;
	bool writable = false;
	DWORD status = 0;
	DWORD writeStatus = 0;
};

struct WebDAVSharedChannel {
	std::atomic<bool> alive{true};
	std::mutex mutex;
	std::unique_ptr<WebDAVTestResult> pending;
};

struct WebDAVDialogState {
	WebDAVSettings *settings = nullptr;
	std::shared_ptr<WebDAVSharedChannel> channel = std::make_shared<WebDAVSharedChannel>();
	bool testing = false;
	DialogResizeState resize;
};

void ReadWebDAVFields(HWND dialog, WebDAVSettings &proposed) noexcept {
	GetDlgItemTextW(dialog, IDC_WEBDAV_URL, proposed.url, static_cast<int>(std::size(proposed.url)));
	GetDlgItemTextW(dialog, IDC_WEBDAV_USER, proposed.user, static_cast<int>(std::size(proposed.user)));
	GetDlgItemTextW(dialog, IDC_WEBDAV_PROXY, proposed.proxy, static_cast<int>(std::size(proposed.proxy)));
	StrTrimW(proposed.url, L" \t\r\n");
	StrTrimW(proposed.user, L" \t\r\n");
	StrTrimW(proposed.proxy, L" \t\r\n");
}

bool IsMaskedPasswordText(LPCWSTR text) noexcept {
	return text && text[0] == 0x2022 && lstrcmpW(text, L"\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022") == 0;
}

void SyncPasswordMask(HWND dialog, bool saved) {
	WCHAR current[256]{};
	GetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, current, static_cast<int>(std::size(current)));
	const bool masked = IsMaskedPasswordText(current);
	const bool focused = GetFocus() == GetDlgItem(dialog, IDC_WEBDAV_PASSWORD);
	if (saved && !*current && !focused) SetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, L"\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022");
	else if ((!saved || focused) && masked) SetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, L"");
	SecureZeroMemory(current, sizeof(current));
}

void UpdateWebDAVCredentialStatus(HWND dialog) {
	WebDAVSettings proposed{};
	ReadWebDAVFields(dialog, proposed);
	const bool saved = WebDav_HasSavedPassword(proposed);
	SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS,
		saved ? LocalText(L"Credential status: saved for this folder and user name.", L"凭据状态：已为当前地址和用户名保存。")
		: *proposed.url && *proposed.user ? LocalText(L"Credential status: not saved for this folder and user name.", L"凭据状态：尚未为当前地址和用户名保存。")
		: LocalText(L"Credential status: enter a WebDAV address and user name.", L"凭据状态：请填写 WebDAV 地址和用户名。"));
	SyncPasswordMask(dialog, saved);
}

bool ReadAndValidateSettings(HWND dialog, WebDAVSettings &proposed) noexcept {
	ReadWebDAVFields(dialog, proposed);
	if (!*proposed.url) {
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, LocalText(L"Enter an HTTPS WebDAV folder address.", L"请填写 HTTPS WebDAV 文件夹地址。"));
		return false;
	}
	URL_COMPONENTSW parts{sizeof(parts)};
	WCHAR host[256]{};
	parts.lpszHostName = host;
	parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
	if (!WinHttpCrackUrl(proposed.url, 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS || !*host) {
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, LocalText(L"WebDAV requires a valid HTTPS folder address.", L"WebDAV 仅支持有效的 HTTPS 文件夹地址。"));
		return false;
	}
	if (*proposed.proxy && (wcspbrk(proposed.proxy, L" \t\r\n") || wcsstr(proposed.proxy, L"://"))) {
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, LocalText(L"Use host:port for the optional proxy.", L"可选代理请使用 host:port 格式。"));
		return false;
	}
	return true;
}

LRESULT CALLBACK WebDAVEditSubclass(HWND edit, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) noexcept {
	if (message == WM_CONTEXTMENU) {
		SendMessageW(GetParent(edit), WM_CONTEXTMENU, reinterpret_cast<WPARAM>(edit), lParam);
		return 0;
	}
	if (message == WM_NCDESTROY) RemoveWindowSubclass(edit, WebDAVEditSubclass, id);
	return DefSubclassProc(edit, message, wParam, lParam);
}

INT_PTR CALLBACK WebDAVDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
	auto *state = reinterpret_cast<WebDAVDialogState *>(GetWindowLongPtrW(dialog, DWLP_USER));
	if (message == WM_INITDIALOG) {
		auto *settings = reinterpret_cast<WebDAVSettings *>(lParam);
		state = new WebDAVDialogState{settings};
		SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
		SetDlgItemTextW(dialog, IDC_WEBDAV_URL, settings->url);
		SetDlgItemTextW(dialog, IDC_WEBDAV_USER, settings->user);
		SetDlgItemTextW(dialog, IDC_WEBDAV_PROXY, settings->proxy);
		SetWindowSubclass(GetDlgItem(dialog, IDC_WEBDAV_URL), WebDAVEditSubclass, 1, 0);
		SetWindowSubclass(GetDlgItem(dialog, IDC_WEBDAV_PASSWORD), WebDAVEditSubclass, 2, 0);
		UpdateWebDAVCredentialStatus(dialog);
		ApplyStorageDialogTheme(dialog);
		CaptureDialogAnchors(dialog, state->resize);
		CenterDlgInParent(dialog);
		return TRUE;
	}
	if (message == WM_GETMINMAXINFO) {
		auto *info = reinterpret_cast<MINMAXINFO *>(lParam);
		const int dpi = GetWindowDPI(dialog);
		info->ptMinTrackSize.x = MulDiv(440, dpi, USER_DEFAULT_SCREEN_DPI);
		info->ptMinTrackSize.y = MulDiv(310, dpi, USER_DEFAULT_SCREEN_DPI);
		return TRUE;
	}
	if (message == WM_SIZE && state && wParam != SIZE_MINIMIZED) {
		ApplyDialogAnchors(dialog, state->resize);
		InvalidateRect(dialog, nullptr, TRUE);
		return TRUE;
	}
	if (message == WM_DPICHANGED && state) {
		const UINT newDpi = HIWORD(wParam);
		const auto *suggested = reinterpret_cast<const RECT *>(lParam);
		RescaleDialogAnchors(state->resize, newDpi);
		if (suggested) {
			SetWindowPos(dialog, nullptr, suggested->left, suggested->top,
				suggested->right - suggested->left, suggested->bottom - suggested->top,
				SWP_NOZORDER | SWP_NOACTIVATE);
		}
		ApplyDialogAnchors(dialog, state->resize);
		InvalidateRect(dialog, nullptr, TRUE);
		return TRUE;
	}
	if (message == WM_DESTROY && state) {
		state->channel->alive.store(false);
		{
			std::lock_guard lock(state->channel->mutex);
			state->channel->pending.reset();
		}
		delete state;
		SetWindowLongPtrW(dialog, DWLP_USER, 0);
		return TRUE;
	}
	if (message == WM_APP_WEBDAV_TEST_DONE && state) {
		std::unique_ptr<WebDAVTestResult> result;
		{
			std::lock_guard lock(state->channel->mutex);
			result = std::move(state->channel->pending);
		}
		if (!result) return TRUE;
		state->testing = false;
		EnableWindow(GetDlgItem(dialog, IDC_WEBDAV_TEST), TRUE);
		EnableWindow(GetDlgItem(dialog, IDOK), TRUE);
		WCHAR resultMessage[512]{};
		if (!result->readable) {
			swprintf_s(resultMessage, LocalText(L"WebDAV connection failed (HTTP %lu).", L"WebDAV 连接失败（HTTP %lu）。"), result->status);
		} else if (result->writable) {
			lstrcpyW(resultMessage, LocalText(L"WebDAV connection succeeded: the backup folder is readable and writable.",
				L"WebDAV 连接成功：备份文件夹可读可写。"));
		} else if (result->writeStatus == HTTP_STATUS_NOT_FOUND || result->writeStatus == HTTP_STATUS_FORBIDDEN) {
			swprintf_s(resultMessage, LocalText(
				L"The server did not allow creating backup files (HTTP %lu). Check the account permissions.",
				L"服务器不允许创建备份文件（HTTP %lu）。请检查账号权限。"), result->writeStatus);
		} else {
			swprintf_s(resultMessage, LocalText(L"WebDAV is readable, but the write test failed (HTTP %lu).",
				L"WebDAV 可以读取，但写入测试失败（HTTP %lu）。"), result->writeStatus);
		}
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, resultMessage);
		return TRUE;
	}
	if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT
		|| message == WM_CTLCOLORLISTBOX || message == WM_CTLCOLORBTN) {
		return FALSE;
	}
	if (message == WM_CONTEXTMENU) {
		const HWND target = reinterpret_cast<HWND>(wParam);
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		if (point.x == -1 && point.y == -1) GetCursorPos(&point);
		if (target == GetDlgItem(dialog, IDC_WEBDAV_PASSWORD)) {
			const bool masked = SendMessageW(target, EM_GETPASSWORDCHAR, 0, 0) != 0;
			HMENU menu = CreatePopupMenu();
			if (!menu) return TRUE;
			AppendMenuW(menu, MF_STRING, 1, masked ? LocalText(L"Show password", L"显示密码")
				: LocalText(L"Hide password", L"隐藏密码"));
			const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
				point.x, point.y, 0, dialog, nullptr);
			DestroyMenu(menu);
			if (selected == 1) {
				SendMessageW(target, EM_SETPASSWORDCHAR, masked ? 0 : 0x2022, 0);
				InvalidateRect(target, nullptr, TRUE);
			}
			return TRUE;
		}
		if (target == GetDlgItem(dialog, IDC_WEBDAV_URL)) {
			HMENU menu = CreatePopupMenu();
			if (!menu) return TRUE;
			AppendMenuW(menu, MF_STRING, 1, LocalText(L"Jianguoyun", L"坚果云"));
			AppendMenuW(menu, MF_STRING, 2, LocalText(L"Nextcloud template", L"Nextcloud 模板"));
			AppendMenuW(menu, MF_STRING, 3, LocalText(L"Generic HTTPS", L"通用 HTTPS"));
			const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
				point.x, point.y, 0, dialog, nullptr);
			DestroyMenu(menu);
			if (selected == 1) SetDlgItemTextW(dialog, IDC_WEBDAV_URL, L"https://dav.jianguoyun.com/dav/");
			else if (selected == 2) SetDlgItemTextW(dialog, IDC_WEBDAV_URL, L"https://your-server/remote.php/dav/files/your-user/");
			else if (selected == 3) SetDlgItemTextW(dialog, IDC_WEBDAV_URL, L"https://");
			if (selected >= 1 && selected <= 3) UpdateWebDAVCredentialStatus(dialog);
			return TRUE;
		}
		return FALSE;
	}
	if (message != WM_COMMAND || !state) return FALSE;
	if (HIWORD(wParam) == EN_CHANGE && (LOWORD(wParam) == IDC_WEBDAV_URL || LOWORD(wParam) == IDC_WEBDAV_USER)) {
		UpdateWebDAVCredentialStatus(dialog);
		return TRUE;
	}
	if (LOWORD(wParam) == IDC_WEBDAV_PASSWORD) {
		if (HIWORD(wParam) == EN_SETFOCUS) {
			WCHAR current[256]{};
			GetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, current, static_cast<int>(std::size(current)));
			if (IsMaskedPasswordText(current)) SetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, L"");
			return TRUE;
		}
		if (HIWORD(wParam) == EN_KILLFOCUS) {
			UpdateWebDAVCredentialStatus(dialog);
			return TRUE;
		}
	}
	if (LOWORD(wParam) == IDCANCEL) {
		EndDialog(dialog, IDCANCEL);
		return TRUE;
	}
	if (LOWORD(wParam) != IDOK && LOWORD(wParam) != IDC_WEBDAV_TEST) return FALSE;
	if (state->testing) return TRUE;

	WebDAVSettings proposed{};
	if (!ReadAndValidateSettings(dialog, proposed)) return TRUE;
	WCHAR password[256]{};
	GetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, password, static_cast<int>(std::size(password)));
	if (IsMaskedPasswordText(password)) *password = L'\0';
	if ((*password && !*proposed.user) || (!*password && *proposed.user && !WebDav_HasSavedPassword(proposed))) {
		SecureZeroMemory(password, sizeof(password));
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS,
			LocalText(L"Enter both the user name and password for this folder.", L"请填写这个文件夹对应的用户名和密码。"));
		return TRUE;
	}
	if (LOWORD(wParam) == IDC_WEBDAV_TEST) {
		state->testing = true;
		EnableWindow(GetDlgItem(dialog, IDC_WEBDAV_TEST), FALSE);
		EnableWindow(GetDlgItem(dialog, IDOK), FALSE);
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, LocalText(L"Testing the connection…", L"正在测试连接…"));
		std::wstring pwd(password);
		SecureZeroMemory(password, sizeof(password));
		auto channel = state->channel;
		std::thread([dialog, channel, proposed, pwd = std::move(pwd)]() mutable {
			auto result = std::make_unique<WebDAVTestResult>();
			LPCWSTR overridePtr = pwd.empty() ? nullptr : pwd.c_str();
			WebDav_Probe(proposed, result->status, overridePtr);
			result->readable = (result->status == 207 || result->status == 200);
			if (result->readable) {
				result->writable = WebDav_ProbeWrite(proposed, result->writeStatus, overridePtr);
			}
			if (!pwd.empty()) SecureZeroMemory(pwd.data(), pwd.size() * sizeof(WCHAR));
			if (channel->alive.load() && IsWindow(dialog)) {
				{
					std::lock_guard lock(channel->mutex);
					channel->pending = std::move(result);
				}
				PostMessageW(dialog, WM_APP_WEBDAV_TEST_DONE, 0, 0);
			}
		}).detach();
		return TRUE;
	}

	const WebDAVSettings previous = *state->settings;
	if (*password && !WebDav_WritePassword(proposed, password)) {
		SecureZeroMemory(password, sizeof(password));
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS,
			LocalText(L"Could not store the credential.", L"无法保存凭据。"));
		return TRUE;
	}
	SecureZeroMemory(password, sizeof(password));
	if (lstrcmpiW(previous.url, proposed.url) != 0) WebDav_DeletePassword(previous.url);
	*state->settings = proposed;
	WebDav_ResetRootCache();
	EndDialog(dialog, IDOK);
	return TRUE;
}

// =============================================================================
// 备份与恢复管理对话框（全部云端操作异步执行）
// =============================================================================

constexpr struct {
	int control;
	uint32_t files;
} ConfigRestoreModules[] = {
	{IDC_CONFIG_RESTORE_EDITOR, ConfigArchive_EditorFile | ConfigArchive_PersonalFile},
	{IDC_CONFIG_RESTORE_THEMES, (ConfigArchive_SyntaxFile - 1u) & ~(ConfigArchive_EditorFile | ConfigArchive_PersonalFile | ConfigArchive_MatepathFile)},
	{IDC_CONFIG_RESTORE_SYNTAX, ConfigArchive_SyntaxFile},
	{IDC_CONFIG_RESTORE_MATEPATH, ConfigArchive_MatepathFile},
};

enum class CloudTaskKind { List, Upload, Delete, Download, Prune };

struct CloudTaskResult {
	CloudTaskKind kind = CloudTaskKind::List;
	bool success = false;
	bool pruned = true;
	DWORD status = 0;
	uint32_t selectedModules = 0;
	std::wstring tempPath;
	std::vector<std::wstring> versions;
};

struct CloudSharedChannel {
	std::atomic<bool> alive{true};
	std::mutex mutex;
	std::deque<std::unique_ptr<CloudTaskResult>> pending;

	~CloudSharedChannel() noexcept {
		for (auto &item : pending) {
			if (item && item->kind == CloudTaskKind::Download && !item->tempPath.empty()) {
				DeleteFileW(item->tempPath.c_str());
			}
		}
	}
};

void PostCloudTaskResult(HWND dialog, const std::shared_ptr<CloudSharedChannel> &channel,
	std::unique_ptr<CloudTaskResult> result) noexcept {
	if (!result) return;
	const bool alive = channel->alive.load() && IsWindow(dialog);
	if (!alive) {
		if (result->kind == CloudTaskKind::Download && !result->tempPath.empty()) {
			DeleteFileW(result->tempPath.c_str());
		}
		return;
	}
	{
		std::lock_guard lock(channel->mutex);
		channel->pending.push_back(std::move(result));
	}
	PostMessageW(dialog, WM_APP_CLOUD_DONE, 0, 0);
}

struct ConfigManagerContext {
	const WebDAVSettings &cloud;
	bool &cloudEnabled;
	bool &backupOnExit;
	PersonalStorage_ApplySettings applySettings;
	std::vector<std::wstring> versions;
	int limit = ConfigArchive_ReadBackupLimit();
	std::shared_ptr<CloudSharedChannel> channel = std::make_shared<CloudSharedChannel>();
	bool busy = false;
	DialogResizeState resize;
};

bool IsCloudHistory(HWND dialog) noexcept {
	return IsDlgButtonChecked(dialog, IDC_CONFIG_SOURCE_CLOUD) == BST_CHECKED;
}

void SetManagerBusy(HWND dialog, ConfigManagerContext &context, bool busy) noexcept {
	context.busy = busy;
	const BOOL enable = busy ? FALSE : TRUE;
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_SOURCE_LOCAL), enable);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_SOURCE_CLOUD), enable);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_REFRESH), enable);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_CREATE_VERSION), enable);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_RESTORE_VERSION), enable && !context.versions.empty());
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_DELETE_VERSION), enable && !context.versions.empty());
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_IMPORT), enable);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_EXPORT), enable);
}

void FitConfigBackupLimit(HWND dialog) noexcept {
	const HWND edit = GetDlgItem(dialog, IDC_CONFIG_BACKUP_LIMIT);
	RECT rect{};
	GetWindowRect(edit, &rect);
	MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT *>(&rect), 2);
	const int height = GetSingleLineEditHeight(edit);
	const int centered = rect.top + (rect.bottom - rect.top - height) / 2;
	SetWindowPos(edit, nullptr, rect.left, centered, rect.right - rect.left, height, SWP_NOACTIVATE | SWP_NOZORDER);
}

void UpdateConfigManagerControls(HWND dialog, const ConfigManagerContext &context) {
	const bool connected = context.cloudEnabled && *context.cloud.url;
	CheckDlgButton(dialog, IDC_CONFIG_AUTO_SAVE, context.backupOnExit ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(dialog, IDC_CONFIG_CLOUD_ENABLE, connected ? BST_CHECKED : BST_UNCHECKED);
}

std::wstring VersionLabel(const std::wstring &name) {
	if (!ConfigArchive_IsVersionName(name)) {
		return name == ConfigArchive_LegacyManualWebDAV
			? LocalText(L"Previous manual backup", L"旧版手动备份")
			: LocalText(L"Previous automatic backup", L"旧版自动备份");
	}
	const auto *stamp = name.c_str() + wcslen(ConfigArchive_BackupPrefix);
	const LPCWSTR kind = stamp[20] == L'A' ? LocalText(L"Automatic", L"自动备份") : LocalText(L"Manual", L"手动备份");
	SYSTEMTIME utc{}, local{};
	const bool parsed = swscanf_s(stamp, L"%4hu%2hu%2hu-%2hu%2hu%2hu", &utc.wYear, &utc.wMonth,
		&utc.wDay, &utc.wHour, &utc.wMinute, &utc.wSecond) == 6;
	if (!parsed || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return name;
	WCHAR label[96]{};
	swprintf_s(label, L"%04u-%02u-%02u  %02u:%02u:%02u    %s",
		local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute, local.wSecond, kind);
	return label;
}

void PopulateVersionList(HWND dialog, ConfigManagerContext &context, bool cloud, LPCWSTR customMessage = nullptr) {
	const HWND list = GetDlgItem(dialog, IDC_CONFIG_VERSIONS);
	ListBox_ResetContent(list);
	for (const auto &name : context.versions) {
		const auto label = VersionLabel(name);
		ListBox_AddString(list, label.c_str());
	}
	WCHAR message[160]{};
	if (customMessage && *customMessage) {
		lstrcpynW(message, customMessage, COUNTOF(message));
	} else if (context.versions.empty()) {
		lstrcpyW(message, cloud ? LocalText(L"No WebDAV backups.", L"暂无 WebDAV 备份。")
			: LocalText(L"No local backups.", L"暂无本地备份。"));
	} else {
		ListBox_SetCurSel(list, 0);
		swprintf_s(message, cloud ? LocalText(L"WebDAV: %zu versions", L"WebDAV · %zu 个版本")
			: LocalText(L"Local: %zu versions", L"本地 · %zu 个版本"), context.versions.size());
	}
	SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, message);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_RESTORE_VERSION), !context.versions.empty());
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_DELETE_VERSION), !context.versions.empty());
}

void RefreshVersionHistory(HWND dialog, ConfigManagerContext &context) {
	if (context.busy) return;
	const bool cloud = IsCloudHistory(dialog);
	SetDlgItemTextW(dialog, IDC_CONFIG_CREATE_VERSION, cloud
		? LocalText(L"Back Up to WebDAV", L"备份到 WebDAV")
		: LocalText(L"Back Up to Local", L"备份到本地"));
	const bool configured = *context.cloud.url != 0;
	const bool canUseCloud = cloud && configured && (!*context.cloud.user || WebDav_HasSavedPassword(context.cloud));
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_CREATE_VERSION), !cloud || canUseCloud);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_REFRESH), !cloud || canUseCloud);
	context.versions.clear();
	ListBox_ResetContent(GetDlgItem(dialog, IDC_CONFIG_VERSIONS));
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_RESTORE_VERSION), FALSE);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_DELETE_VERSION), FALSE);

	if (cloud) {
		if (!configured) {
			SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Set up the WebDAV connection first.", L"请先配置 WebDAV 连接。"));
			return;
		}
		if (!canUseCloud) {
			SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Save a password under Connection first.", L"请先在「连接设置」保存密码。"));
			return;
		}
		SetManagerBusy(dialog, context, true);
		SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Loading WebDAV history…", L"正在读取 WebDAV 版本…"));
		auto channel = context.channel;
		WebDAVSettings cloudCopy = context.cloud;
		std::thread([dialog, channel, cloudCopy]() {
			auto result = std::make_unique<CloudTaskResult>();
			result->kind = CloudTaskKind::List;
			result->success = WebDav_ListVersions(cloudCopy, result->versions, result->status);
			PostCloudTaskResult(dialog, channel, std::move(result));
		}).detach();
		return;
	}

	WCHAR folder[MAX_PATH]{}, legacy[MAX_PATH]{};
	if (PersonalStorage_GetDataFolder(folder, ConfigArchive_BackupFolder, false)) {
		context.versions = ConfigArchive_ListLocalVersions(folder);
		if (context.versions.empty() && PathCombineW(legacy, folder, ConfigArchive_LatestLocalBackup) && PathFileExistsW(legacy)) {
			context.versions.emplace_back(ConfigArchive_LatestLocalBackup);
		}
	}
	PopulateVersionList(dialog, context, false);
}

void ShowVersionDetails(HWND dialog, ConfigManagerContext &context, int index) {
	if (index < 0 || static_cast<size_t>(index) >= context.versions.size()) return;
	const std::wstring label = VersionLabel(context.versions[static_cast<size_t>(index)]);
	WCHAR status[256]{};
	if (!IsCloudHistory(dialog)) {
		WCHAR folder[MAX_PATH]{}, path[MAX_PATH]{};
		if (PersonalStorage_GetDataFolder(folder, ConfigArchive_BackupFolder, false)
			&& PathCombineW(path, folder, context.versions[static_cast<size_t>(index)].c_str())) {
			WIN32_FILE_ATTRIBUTE_DATA data{};
			if (GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
				const ULONGLONG bytes = (static_cast<ULONGLONG>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
				const uint32_t files = ConfigArchive_FileCount(path);
				WCHAR sizeText[64]{};
				swprintf_s(sizeText, L"%.1f KB", static_cast<double>(bytes) / 1024.0);
				if (files) {
					swprintf_s(status, LocalText(L"%s · %s · %u files", L"%s · %s · %u 个文件"), label.c_str(), sizeText, files);
				} else {
					swprintf_s(status, L"%s · %s", label.c_str(), sizeText);
				}
			}
		}
	}
	SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, *status ? status : label.c_str());
}

void SaveBackupLimit(HWND dialog, ConfigManagerContext &context) noexcept {
	BOOL valid = FALSE;
	const UINT value = GetDlgItemInt(dialog, IDC_CONFIG_BACKUP_LIMIT, &valid, FALSE);
	if (valid) {
		const int limit = static_cast<int>(std::clamp(value, 1u, static_cast<UINT>(ConfigArchive_MaximumBackupLimit)));
		if (context.limit != limit) {
			context.limit = limit;
			ConfigArchive_SaveBackupLimit(limit);
		}
	}
	SetDlgItemInt(dialog, IDC_CONFIG_BACKUP_LIMIT, context.limit, FALSE);
}

bool PickBackupFile(HWND dialog, LPWSTR path, bool exporting) {
	WCHAR folder[MAX_PATH]{};
	PersonalStorage_GetDataFolder(folder, L"Exports", true);
	if (exporting) lstrcpyW(path, ConfigArchive_LegacyManualWebDAV);
	OPENFILENAMEW picker{sizeof(picker)};
	picker.hwndOwner = dialog;
	picker.lpstrFile = path;
	picker.nMaxFile = MAX_PATH;
	picker.lpstrInitialDir = folder;
	picker.lpstrFilter = LocalText(L"Notepad4 settings (*.n4cfg)\0*.n4cfg\0\0",
		L"Notepad4 设置 (*.n4cfg)\0*.n4cfg\0\0");
	picker.lpstrDefExt = L"n4cfg";
	picker.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | (exporting ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
	return (exporting ? GetSaveFileNameW(&picker) : GetOpenFileNameW(&picker)) != FALSE;
}

uint32_t SelectedRestoreFiles(HWND dialog) noexcept {
	uint32_t selected = 0;
	for (const auto &module : ConfigRestoreModules) {
		if (IsDlgButtonChecked(dialog, module.control) == BST_CHECKED) selected |= module.files;
	}
	return selected;
}

void ApplyRestoredArchive(HWND dialog, ConfigManagerContext &context, LPCWSTR path, uint32_t selected, bool deleteTemp) {
	const LPCWSTR title = LocalText(L"Restore Settings", L"恢复设置");
	uint32_t applied = 0;
	const bool success = ConfigArchive_Apply(path, selected, applied);
	if (deleteTemp) DeleteFileW(path);
	if (!success) {
		ShowCenteredMessageBox(dialog, LocalText(L"Could not restore the selected settings. Check the archive and access to the configuration folder.",
			L"无法恢复所选设置。请检查归档和配置目录的访问权限。"), title, MB_OK | MB_ICONERROR);
		return;
	}
	constexpr uint32_t EditorGroupMask = ConfigArchive_EditorFile | ConfigArchive_PersonalFile;
	const bool editor = (applied & EditorGroupMask) != 0;
	const bool themes = (applied & ~(EditorGroupMask | ConfigArchive_MatepathFile)) != 0;
	if (editor || themes) context.applySettings(GetParent(dialog), editor, themes);
	ApplyStorageDialogTheme(dialog);
	context.limit = ConfigArchive_ReadBackupLimit();
	SetDlgItemInt(dialog, IDC_CONFIG_BACKUP_LIMIT, context.limit, FALSE);
	UpdateConfigManagerControls(dialog, context);
	RefreshVersionHistory(dialog, context);
	ShowCenteredMessageBox(dialog, editor || themes ? LocalText(
		L"Settings restored. The active editor has been refreshed. Startup-only options apply when their application next opens.",
		L"设置已恢复，当前编辑器已刷新。仅启动时读取的选项会在对应程序下次打开时生效。")
		: LocalText(L"matepath settings restored. They apply the next time matepath opens.",
			L"matepath 设置已恢复，将在 matepath 下次打开时生效。"),
		title, MB_OK | MB_ICONINFORMATION);
}

void HandleCloudTaskDone(HWND dialog, ConfigManagerContext &context, std::unique_ptr<CloudTaskResult> result) {
	SetManagerBusy(dialog, context, false);
	switch (result->kind) {
	case CloudTaskKind::List: {
		context.versions = std::move(result->versions);
		WCHAR message[160]{};
		if (!result->success) {
			swprintf_s(message, LocalText(L"Could not load WebDAV history (HTTP %lu).", L"无法加载 WebDAV 历史记录（HTTP %lu）。"), result->status);
		}
		PopulateVersionList(dialog, context, true, message);
		break;
	}
	case CloudTaskKind::Upload: {
		const LPCWSTR title = LocalText(L"Back Up Settings", L"备份设置");
		if (!result->success) {
			WCHAR message[256]{};
			if (result->status == HTTP_STATUS_NOT_FOUND || result->status == HTTP_STATUS_FORBIDDEN) {
				swprintf_s(message, LocalText(
					L"WebDAV upload failed (HTTP %lu). The server did not allow creating the backup folder; check the account permissions.",
					L"WebDAV 上传失败（HTTP %lu）。服务器不允许创建备份文件夹，请检查账号权限。"), result->status);
			} else {
				swprintf_s(message, LocalText(L"WebDAV upload failed (HTTP %lu).", L"WebDAV 上传失败（HTTP %lu）。"), result->status);
			}
			ShowCenteredMessageBox(dialog, message, title, MB_OK | MB_ICONERROR);
		} else {
			ShowCenteredMessageBox(dialog, result->pruned ? LocalText(L"WebDAV backup saved.", L"WebDAV 备份已保存。")
				: LocalText(L"Backup saved. Older WebDAV versions could not all be removed.", L"WebDAV 备份已保存，但部分旧版本未能清理。"),
				title, MB_OK | (result->pruned ? MB_ICONINFORMATION : MB_ICONWARNING));
		}
		RefreshVersionHistory(dialog, context);
		break;
	}
	case CloudTaskKind::Delete: {
		if (!result->success) {
			WCHAR message[256]{};
			swprintf_s(message, LocalText(L"Could not delete the WebDAV version (HTTP %lu).",
				L"无法删除 WebDAV 版本（HTTP %lu）。"), result->status);
			ShowCenteredMessageBox(dialog, message, LocalText(L"Delete Backup", L"删除备份"), MB_OK | MB_ICONERROR);
			break;
		}
		RefreshVersionHistory(dialog, context);
		break;
	}
	case CloudTaskKind::Download: {
		if (!result->success) {
			DeleteFileW(result->tempPath.c_str());
			WCHAR message[100]{};
			swprintf_s(message, LocalText(L"WebDAV download failed (HTTP %lu).", L"WebDAV 下载失败（HTTP %lu）。"), result->status);
			ShowCenteredMessageBox(dialog, message, LocalText(L"Restore Settings", L"恢复设置"), MB_OK | MB_ICONERROR);
			break;
		}
		ApplyRestoredArchive(dialog, context, result->tempPath.c_str(), result->selectedModules, true);
		break;
	}
	case CloudTaskKind::Prune: {
		if (!result->success) {
			WCHAR statusText[256]{};
			swprintf_s(statusText, LocalText(L"Could not clean up WebDAV versions (HTTP %lu).",
				L"无法清理 WebDAV 版本（HTTP %lu）。"), result->status);
			ShowCenteredMessageBox(dialog, statusText, LocalText(L"Clean Up Backups", L"清理备份"), MB_OK | MB_ICONERROR);
			break;
		}
		RefreshVersionHistory(dialog, context);
		break;
	}
	}
}

void DeleteSelectedVersion(HWND dialog, ConfigManagerContext &context) {
	if (context.busy) return;
	const HWND list = GetDlgItem(dialog, IDC_CONFIG_VERSIONS);
	const int index = ListBox_GetCurSel(list);
	if (index < 0 || static_cast<size_t>(index) >= context.versions.size()) return;
	const std::wstring name = context.versions[static_cast<size_t>(index)];
	WCHAR prompt[512]{};
	swprintf_s(prompt, LocalText(L"Delete the selected backup version?\n\n%s",
		L"确定删除选中的备份版本？\n\n%s"), name.c_str());
	if (ShowCenteredMessageBox(dialog, prompt, LocalText(L"Delete Backup", L"删除备份"),
		MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
	if (IsCloudHistory(dialog)) {
		SetManagerBusy(dialog, context, true);
		SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Deleting WebDAV version…", L"正在删除 WebDAV 版本…"));
		auto channel = context.channel;
		WebDAVSettings cloudCopy = context.cloud;
		std::thread([dialog, channel, cloudCopy, name]() {
			auto result = std::make_unique<CloudTaskResult>();
			result->kind = CloudTaskKind::Delete;
			result->success = WebDav_Transfer(cloudCopy, nullptr, name.c_str(), false, result->status, L"DELETE");
			PostCloudTaskResult(dialog, channel, std::move(result));
		}).detach();
		return;
	}
	WCHAR folder[MAX_PATH]{}, path[MAX_PATH]{};
	const bool deleted = PersonalStorage_GetDataFolder(folder, ConfigArchive_BackupFolder, false)
		&& PathCombineW(path, folder, name.c_str()) && DeleteFileW(path);
	if (!deleted) {
		ShowCenteredMessageBox(dialog, LocalText(L"Could not delete the local backup.", L"无法删除本地备份。"),
			LocalText(L"Delete Backup", L"删除备份"), MB_OK | MB_ICONERROR);
		return;
	}
	RefreshVersionHistory(dialog, context);
}

void RestoreFromDialog(HWND dialog, ConfigManagerContext &context, bool fromFile) {
	if (context.busy) return;
	const uint32_t selected = SelectedRestoreFiles(dialog);
	const LPCWSTR title = LocalText(L"Restore Settings", L"恢复设置");
	if (!selected) {
		ShowCenteredMessageBox(dialog, LocalText(L"Select at least one group of settings to restore.",
			L"请至少选择一个恢复模块。"), title, MB_OK | MB_ICONINFORMATION);
		return;
	}
	const bool remote = !fromFile && IsCloudHistory(dialog);
	WCHAR path[MAX_PATH]{};
	std::wstring version;
	if (fromFile) {
		if (!PickBackupFile(dialog, path, false)) return;
	} else {
		const int index = ListBox_GetCurSel(GetDlgItem(dialog, IDC_CONFIG_VERSIONS));
		if (index < 0 || static_cast<size_t>(index) >= context.versions.size()) return;
		version = context.versions[static_cast<size_t>(index)];
		if (!remote) {
			WCHAR folder[MAX_PATH]{};
			if (!PersonalStorage_GetDataFolder(folder, ConfigArchive_BackupFolder, false)
				|| !PathCombineW(path, folder, version.c_str())) return;
		}
	}
	if (ShowCenteredMessageBox(dialog, LocalText(
		L"Replace the selected settings with this backup? Some startup options take effect next time. Open documents stay open.",
		L"用此备份覆盖所选设置？部分启动选项下次打开时生效，已打开的文档会保留。"),
		title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;

	if (remote) {
		WCHAR folder[MAX_PATH]{};
		if (!PersonalStorage_GetDataFolder(folder, L"Recovery", true) || !GetTempFileNameW(folder, L"N4R", 0, path)) return;
		SetManagerBusy(dialog, context, true);
		SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Downloading WebDAV backup…", L"正在下载 WebDAV 备份…"));
		auto channel = context.channel;
		WebDAVSettings cloudCopy = context.cloud;
		std::wstring tempPath = path;
		std::thread([dialog, channel, cloudCopy, version, tempPath, selected]() {
			auto result = std::make_unique<CloudTaskResult>();
			result->kind = CloudTaskKind::Download;
			result->tempPath = tempPath;
			result->selectedModules = selected;
			result->success = WebDav_Transfer(cloudCopy, tempPath.c_str(), version.c_str(), false, result->status);
			PostCloudTaskResult(dialog, channel, std::move(result));
		}).detach();
		return;
	}
	ApplyRestoredArchive(dialog, context, path, selected, false);
}

void BackUpFromDialog(HWND dialog, ConfigManagerContext &context) {
	if (context.busy) return;
	SaveBackupLimit(dialog, context);
	const LPCWSTR title = LocalText(L"Back Up Settings", L"备份设置");
	const auto name = ConfigArchive_NewVersionName(false);
	WCHAR path[MAX_PATH]{};
	const bool cloud = IsCloudHistory(dialog);
	std::vector<unsigned char> archive;
	if (name.empty() || !ConfigArchive_Build(archive, ConfigArchive_AllFiles)) {
		ShowCenteredMessageBox(dialog, LocalText(L"Could not prepare the settings archive.", L"无法生成设置归档。"),
			title, MB_OK | MB_ICONERROR);
		return;
	}
	if (cloud) {
		WCHAR folder[MAX_PATH]{};
		if (!PersonalStorage_GetDataFolder(folder, L"Recovery", true) || !GetTempFileNameW(folder, L"N4U", 0, path)) return;
		if (!ConfigArchive_WriteAllBytesAtomic(path, archive)) {
			DeleteFileW(path);
			ShowCenteredMessageBox(dialog, LocalText(L"Could not prepare the settings archive.", L"无法生成设置归档。"),
				title, MB_OK | MB_ICONERROR);
			return;
		}
		SetManagerBusy(dialog, context, true);
		SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Uploading WebDAV backup…", L"正在上传 WebDAV 备份…"));
		auto channel = context.channel;
		WebDAVSettings cloudCopy = context.cloud;
		std::wstring tempPath = path;
		const int limit = context.limit;
		std::thread([dialog, channel, cloudCopy, tempPath, name, limit]() {
			auto result = std::make_unique<CloudTaskResult>();
			result->kind = CloudTaskKind::Upload;
			result->success = WebDav_UploadVersion(cloudCopy, tempPath.c_str(), name.c_str(), limit, result->status, &result->pruned);
			DeleteFileW(tempPath.c_str());
			PostCloudTaskResult(dialog, channel, std::move(result));
		}).detach();
		return;
	}
	const bool saved = ConfigArchive_WriteLocalVersion(archive, name.c_str(), context.limit, path);
	ShowCenteredMessageBox(dialog, saved ? LocalText(L"Local backup saved.", L"本地备份已保存。")
		: LocalText(L"Could not create the local backup.", L"无法创建本地备份。"),
		title, MB_OK | (saved ? MB_ICONINFORMATION : MB_ICONERROR));
	RefreshVersionHistory(dialog, context);
}

INT_PTR CALLBACK ConfigManagerDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
	if (message == WM_INITDIALOG) {
		SetWindowLongPtrW(dialog, DWLP_USER, lParam);
		auto &context = *reinterpret_cast<ConfigManagerContext *>(lParam);
		UpdateConfigManagerControls(dialog, context);
		for (const auto &module : ConfigRestoreModules) CheckDlgButton(dialog, module.control, BST_CHECKED);
		SetDlgItemInt(dialog, IDC_CONFIG_BACKUP_LIMIT, context.limit, FALSE);
		SendDlgItemMessageW(dialog, IDC_CONFIG_BACKUP_LIMIT, EM_SETLIMITTEXT, 3, 0);
		FitConfigBackupLimit(dialog);
		CheckDlgButton(dialog, IDC_CONFIG_SOURCE_LOCAL, BST_CHECKED);
		RefreshVersionHistory(dialog, context);
		ApplyStorageDialogTheme(dialog);
		CaptureDialogAnchors(dialog, context.resize, GetDlgItem(dialog, IDC_CONFIG_VERSIONS));
		CenterDlgInParent(dialog);
		return TRUE;
	}
	if (message == WM_GETMINMAXINFO) {
		auto *info = reinterpret_cast<MINMAXINFO *>(lParam);
		const int dpi = GetWindowDPI(dialog);
		info->ptMinTrackSize.x = MulDiv(560, dpi, USER_DEFAULT_SCREEN_DPI);
		info->ptMinTrackSize.y = MulDiv(460, dpi, USER_DEFAULT_SCREEN_DPI);
		return TRUE;
	}
	if (message == WM_SIZE && wParam != SIZE_MINIMIZED) {
		auto *context = reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
		if (context) {
			ApplyDialogAnchors(dialog, context->resize);
			InvalidateRect(dialog, nullptr, TRUE);
		}
		return TRUE;
	}
	if (message == WM_DPICHANGED) {
		auto *context = reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
		if (context) {
			const UINT newDpi = HIWORD(wParam);
			const auto *suggested = reinterpret_cast<const RECT *>(lParam);
			RescaleDialogAnchors(context->resize, newDpi);
			if (suggested) {
				SetWindowPos(dialog, nullptr, suggested->left, suggested->top,
					suggested->right - suggested->left, suggested->bottom - suggested->top,
					SWP_NOZORDER | SWP_NOACTIVATE);
			}
			ApplyDialogAnchors(dialog, context->resize);
			InvalidateRect(dialog, nullptr, TRUE);
		}
		return TRUE;
	}
	if (message == WM_DESTROY) {
		auto *context = reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
		if (context) {
			context->channel->alive.store(false);
			std::lock_guard lock(context->channel->mutex);
			for (auto &item : context->channel->pending) {
				if (item && item->kind == CloudTaskKind::Download && !item->tempPath.empty()) {
					DeleteFileW(item->tempPath.c_str());
				}
			}
			context->channel->pending.clear();
		}
		return TRUE;
	}
	if (message == WM_APP_CLOUD_DONE) {
		auto *context = reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
		if (!context) return TRUE;
		for (;;) {
			std::unique_ptr<CloudTaskResult> result;
			{
				std::lock_guard lock(context->channel->mutex);
				if (!context->channel->pending.empty()) {
					result = std::move(context->channel->pending.front());
					context->channel->pending.pop_front();
				}
			}
			if (!result) break;
			HandleCloudTaskDone(dialog, *context, std::move(result));
		}
		return TRUE;
	}
	if (message == WM_MEASUREITEM) {
		auto *measure = reinterpret_cast<MEASUREITEMSTRUCT *>(lParam);
		if (measure->CtlID == IDC_CONFIG_VERSIONS) {
			measure->itemHeight = MulDiv(24, GetWindowDPI(dialog), USER_DEFAULT_SCREEN_DPI);
			return TRUE;
		}
		return FALSE;
	}
	if (message == WM_DRAWITEM) {
		const auto *item = reinterpret_cast<const DRAWITEMSTRUCT *>(lParam);
		if (item->CtlID == IDC_CONFIG_VERSIONS) {
			const bool dark = StyleTheme_IsDark(styleThemeActive);
			const auto colors = PersonalTheme_DialogColors();
			const bool selected = (item->itemState & ODS_SELECTED) != 0;
			const COLORREF bg = selected
				? (dark ? RGB(54, 54, 54) : RGB(228, 236, 248))
				: colors.field;
			const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
			SetDCBrushColor(item->hDC, bg);
			FillRect(item->hDC, &item->rcItem, brush);
			if (item->itemID == UINT(-1)) return TRUE;
			const UINT dpi = GetWindowDPI(item->hwndItem);
			if (selected) {
				const int barW = std::max(3, MulDiv(3, dpi, USER_DEFAULT_SCREEN_DPI));
				const int vPad = MulDiv(3, dpi, USER_DEFAULT_SCREEN_DPI);
				RECT bar{item->rcItem.left, item->rcItem.top + vPad, item->rcItem.left + barW, item->rcItem.bottom - vPad};
				SetDCBrushColor(item->hDC, dark ? RGB(76, 154, 255) : GetSysColor(COLOR_HIGHLIGHT));
				FillRect(item->hDC, &bar, brush);
			}
			WCHAR text[160]{};
			if (SendMessageW(item->hwndItem, LB_GETTEXT, item->itemID, reinterpret_cast<LPARAM>(text)) < 0) return TRUE;
			const int padX = MulDiv(12, dpi, USER_DEFAULT_SCREEN_DPI);
			RECT rowRect{item->rcItem.left + padX, item->rcItem.top, item->rcItem.right - padX, item->rcItem.bottom};
			const HGDIOBJ oldFont = SelectObject(item->hDC, reinterpret_cast<HFONT>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0)));
			SetBkMode(item->hDC, TRANSPARENT);
			if (LPWSTR split = wcsstr(text, L"    ")) {
				*split = L'\0';
				LPWSTR kind = split + 4;
				while (*kind == L' ') ++kind;
				SetTextColor(item->hDC, selected && dark ? RGB(255, 255, 255) : colors.text);
				DrawTextW(item->hDC, text, -1, &rowRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
				SetTextColor(item->hDC, Chrome_MixColor(bg, colors.text, 62));
				DrawTextW(item->hDC, kind, -1, &rowRect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			} else {
				SetTextColor(item->hDC, selected && dark ? RGB(255, 255, 255) : colors.text);
				DrawTextW(item->hDC, text, -1, &rowRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
			}
			SelectObject(item->hDC, oldFont);
			return TRUE;
		}
		return FALSE;
	}
	if (message == WM_CTLCOLORLISTBOX && reinterpret_cast<HWND>(lParam) == GetDlgItem(dialog, IDC_CONFIG_VERSIONS)) {
		const auto colors = PersonalTheme_DialogColors();
		const HDC dc = reinterpret_cast<HDC>(wParam);
		SetTextColor(dc, colors.text);
		SetBkColor(dc, colors.field);
		SetDCBrushColor(dc, colors.field);
		return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
	}
	if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT
		|| message == WM_CTLCOLORLISTBOX || message == WM_CTLCOLORBTN) {
		return FALSE;
	}
	auto *contextPtr = reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
	if (!contextPtr) return FALSE;
	auto &context = *contextPtr;

	if (message == WM_CONTEXTMENU && reinterpret_cast<HWND>(wParam) == GetDlgItem(dialog, IDC_CONFIG_VERSIONS)) {
		if (context.busy) return TRUE;
		HMENU menu = CreatePopupMenu();
		if (!menu) return TRUE;
		WCHAR label[128]{};
		swprintf_s(label, LocalText(L"Keep only the newest %d versions", L"只保留最近 %d 个版本"), context.limit);
		AppendMenuW(menu, MF_STRING, 1, label);
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		if (point.x == -1 && point.y == -1) GetCursorPos(&point);
		const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
			point.x, point.y, 0, dialog, nullptr);
		DestroyMenu(menu);
		if (selected == 1) {
			if (ShowCenteredMessageBox(dialog, LocalText(L"Delete older backup versions according to the retention limit?",
				L"按保留数量删除较旧的备份版本？"), LocalText(L"Clean Up Backups", L"清理备份"),
				MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return TRUE;
			if (IsCloudHistory(dialog)) {
				SetManagerBusy(dialog, context, true);
				SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Cleaning up WebDAV versions…", L"正在清理 WebDAV 版本…"));
				auto channel = context.channel;
				WebDAVSettings cloudCopy = context.cloud;
				const int limit = context.limit;
				std::thread([dialog, channel, cloudCopy, limit]() {
					auto result = std::make_unique<CloudTaskResult>();
					result->kind = CloudTaskKind::Prune;
					result->success = WebDav_PruneVersions(cloudCopy, limit, result->status);
					PostCloudTaskResult(dialog, channel, std::move(result));
				}).detach();
			} else {
				WCHAR folder[MAX_PATH]{};
				if (PersonalStorage_GetDataFolder(folder, ConfigArchive_BackupFolder, false)) {
					ConfigArchive_PruneLocalVersions(folder, context.limit);
				}
				RefreshVersionHistory(dialog, context);
			}
		}
		return TRUE;
	}
	if (message != WM_COMMAND) return FALSE;
	switch (LOWORD(wParam)) {
	case IDCANCEL:
		SaveBackupLimit(dialog, context);
		EndDialog(dialog, IDCANCEL);
		return TRUE;
	case IDC_CONFIG_BACKUP_LIMIT:
		if (HIWORD(wParam) == EN_KILLFOCUS) SaveBackupLimit(dialog, context);
		return TRUE;
	case IDC_CONFIG_CONNECTION:
	case IDC_CONFIG_CLOUD_ENABLE:
	case IDC_CONFIG_AUTO_SAVE: {
		if (context.busy) return TRUE;
		const UINT command = LOWORD(wParam) == IDC_CONFIG_CONNECTION ? IDM_WEBDAV_SETTINGS
			: LOWORD(wParam) == IDC_CONFIG_CLOUD_ENABLE ? IDM_PERSONAL_WEBDAV : IDM_CLOSE_BACKUP;
		SendMessageW(GetParent(dialog), WM_COMMAND, command, 0);
		UpdateConfigManagerControls(dialog, context);
		if (IsCloudHistory(dialog)) RefreshVersionHistory(dialog, context);
		return TRUE;
	}
	case IDC_CONFIG_SOURCE_LOCAL:
	case IDC_CONFIG_SOURCE_CLOUD:
		if (HIWORD(wParam) == BN_CLICKED) RefreshVersionHistory(dialog, context);
		return TRUE;
	case IDC_CONFIG_VERSIONS:
		if (HIWORD(wParam) == LBN_SELCHANGE) {
			const int index = static_cast<int>(SendDlgItemMessageW(dialog, IDC_CONFIG_VERSIONS, LB_GETCURSEL, 0, 0));
			EnableWindow(GetDlgItem(dialog, IDC_CONFIG_RESTORE_VERSION), !context.busy && index >= 0);
			EnableWindow(GetDlgItem(dialog, IDC_CONFIG_DELETE_VERSION), !context.busy && index >= 0);
			if (index >= 0) ShowVersionDetails(dialog, context, index);
		}
		return TRUE;
	case IDC_CONFIG_DELETE_VERSION:
		DeleteSelectedVersion(dialog, context);
		return TRUE;
	case IDC_CONFIG_REFRESH:
		RefreshVersionHistory(dialog, context);
		return TRUE;
	case IDC_CONFIG_CREATE_VERSION:
		BackUpFromDialog(dialog, context);
		return TRUE;
	case IDC_CONFIG_RESTORE_VERSION:
	case IDC_CONFIG_IMPORT:
		RestoreFromDialog(dialog, context, LOWORD(wParam) == IDC_CONFIG_IMPORT);
		return TRUE;
	case IDC_CONFIG_EXPORT: {
		WCHAR path[MAX_PATH]{};
		if (PickBackupFile(dialog, path, true)) {
			const bool ok = ConfigArchive_Export(path, ConfigArchive_AllFiles);
			ShowCenteredMessageBox(dialog, ok ? LocalText(L"Settings exported.", L"设置已导出。")
				: LocalText(L"Could not export settings.", L"无法导出设置。"),
				LocalText(L"Export Settings", L"导出设置"), MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONERROR));
		}
		return TRUE;
	}
	}
	return FALSE;
}

} // namespace

void PersonalStorage_ShowConfigManager(HINSTANCE instance, HWND parent, const WebDAVSettings &cloud,
	bool &cloudEnabled, bool &backupOnExit, PersonalStorage_ApplySettings applySettings) noexcept {
	ConfigManagerContext context{cloud, cloudEnabled, backupOnExit, applySettings};
	ThemedDialogBoxParam(instance, MAKEINTRESOURCEW(IDD_CONFIG_MANAGER), parent, ConfigManagerDialogProc, reinterpret_cast<LPARAM>(&context));
}

bool PersonalStorage_ConfigureWebDAV(HINSTANCE instance, HWND parent, WebDAVSettings &settings) noexcept {
	return ThemedDialogBoxParam(instance, MAKEINTRESOURCEW(IDD_WEBDAV_SETTINGS), parent,
		WebDAVDialogProc, reinterpret_cast<LPARAM>(&settings)) == IDOK;
}
