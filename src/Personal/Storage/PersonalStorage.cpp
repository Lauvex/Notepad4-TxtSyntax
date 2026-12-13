#include <windows.h>
#include <windowsx.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <wincred.h>
#include <xmllite.h>
#include <commdlg.h>
#include <uxtheme.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <cctype>
#include <cstring>
#include <iterator>
#include <strsafe.h>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "Personal/Storage/PersonalStorage.h"
#include "Personal/Settings/PersonalSettings.h"
#include "Helpers.h"
#include "DarkMode.h"
#include "Styles.h"
#include "Personal/Theme/PersonalThemes.h"
#include "resource.h"

extern LANGID uiLanguage;

namespace {

bool ChineseUI() noexcept {
	const LANGID language = uiLanguage == LANG_USER_DEFAULT ? GetUserDefaultUILanguage() : uiLanguage;
	return PRIMARYLANGID(language) == LANG_CHINESE
		&& SUBLANGID(language) != SUBLANG_CHINESE_TRADITIONAL
		&& SUBLANGID(language) != SUBLANG_CHINESE_HONGKONG
		&& SUBLANGID(language) != SUBLANG_CHINESE_MACAU;
}

LPCWSTR LocalText(LPCWSTR english, LPCWSTR chinese) noexcept {
	return ChineseUI() ? chinese : english;
}

std::wstring EscapePathPart(const std::wstring &name) {
	const int count = WideCharToMultiByte(CP_UTF8, 0, name.c_str(), static_cast<int>(name.size()),
		nullptr, 0, nullptr, nullptr);
	if (count <= 0) return {};
	std::string utf8(static_cast<size_t>(count), '\0');
	WideCharToMultiByte(CP_UTF8, 0, name.c_str(), static_cast<int>(name.size()),
		utf8.data(), count, nullptr, nullptr);
	std::wstring escaped;
	constexpr wchar_t hex[] = L"0123456789ABCDEF";
	for (unsigned char byte : utf8) {
		if ((byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z')
			|| (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' || byte == '.') {
			escaped += static_cast<wchar_t>(byte);
		} else {
			escaped += L'%';
			escaped += hex[byte >> 4];
			escaped += hex[byte & 15];
		}
	}
	return escaped;
}

std::wstring CredentialTarget(LPCWSTR url) {
	return std::wstring(L"Notepad4-TxtSyntax/WebDAV/") + url;
}

bool ReadPassword(const WebDAVSettings &settings, std::wstring &password) {
	PCREDENTIALW credential = nullptr;
	const std::wstring target = CredentialTarget(settings.url);
	if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &credential)) return false;
	const bool matches = credential->UserName && lstrcmpW(credential->UserName, settings.user) == 0
		&& credential->CredentialBlobSize && credential->CredentialBlob;
	if (matches) {
		password.assign(reinterpret_cast<LPCWSTR>(credential->CredentialBlob),
			credential->CredentialBlobSize / sizeof(WCHAR));
	}
	CredFree(credential);
	return matches;
}

void DeletePassword(LPCWSTR url) noexcept {
	if (!url || !*url) return;
	const std::wstring target = CredentialTarget(url);
	CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0);
}

bool WritePassword(const WebDAVSettings &settings, LPCWSTR password) {
	const std::wstring target = CredentialTarget(settings.url);
	CREDENTIALW credential{};
	credential.Type = CRED_TYPE_GENERIC;
	credential.TargetName = const_cast<LPWSTR>(target.c_str());
	credential.UserName = const_cast<LPWSTR>(settings.user);
	credential.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<LPWSTR>(password));
	credential.CredentialBlobSize = lstrlenW(password) * sizeof(WCHAR);
	credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
	return CredWriteW(&credential, 0) != FALSE;
}

void ProbeWebDAV(const WebDAVSettings &settings, DWORD &statusCode,
	LPCWSTR passwordOverride = nullptr);
bool ProbeWrite(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride);
bool TransferWebDAV(const WebDAVSettings &settings, LPCWSTR localPath, LPCWSTR remoteKey, bool upload,
	DWORD &statusCode, LPCWSTR method = nullptr, LPCWSTR passwordOverride = nullptr);
bool ProbeWriteRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, DWORD &statusCode, LPCWSTR passwordOverride);
bool TransferWebDAVRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, LPCWSTR localPath, LPCWSTR remoteKey,
	bool upload, DWORD &statusCode, LPCWSTR method, LPCWSTR passwordOverride);
bool EnsureFolderRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, DWORD &statusCode, LPCWSTR passwordOverride);
std::wstring ResolveWebDAVRoot(const WebDAVSettings &settings, LPCWSTR passwordOverride);
void ResetWebDAVRootCache() noexcept;
std::wstring BaseWebDAVURL(LPCWSTR url);
std::wstring ChildWebDAVURL(LPCWSTR url);

void ApplyWebDAVDialogTheme(HWND dialog) noexcept {
	const bool dark = StyleTheme_IsDark(styleThemeActive);
	PersonalTheme_ApplyFrame(dialog);
	for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
		SetWindowTheme(child, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	}
	RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void ReadWebDAVFields(HWND dialog, WebDAVSettings &proposed) noexcept {
	GetDlgItemTextW(dialog, IDC_WEBDAV_URL, proposed.url, static_cast<int>(std::size(proposed.url)));
	GetDlgItemTextW(dialog, IDC_WEBDAV_USER, proposed.user, static_cast<int>(std::size(proposed.user)));
	GetDlgItemTextW(dialog, IDC_WEBDAV_PROXY, proposed.proxy, static_cast<int>(std::size(proposed.proxy)));
}

HINTERNET OpenWebDAVSession(const WebDAVSettings &settings) noexcept {
	HINTERNET session = WinHttpOpen(L"Notepad4-TxtSyntax/1.0",
		WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session) return nullptr;
	if (*settings.proxy) {
		WINHTTP_PROXY_INFO info{};
		info.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
		info.lpszProxy = const_cast<LPWSTR>(settings.proxy);
		if (!WinHttpSetOption(session, WINHTTP_OPTION_PROXY, &info, sizeof(info))) {
			WinHttpCloseHandle(session);
			return nullptr;
		}
	}
	return session;
}

bool HasSavedPassword(const WebDAVSettings &settings) {
	std::wstring password;
	const bool saved = *settings.url && *settings.user && ReadPassword(settings, password) && !password.empty();
	if (!password.empty()) SecureZeroMemory(password.data(), password.size() * sizeof(WCHAR));
	return saved;
}

// Password fields are never filled with the real secret again. When a credential
// exists the empty field shows fixed password dots so the saved state is visible.
constexpr LPCWSTR SavedPasswordMask = L"\x2022\x2022\x2022\x2022\x2022\x2022\x2022\x2022";

bool IsMaskedPasswordText(LPCWSTR text) noexcept {
	return text && lstrcmpW(text, SavedPasswordMask) == 0;
}

void SyncPasswordMask(HWND dialog, bool saved) {
	WCHAR current[256]{};
	GetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, current, static_cast<int>(std::size(current)));
	if (saved) {
		if (!*current) SetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, SavedPasswordMask);
	} else if (IsMaskedPasswordText(current)) {
		SetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, L"");
	}
}

void UpdateWebDAVCredentialStatus(HWND dialog) {
	WebDAVSettings settings{};
	ReadWebDAVFields(dialog, settings);
	const bool saved = HasSavedPassword(settings);
	const LPCWSTR label = saved
		? LocalText(L"Password saved. Leave the password field empty to keep it.", L"密码已保存。留空可继续使用已保存的密码。")
		: LocalText(L"No password saved for this folder and user.", L"此地址和用户名尚未保存密码。");
	SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, label);
	SyncPasswordMask(dialog, saved);
}

bool ReadAndValidateSettings(HWND dialog, WebDAVSettings &proposed) noexcept {
	ReadWebDAVFields(dialog, proposed);
	URL_COMPONENTSW parts{};
	parts.dwStructSize = sizeof(parts);
	parts.dwHostNameLength = DWORD(-1);
	parts.dwExtraInfoLength = DWORD(-1);
	if (!WinHttpCrackUrl(proposed.url, 0, 0, &parts) || !parts.dwHostNameLength
		|| (parts.nScheme != INTERNET_SCHEME_HTTPS && parts.nScheme != INTERNET_SCHEME_HTTP)
		|| (parts.nScheme == INTERNET_SCHEME_HTTP && *proposed.user) || parts.dwExtraInfoLength) {
		ShowCenteredMessageBox(dialog, LocalText(L"Use a valid WebDAV folder URL; credentials require HTTPS.",
			L"请填写有效的 WebDAV 文件夹地址；账号密码需要 HTTPS。"),
			L"WebDAV", MB_OK | MB_ICONWARNING);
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
	if (message == WM_INITDIALOG) {
		SetWindowLongPtrW(dialog, DWLP_USER, lParam);
		const auto *settings = reinterpret_cast<const WebDAVSettings *>(lParam);
		SetDlgItemTextW(dialog, IDC_WEBDAV_URL, settings->url);
		SetDlgItemTextW(dialog, IDC_WEBDAV_USER, settings->user);
		SetDlgItemTextW(dialog, IDC_WEBDAV_PROXY, settings->proxy);
		SetWindowSubclass(GetDlgItem(dialog, IDC_WEBDAV_URL), WebDAVEditSubclass, 1, 0);
		SetWindowSubclass(GetDlgItem(dialog, IDC_WEBDAV_PASSWORD), WebDAVEditSubclass, 2, 0);
		UpdateWebDAVCredentialStatus(dialog);
		ApplyWebDAVDialogTheme(dialog);
		CenterDlgInParent(dialog);
		return TRUE;
	}
	if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT
		|| message == WM_CTLCOLORLISTBOX || message == WM_CTLCOLORBTN) {
		return PersonalTheme_ControlColor(message, reinterpret_cast<HDC>(wParam));
	}
	if (message == WM_NOTIFY) {
		const LRESULT draw = PersonalTheme_DrawButton(reinterpret_cast<const NMHDR *>(lParam));
		if (draw != -1) {
			SetWindowLongPtrW(dialog, DWLP_MSGRESULT, draw);
			return TRUE;
		}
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
	if (message != WM_COMMAND) return FALSE;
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
	auto *settings = reinterpret_cast<WebDAVSettings *>(GetWindowLongPtrW(dialog, DWLP_USER));
	WebDAVSettings proposed{};
	if (!ReadAndValidateSettings(dialog, proposed)) return TRUE;
	WCHAR password[256]{};
	GetDlgItemTextW(dialog, IDC_WEBDAV_PASSWORD, password, static_cast<int>(std::size(password)));
	if (IsMaskedPasswordText(password)) *password = L'\0';
	if ((*password && !*proposed.user) || (!*password && *proposed.user && !HasSavedPassword(proposed))) {
		SecureZeroMemory(password, sizeof(password));
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS,
			LocalText(L"Enter both the user name and password for this folder.", L"请填写这个文件夹对应的用户名和密码。"));
		UpdateWindow(GetDlgItem(dialog, IDC_WEBDAV_CREDENTIAL_STATUS));
		return TRUE;
	}
	LPCWSTR const passwordOverride = *password ? password : nullptr;
	if (LOWORD(wParam) == IDC_WEBDAV_TEST) {
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, LocalText(L"Testing the connection…", L"正在测试连接…"));
		UpdateWindow(GetDlgItem(dialog, IDC_WEBDAV_CREDENTIAL_STATUS));
		DWORD status = 0;
		ProbeWebDAV(proposed, status, passwordOverride);
		const bool readable = status == 207 || status == 200;
		WCHAR resultMessage[512]{};
		if (!readable) {
			swprintf_s(resultMessage, LocalText(L"WebDAV connection failed (HTTP %lu).", L"WebDAV 连接失败（HTTP %lu）。"), status);
		} else {
			DWORD writeStatus = 0;
			if (ProbeWrite(proposed, writeStatus, passwordOverride)) {
				lstrcpyW(resultMessage, LocalText(L"WebDAV connection succeeded: the backup folder is readable and writable.",
					L"WebDAV 连接成功：备份文件夹可读可写。"));
			} else if (writeStatus == HTTP_STATUS_NOT_FOUND || writeStatus == HTTP_STATUS_FORBIDDEN) {
				swprintf_s(resultMessage, LocalText(
					L"The server did not allow creating backup files (HTTP %lu). Check the account permissions.",
					L"服务器不允许创建备份文件（HTTP %lu）。请检查账号权限。"), writeStatus);
			} else {
				swprintf_s(resultMessage, LocalText(L"WebDAV is readable, but the write test failed (HTTP %lu).",
					L"WebDAV 可以读取，但写入测试失败（HTTP %lu）。"), writeStatus);
			}
		}
		SecureZeroMemory(password, sizeof(password));
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, resultMessage);
		UpdateWindow(GetDlgItem(dialog, IDC_WEBDAV_CREDENTIAL_STATUS));
		return TRUE;
	}

	DWORD writeStatus = 0;
	if (*proposed.user && !ProbeWrite(proposed, writeStatus, passwordOverride)
		&& (writeStatus == HTTP_STATUS_NOT_FOUND || writeStatus == HTTP_STATUS_FORBIDDEN)) {
		SecureZeroMemory(password, sizeof(password));
		WCHAR statusText[256]{};
		swprintf_s(statusText, LocalText(
			L"Could not create backup files in the WebDAV folder (HTTP %lu).",
			L"无法在 WebDAV 文件夹中创建备份文件（HTTP %lu）。"), writeStatus);
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS, statusText);
		UpdateWindow(GetDlgItem(dialog, IDC_WEBDAV_CREDENTIAL_STATUS));
		return TRUE;
	}
	const WebDAVSettings previous = *settings;
	if (*password && !WritePassword(proposed, password)) {
		SecureZeroMemory(password, sizeof(password));
		SetDlgItemTextW(dialog, IDC_WEBDAV_CREDENTIAL_STATUS,
			LocalText(L"Could not store the credential.", L"无法保存凭据。"));
		UpdateWindow(GetDlgItem(dialog, IDC_WEBDAV_CREDENTIAL_STATUS));
		return TRUE;
	}
	SecureZeroMemory(password, sizeof(password));
	if (lstrcmpiW(previous.url, proposed.url) != 0) DeletePassword(previous.url);
	*settings = proposed;
	ResetWebDAVRootCache();
	EndDialog(dialog, IDOK);
	return TRUE;
}

bool TransferWebDAVRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, LPCWSTR localPath, LPCWSTR remoteKey,
	bool upload, DWORD &statusCode, LPCWSTR method, LPCWSTR passwordOverride) {
	statusCode = 0;
	const bool listing = method && lstrcmpW(method, L"PROPFIND") == 0;
	const bool deleting = method && lstrcmpW(method, L"DELETE") == 0;
	const bool collection = method && lstrcmpW(method, L"MKCOL") == 0;
	if (!rootUrl || !*rootUrl || (!deleting && !collection && (!localPath || !*localPath))
		|| (!listing && !deleting && !collection && (!remoteKey || !*remoteKey))) return false;
	WCHAR host[256]{}, object[1024]{}, extra[1024]{};
	URL_COMPONENTSW parts{};
	parts.dwStructSize = sizeof(parts);
	parts.lpszHostName = host;
	parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
	parts.lpszUrlPath = object;
	parts.dwUrlPathLength = static_cast<DWORD>(std::size(object));
	parts.lpszExtraInfo = extra;
	parts.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
	if (!WinHttpCrackUrl(rootUrl, 0, 0, &parts)) return false;
	if (parts.nScheme != INTERNET_SCHEME_HTTPS && (parts.nScheme != INTERNET_SCHEME_HTTP || *settings.user)) return false;
	if (*extra) return false;
	std::wstring resource = *object ? object : L"/";
	if (resource.back() != L'/') resource += L'/';
	if (!listing && !collection) resource += EscapePathPart(remoteKey);
	HINTERNET session = OpenWebDAVSession(settings);
	if (!session) return false;
	WinHttpSetTimeouts(session, 10000, 10000, 20000, 20000);
	HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
	HINTERNET request = connection ? WinHttpOpenRequest(connection, method ? method : (upload ? L"PUT" : L"GET"), resource.c_str(),
		nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
		parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
	HANDLE file = INVALID_HANDLE_VALUE;
	DWORD length = 0;
	if (upload) {
		file = CreateFileW(localPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		LARGE_INTEGER size{};
		if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &size) || size.QuadPart > MAXDWORD) {
			if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
			if (request) WinHttpCloseHandle(request);
			if (connection) WinHttpCloseHandle(connection);
			WinHttpCloseHandle(session);
			return false;
		}
		length = size.LowPart;
	} else if (!deleting && !collection) {
		file = CreateFileW(localPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	}
	bool success = request && (deleting || collection || file != INVALID_HANDLE_VALUE);
	if (success && listing) {
		success = WinHttpAddRequestHeaders(request, L"Depth: 1", DWORD(-1), WINHTTP_ADDREQ_FLAG_ADD) != FALSE;
	}
	std::wstring password;
	if (passwordOverride) {
		password = passwordOverride;
	} else if (success && *settings.user) {
		ReadPassword(settings, password);
	}
	if (success && *settings.user && !password.empty()) {
		if (upload) {
			// Authenticate before sending the body. A server may reject an
			// unauthenticated PUT before WinHTTP can replay its streamed body.
			DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
			success = WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)) != FALSE
				&& WinHttpSetCredentials(request, WINHTTP_AUTH_TARGET_SERVER, WINHTTP_AUTH_SCHEME_BASIC,
					settings.user, password.c_str(), nullptr) != FALSE;
		}
	}
	for (int attempt = 0; success && attempt < 2; ++attempt) {
		if (upload) SetFilePointer(file, 0, nullptr, FILE_BEGIN);
		success = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
			WINHTTP_NO_REQUEST_DATA, 0, length, 0) != FALSE;
		if (success && upload) {
			char buffer[65536];
			DWORD got = 0;
			for (;;) {
				if (!ReadFile(file, buffer, sizeof(buffer), &got, nullptr)) { success = false; break; }
				if (!got) break;
				DWORD written = 0;
				if (!WinHttpWriteData(request, buffer, got, &written) || written != got) {
					success = false;
					break;
				}
			}
		}
		if (success) success = WinHttpReceiveResponse(request, nullptr) != FALSE;
		if (success) {
			DWORD bytes = sizeof(statusCode);
			success = WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
				WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &bytes, WINHTTP_NO_HEADER_INDEX) != FALSE;
		}
		if (success && statusCode == HTTP_STATUS_DENIED && attempt == 0 && *settings.user && !password.empty()) {
			DWORD supported = 0, first = 0, target = 0;
			if (WinHttpQueryAuthSchemes(request, &supported, &first, &target)) {
				DWORD scheme = (supported & WINHTTP_AUTH_SCHEME_DIGEST) ? WINHTTP_AUTH_SCHEME_DIGEST
					: ((supported & WINHTTP_AUTH_SCHEME_BASIC) ? WINHTTP_AUTH_SCHEME_BASIC : 0);
				if (scheme && WinHttpSetCredentials(request, WINHTTP_AUTH_TARGET_SERVER, scheme,
					settings.user, password.c_str(), nullptr)) continue;
			}
		}
		break;
	}
	if (success) success = statusCode >= 200 && statusCode < 300;
	if (success && !upload && !deleting && !collection) {
		char buffer[65536];
		for (;;) {
			DWORD received = 0;
			if (!WinHttpReadData(request, buffer, sizeof(buffer), &received)) { success = false; break; }
			if (!received) break;
			DWORD written = 0;
			if (!WriteFile(file, buffer, received, &written, nullptr) || written != received) { success = false; break; }
		}
	}
	if (!password.empty()) SecureZeroMemory(password.data(), password.size() * sizeof(WCHAR));
	if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
	if (request) WinHttpCloseHandle(request);
	if (connection) WinHttpCloseHandle(connection);
	WinHttpCloseHandle(session);
	return success;
}

std::wstring BaseWebDAVURL(LPCWSTR url) {
	std::wstring base = url ? url : L"";
	if (!base.empty() && base.back() != L'/') base += L'/';
	return base;
}

std::wstring ChildWebDAVURL(LPCWSTR url) {
	std::wstring base = url ? url : L"";
	if (base.empty()) return base;
	while (base.size() > 1 && base.back() == L'/') base.pop_back();
	const size_t slash = base.find_last_of(L'/');
	const std::wstring last = slash == std::wstring::npos ? base : base.substr(slash + 1);
	if (_wcsicmp(last.c_str(), L"Notepad4-TxtSyntax") == 0) return base + L"/";
	if (base.back() != L'/') base += L'/';
	base += L"Notepad4-TxtSyntax/";
	return base;
}

bool EnsureFolderRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, DWORD &statusCode, LPCWSTR passwordOverride) {
	statusCode = 0;
	if (TransferWebDAVRaw(settings, rootUrl, nullptr, nullptr, false, statusCode, L"MKCOL", passwordOverride)) return true;
	return statusCode == 405 || statusCode == 301 || statusCode == 200;
}

bool ProbeWriteRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, DWORD &statusCode, LPCWSTR passwordOverride) {
	WCHAR folder[MAX_PATH]{}, local[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(folder, L"Recovery", true)
		|| !GetTempFileNameW(folder, L"N4W", 0, local)) return false;
	HANDLE file = CreateFileW(local, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	const char payload[] = "notepad4 write test";
	DWORD written = 0;
	const bool wrote = WriteFile(file, payload, sizeof(payload) - 1, &written, nullptr) != FALSE;
	CloseHandle(file);
	bool success = false;
	if (wrote) {
		GUID guid{};
		WCHAR name[64]{};
		if (SUCCEEDED(CoCreateGuid(&guid))) {
			swprintf_s(name, L"Notepad4-WriteTest-%08lX.tmp", guid.Data1);
			success = TransferWebDAVRaw(settings, rootUrl, local, name, true, statusCode, nullptr, passwordOverride);
			if (success) {
				DWORD deleteStatus = 0;
				TransferWebDAVRaw(settings, rootUrl, nullptr, name, false, deleteStatus, L"DELETE", passwordOverride);
			}
		}
	}
	DeleteFileW(local);
	return success;
}

// Choose the storage folder once per server address: prefer the dedicated
// Notepad4-TxtSyntax collection, but fall back to the configured folder when the
// server cannot create collections there. This keeps the provider address as the
// user entered it and works for providers that do (or do not) allow a writable root.
std::wstring webdavCachedBase;
std::wstring webdavCachedRoot;

void ResetWebDAVRootCache() noexcept {
	webdavCachedBase.clear();
	webdavCachedRoot.clear();
}

std::wstring ResolveWebDAVRoot(const WebDAVSettings &settings, LPCWSTR passwordOverride) {
	const std::wstring base = BaseWebDAVURL(settings.url);
	if (base.empty()) return base;
	if (!webdavCachedRoot.empty() && webdavCachedBase == base) return webdavCachedRoot;
	const std::wstring child = ChildWebDAVURL(base.c_str());
	DWORD status = 0;
	if (!child.empty()) {
		EnsureFolderRaw(settings, child.c_str(), status, passwordOverride);
		if (ProbeWriteRaw(settings, child.c_str(), status, passwordOverride)) {
			webdavCachedBase = base;
			webdavCachedRoot = child;
			return webdavCachedRoot;
		}
	}
	if (ProbeWriteRaw(settings, base.c_str(), status, passwordOverride)) {
		webdavCachedBase = base;
		webdavCachedRoot = base;
		return webdavCachedRoot;
	}
	// A transient network failure must not pin the cache to a folder that may
	// not exist; the next attempt should probe again.
	return child;
}

bool TransferWebDAV(const WebDAVSettings &settings, LPCWSTR localPath, LPCWSTR remoteKey, bool upload,
	DWORD &statusCode, LPCWSTR method, LPCWSTR passwordOverride) {
	const std::wstring root = ResolveWebDAVRoot(settings, passwordOverride);
	return TransferWebDAVRaw(settings, root.c_str(), localPath, remoteKey, upload, statusCode, method, passwordOverride);
}

void ProbeWebDAV(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride) {
	statusCode = 0;
	const std::wstring root = ResolveWebDAVRoot(settings, passwordOverride);
	if (root.empty()) return;
	WCHAR host[256]{}, object[1024]{}, extra[1024]{};
	URL_COMPONENTSW parts{};
	parts.dwStructSize = sizeof(parts);
	parts.lpszHostName = host;
	parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
	parts.lpszUrlPath = object;
	parts.dwUrlPathLength = static_cast<DWORD>(std::size(object));
	parts.lpszExtraInfo = extra;
	parts.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
	if (!WinHttpCrackUrl(root.c_str(), 0, 0, &parts) || *extra
		|| (parts.nScheme != INTERNET_SCHEME_HTTPS && (parts.nScheme != INTERNET_SCHEME_HTTP || *settings.user))) return;
	std::wstring resource = *object ? object : L"/";
	if (resource.back() != L'/') resource += L'/';
	HINTERNET session = OpenWebDAVSession(settings);
	if (!session) return;
	WinHttpSetTimeouts(session, 10000, 10000, 20000, 20000);
	HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
	HINTERNET request = connection ? WinHttpOpenRequest(connection, L"PROPFIND", resource.c_str(), nullptr,
		WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
		parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
	std::wstring password;
	if (request) {
		if (*settings.user) {
			if (passwordOverride) password = passwordOverride;
			else ReadPassword(settings, password);
		}
		constexpr char payload[] = "<d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/></d:prop></d:propfind>";
		constexpr wchar_t headers[] = L"Depth: 0\r\nContent-Type: text/xml; charset=utf-8\r\n";
		for (int attempt = 0; attempt < 2; ++attempt) {
			if (!WinHttpSendRequest(request, headers, static_cast<DWORD>(-1),
				const_cast<char *>(payload), sizeof(payload) - 1, sizeof(payload) - 1, 0)
				|| !WinHttpReceiveResponse(request, nullptr)) break;
			DWORD bytes = sizeof(statusCode);
			if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
				WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &bytes, WINHTTP_NO_HEADER_INDEX)) break;
			if (statusCode == HTTP_STATUS_DENIED && attempt == 0 && *settings.user && !password.empty()) {
				DWORD supported = 0, first = 0, target = 0;
				if (WinHttpQueryAuthSchemes(request, &supported, &first, &target)) {
					DWORD scheme = (supported & WINHTTP_AUTH_SCHEME_DIGEST) ? WINHTTP_AUTH_SCHEME_DIGEST
						: ((supported & WINHTTP_AUTH_SCHEME_BASIC) ? WINHTTP_AUTH_SCHEME_BASIC : 0);
					if (scheme && WinHttpSetCredentials(request, WINHTTP_AUTH_TARGET_SERVER, scheme,
						settings.user, password.c_str(), nullptr)) continue;
				}
			}
			break;
		}
	}
	if (!password.empty()) SecureZeroMemory(password.data(), password.size() * sizeof(WCHAR));
	if (request) WinHttpCloseHandle(request);
	if (connection) WinHttpCloseHandle(connection);
	WinHttpCloseHandle(session);
}

bool ProbeWrite(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride) {
	const std::wstring root = ResolveWebDAVRoot(settings, passwordOverride);
	return ProbeWriteRaw(settings, root.c_str(), statusCode, passwordOverride);
}

constexpr LPCWSTR ConfigFileNames[] = {
	L"Notepad4.ini", L"Notepad4 DarkTheme.ini", L"Notepad4 Solarized Light.ini",
	L"Notepad4 Tango Warm Dark.ini", L"Notepad4 Gruvbox Dark.ini",
	L"Notepad4 Gruvbox Light.ini", L"matepath.ini",
	L"Notepad4 Graphite Light.ini",
	L"Notepad4 Graphite Dark.ini",
	L"Notepad4 Mist Blue Light.ini",
	L"Notepad4 Mist Blue Dark.ini",
	L"Notepad4 Pine Light.ini",
	L"Notepad4 Pine Dark.ini",
	L"Notepad4 Plum Light.ini",
	L"Notepad4 Plum Dark.ini",
	L"Notepad4 Sandstone Light.ini",
	L"Notepad4 Sandstone Dark.ini",
	L"Notepad4 Custom 1.ini", L"Notepad4 Custom 2.ini", L"Notepad4 Custom 3.ini",
	L"SyntaxConfigs", // Virtual archive entry, not a file in the Config directory.
	L"Personal.ini", // Personal settings schema; kept after the virtual entry for archive compatibility.
};
constexpr unsigned char ConfigArchiveMagic[] = {'N', '4', 'C', 'F', 'G', '0', '1', 0};
constexpr size_t MaxConfigFileSize = 4 * 1024 * 1024;
constexpr size_t MaxConfigArchiveSize = 32 * 1024 * 1024;
// Archive indexes are fixed for compatibility. SyntaxConfigs stays at 20 and
// Personal.ini is appended as index 21 so existing .n4cfg files keep working.
constexpr uint32_t SyntaxConfigIndex = static_cast<uint32_t>(std::size(ConfigFileNames) - 2);
constexpr uint32_t PersonalConfigIndex = static_cast<uint32_t>(std::size(ConfigFileNames) - 1);
static_assert(SyntaxConfigIndex == 20, "keep the archive index of the syntax entry stable");
constexpr uint32_t SyntaxConfigFile = 1u << SyntaxConfigIndex;
constexpr uint32_t PersonalConfigFile = 1u << PersonalConfigIndex;

constexpr uint32_t AllConfigFiles = (1u << std::size(ConfigFileNames)) - 1;
// Archive file indexes are fixed for compatibility with existing .n4cfg files.
constexpr uint32_t EditorConfigFile = 1u << 0;
constexpr uint32_t MatepathConfigFile = 1u << 6;
constexpr struct {
	int control;
	uint32_t files;
} ConfigRestoreModules[] = {
	{IDC_CONFIG_RESTORE_EDITOR, EditorConfigFile | PersonalConfigFile},
	{IDC_CONFIG_RESTORE_THEMES, AllConfigFiles & ~(EditorConfigFile | PersonalConfigFile | MatepathConfigFile | SyntaxConfigFile)},
	{IDC_CONFIG_RESTORE_SYNTAX, SyntaxConfigFile},
	{IDC_CONFIG_RESTORE_MATEPATH, MatepathConfigFile},
};

struct ConfigFileData {
	uint32_t index;
	std::vector<unsigned char> bytes;
};

bool ReadAllBytes(LPCWSTR path, std::vector<unsigned char> &bytes, size_t maximum) {
	HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	LARGE_INTEGER size{};
	bool success = GetFileSizeEx(file, &size) && size.QuadPart >= 0
		&& static_cast<ULONGLONG>(size.QuadPart) <= maximum;
	if (success) {
		bytes.resize(static_cast<size_t>(size.QuadPart));
		size_t offset = 0;
		while (offset < bytes.size()) {
			DWORD received = 0;
			if (!ReadFile(file, bytes.data() + offset, static_cast<DWORD>(bytes.size() - offset), &received, nullptr)
				|| !received) { success = false; break; }
			offset += received;
		}
	}
	CloseHandle(file);
	if (!success) bytes.clear();
	return success;
}

bool WriteAllBytesAtomic(LPCWSTR path, const std::vector<unsigned char> &bytes) {
	WCHAR folder[MAX_PATH]{};
	lstrcpynW(folder, path, MAX_PATH);
	if (!PathRemoveFileSpecW(folder) || !PathIsDirectoryW(folder)) return false;
	WCHAR temporary[MAX_PATH]{};
	if (!GetTempFileNameW(folder, L"N4C", 0, temporary)) return false;
	HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	bool success = file != INVALID_HANDLE_VALUE;
	if (success) {
		size_t offset = 0;
		while (offset < bytes.size()) {
			DWORD written = 0;
			if (!WriteFile(file, bytes.data() + offset, static_cast<DWORD>(bytes.size() - offset), &written, nullptr)
				|| !written) { success = false; break; }
			offset += written;
		}
		if (!FlushFileBuffers(file)) success = false;
		CloseHandle(file);
	}
	if (success) success = MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
	if (!success) DeleteFileW(temporary);
	return success;
}

void PutU32(std::vector<unsigned char> &bytes, uint32_t value) {
	for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<unsigned char>(value >> (i * 8)));
}

bool TakeU32(const std::vector<unsigned char> &bytes, size_t &offset, uint32_t &value) noexcept {
	if (bytes.size() - offset < 4) return false;
	value = 0;
	for (int i = 0; i < 4; ++i) value |= static_cast<uint32_t>(bytes[offset++]) << (i * 8);
	return true;
}

uint32_t ConfigChecksum(const std::vector<unsigned char> &bytes) noexcept {
	uint32_t value = 2166136261u;
	for (unsigned char byte : bytes) { value ^= byte; value *= 16777619u; }
	return value;
}

struct SyntaxBackupFile {
	uint32_t group;
	std::string name;
	std::vector<unsigned char> bytes;
};

constexpr LPCWSTR SyntaxFolders[] = {L"Syntax\\Overrides", L"Syntax\\Custom"};

bool IsSyntaxBackupName(std::string_view name) noexcept {
	if (name.size() <= 4 || name.size() > 52 || !name.ends_with(".ini")) return false;
	name.remove_suffix(4);
	return std::all_of(name.begin(), name.end(), [](char ch) {
		return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
			|| (ch >= '0' && ch <= '9') || ch == '-';
	});
}

bool BuildSyntaxBackup(LPCWSTR configDir, std::vector<unsigned char> &bytes) {
	std::vector<SyntaxBackupFile> files;
	size_t total = 4;
	for (uint32_t group = 0; group < COUNTOF(SyntaxFolders); ++group) {
		WCHAR directory[MAX_PATH]{}, glob[MAX_PATH]{};
		if (!PathCombineW(directory, configDir, SyntaxFolders[group])
			|| !PathCombineW(glob, directory, L"*.ini")) return false;
		WIN32_FIND_DATAW info{};
		const HANDLE search = FindFirstFileW(glob, &info);
		if (search == INVALID_HANDLE_VALUE) continue;
		bool ok = true;
		do {
			if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			const std::wstring_view wide(info.cFileName);
			if (std::any_of(wide.begin(), wide.end(), [](WCHAR ch) { return ch > 127; })) continue;
			std::string name(wide.size(), '\0');
			std::transform(wide.begin(), wide.end(), name.begin(), [](WCHAR ch) { return static_cast<char>(ch); });
			if (!IsSyntaxBackupName(name)) continue;
			WCHAR path[MAX_PATH]{};
			SyntaxBackupFile entry{group, name, {}};
			ok = PathCombineW(path, directory, info.cFileName)
				&& ReadAllBytes(path, entry.bytes, MaxConfigFileSize)
				&& total + 12 + name.size() + entry.bytes.size() <= MaxConfigFileSize;
			if (!ok) break;
			total += 12 + name.size() + entry.bytes.size();
			files.push_back(std::move(entry));
		} while (FindNextFileW(search, &info));
		FindClose(search);
		if (!ok) return false;
	}
	if (files.empty()) return true;
	std::sort(files.begin(), files.end(), [](const auto &left, const auto &right) {
		return left.group != right.group ? left.group < right.group : left.name < right.name;
	});
	PutU32(bytes, static_cast<uint32_t>(files.size()));
	for (const auto &file : files) {
		PutU32(bytes, file.group);
		PutU32(bytes, static_cast<uint32_t>(file.name.size()));
		PutU32(bytes, static_cast<uint32_t>(file.bytes.size()));
		bytes.insert(bytes.end(), file.name.begin(), file.name.end());
		bytes.insert(bytes.end(), file.bytes.begin(), file.bytes.end());
	}
	return true;
}

bool ParseSyntaxBackup(const std::vector<unsigned char> &bytes, std::vector<SyntaxBackupFile> &files) {
	size_t offset = 0;
	uint32_t count = 0;
	if (!TakeU32(bytes, offset, count) || count > bytes.size() / 17) return false;
	for (uint32_t i = 0; i < count; ++i) {
		uint32_t group = 0, nameSize = 0, length = 0;
		if (!TakeU32(bytes, offset, group) || !TakeU32(bytes, offset, nameSize) || !TakeU32(bytes, offset, length)
			|| group >= COUNTOF(SyntaxFolders) || nameSize > bytes.size() - offset) return false;
		const std::string name(bytes.begin() + offset, bytes.begin() + offset + nameSize);
		offset += nameSize;
		if (!IsSyntaxBackupName(name) || length > bytes.size() - offset) return false;
		if (std::any_of(files.begin(), files.end(), [&](const auto &entry) {
			return entry.group == group && _stricmp(entry.name.c_str(), name.c_str()) == 0;
		})) return false;
		files.push_back({group, name, {bytes.begin() + offset, bytes.begin() + offset + length}});
		offset += length;
	}
	return offset == bytes.size();
}

bool ParseConfigArchive(const std::vector<unsigned char> &archive, std::vector<ConfigFileData> &files) {
	if (archive.size() < sizeof(ConfigArchiveMagic) + 4
		|| memcmp(archive.data(), ConfigArchiveMagic, sizeof(ConfigArchiveMagic)) != 0) return false;
	size_t offset = sizeof(ConfigArchiveMagic);
	uint32_t count = 0;
	if (!TakeU32(archive, offset, count) || count == 0 || count > std::size(ConfigFileNames)) return false;
	std::array<bool, std::size(ConfigFileNames)> seen{};
	for (uint32_t i = 0; i < count; ++i) {
		uint32_t index = 0, length = 0, checksum = 0;
		if (!TakeU32(archive, offset, index) || !TakeU32(archive, offset, length)
			|| !TakeU32(archive, offset, checksum) || index >= std::size(ConfigFileNames)
			|| seen[index] || length > MaxConfigFileSize || length > archive.size() - offset) return false;
		seen[index] = true;
		ConfigFileData file{index, {archive.begin() + offset, archive.begin() + offset + length}};
		if (ConfigChecksum(file.bytes) != checksum) return false;
		files.push_back(std::move(file));
		offset += length;
	}
	return offset == archive.size();
}

bool BuildConfigArchive(std::vector<unsigned char> &archive, uint32_t selected) {
	WCHAR configDir[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(configDir, L"Config", true)) return false;
	archive.assign(std::begin(ConfigArchiveMagic), std::end(ConfigArchiveMagic));
	PutU32(archive, 0);
	uint32_t count = 0;
	for (uint32_t i = 0; i < std::size(ConfigFileNames); ++i) {
		if (!(selected & (1u << i))) continue;
		std::vector<unsigned char> bytes;
		if (i == SyntaxConfigIndex) {
			if (!BuildSyntaxBackup(configDir, bytes)) return false;
			if (bytes.empty()) continue;
		} else {
			WCHAR source[MAX_PATH]{};
			if (!PathCombineW(source, configDir, ConfigFileNames[i]) || !PathFileExistsW(source)) continue;
			if (!ReadAllBytes(source, bytes, MaxConfigFileSize) && i < 7) return false;
		}
		PutU32(archive, i);
		PutU32(archive, static_cast<uint32_t>(bytes.size()));
		PutU32(archive, ConfigChecksum(bytes));
		archive.insert(archive.end(), bytes.begin(), bytes.end());
		++count;
	}
	if (!count || archive.size() > MaxConfigArchiveSize) return false;
	for (int i = 0; i < 4; ++i) archive[sizeof(ConfigArchiveMagic) + i] = static_cast<unsigned char>(count >> (i * 8));
	return true;
}

bool ExportConfigArchive(LPCWSTR path, uint32_t selected) {
	std::vector<unsigned char> archive;
	return BuildConfigArchive(archive, selected) && WriteAllBytesAtomic(path, archive);
}

constexpr auto BackupPrefix = std::wstring_view(L"Notepad4-Settings-");
constexpr auto BackupSuffix = std::wstring_view(L".n4cfg");
constexpr int DefaultBackupLimit = 10;
constexpr int MaximumBackupLimit = 100;
constexpr auto BackupFolder = L"Backups\\Settings";
constexpr auto LatestLocalBackup = L"Latest.n4cfg";
constexpr auto LegacyManualWebDAV = L"Notepad4-Settings.n4cfg";
constexpr auto LegacyAutoWebDAV = L"Notepad4-AutoSettings.n4cfg";
constexpr auto BackupINISection = L"Settings Backup";

int ReadBackupLimit() noexcept {
	return static_cast<int>(std::clamp<UINT>(IniGetInt(BackupINISection, L"VersionLimit", DefaultBackupLimit),
		1, MaximumBackupLimit));
}

bool IsVersionName(std::wstring_view name) noexcept {
	if (!name.starts_with(BackupPrefix) || !name.ends_with(BackupSuffix)) return false;
	const auto id = name.substr(BackupPrefix.size(), name.size() - BackupPrefix.size() - BackupSuffix.size());
	// yyyyMMdd-HHmmss-mmm-{M|A}-0123456789ABCDEF0123456789ABCDEF
	if (id.size() != 54 || id[8] != L'-' || id[15] != L'-' || id[19] != L'-'
		|| (id[20] != L'M' && id[20] != L'A') || id[21] != L'-') return false;
	constexpr auto digits = L"0123456789";
	return id.substr(0, 8).find_first_not_of(digits) == std::wstring_view::npos
		&& id.substr(9, 6).find_first_not_of(digits) == std::wstring_view::npos
		&& id.substr(16, 3).find_first_not_of(digits) == std::wstring_view::npos
		&& id.substr(22).find_first_not_of(L"0123456789ABCDEF") == std::wstring_view::npos;
}

std::wstring NewVersionName(bool automatic) {
	SYSTEMTIME now{};
	GetSystemTime(&now);
	GUID guid{};
	if (FAILED(CoCreateGuid(&guid))) return {};
	WCHAR guidText[40]{}, name[96]{};
	StringFromGUID2(guid, guidText, COUNTOF(guidText));
	std::wstring id;
	for (const WCHAR c : guidText) {
		if (iswxdigit(c)) id += static_cast<WCHAR>(towupper(c));
	}
	swprintf_s(name, L"%s%04u%02u%02u-%02u%02u%02u-%03u-%c-%s%s", BackupPrefix.data(),
		now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds,
		automatic ? L'A' : L'M', id.c_str(), BackupSuffix.data());
	return name;
}

std::vector<std::wstring> ListLocalVersions(LPCWSTR folder) {
	std::vector<std::wstring> versions;
	WCHAR pattern[MAX_PATH]{};
	if (!PathCombineW(pattern, folder, L"Notepad4-Settings-*.n4cfg")) return versions;
	WIN32_FIND_DATAW data{};
	HANDLE search = FindFirstFileW(pattern, &data);
	if (search != INVALID_HANDLE_VALUE) {
		do {
			if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && IsVersionName(data.cFileName)) {
				versions.emplace_back(data.cFileName);
			}
		} while (FindNextFileW(search, &data));
		FindClose(search);
	}
	std::sort(versions.rbegin(), versions.rend());
	return versions;
}

bool ListWebDAVVersions(const WebDAVSettings &cloud, std::vector<std::wstring> &versions, DWORD &status) {
	WCHAR folder[MAX_PATH]{}, scratch[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(folder, L"Recovery", true)
		|| !GetTempFileNameW(folder, L"N4L", 0, scratch)) return false;
	std::vector<unsigned char> xml;
	const bool downloaded = TransferWebDAV(cloud, scratch, nullptr, false, status, L"PROPFIND")
		&& ReadAllBytes(scratch, xml, 4 * 1024 * 1024);
	DeleteFileW(scratch);
	if (!downloaded) return false;

	WCHAR dllPath[MAX_PATH]{};
	if (!GetSystemDirectoryW(dllPath, COUNTOF(dllPath)) || !PathAppendW(dllPath, L"xmllite.dll")) return false;
	HMODULE library = LoadLibraryW(dllPath);
	if (!library) return false;
	const auto createReader = reinterpret_cast<decltype(&CreateXmlReader)>(GetProcAddress(library, "CreateXmlReader"));
	IXmlReader *reader = nullptr;
	IStream *stream = SHCreateMemStream(xml.data(), static_cast<UINT>(xml.size()));
	HRESULT result = E_FAIL;
	if (createReader && stream && SUCCEEDED(createReader(__uuidof(IXmlReader), reinterpret_cast<void **>(&reader), nullptr))
		&& SUCCEEDED(reader->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit))
		&& SUCCEEDED(reader->SetInput(stream))) {
		bool inHref = false;
		XmlNodeType node{};
		while ((result = reader->Read(&node)) == S_OK) {
			if (node == XmlNodeType_Element) {
				LPCWSTR name = nullptr;
				LPCWSTR uri = nullptr;
				inHref = SUCCEEDED(reader->GetLocalName(&name, nullptr))
					&& SUCCEEDED(reader->GetNamespaceUri(&uri, nullptr))
					&& lstrcmpW(name, L"href") == 0 && lstrcmpW(uri, L"DAV:") == 0;
			} else if (inHref && node == XmlNodeType_Text) {
				LPCWSTR text = nullptr;
				UINT size = 0;
				if (SUCCEEDED(reader->GetValue(&text, &size))) {
					const std::wstring_view href(text, size);
					const auto name = href.substr(href.find_last_of(L'/') + 1);
					if (IsVersionName(name) || name == LegacyManualWebDAV || name == LegacyAutoWebDAV) {
						versions.emplace_back(name);
					}
				}
				inHref = false;
			}
		}
	}
	if (reader) reader->Release();
	if (stream) stream->Release();
	FreeLibrary(library);
	if (result != S_FALSE) {
		versions.clear();
		return false;
	}
	std::sort(versions.rbegin(), versions.rend());
	versions.erase(std::unique(versions.begin(), versions.end()), versions.end());
	return true;
}

bool PruneWebDAVVersions(const WebDAVSettings &cloud, int limit, DWORD &status) noexcept {
	std::vector<std::wstring> versions;
	if (!ListWebDAVVersions(cloud, versions, status)) return false;
	int kept = 0;
	for (const auto &name : versions) {
		if (!IsVersionName(name)) continue;
		if (++kept <= limit) continue;
		if (!TransferWebDAV(cloud, nullptr, name.c_str(), false, status, L"DELETE")) return false;
	}
	return true;
}

void PruneLocalVersions(LPCWSTR folder, int limit) {
	const auto versions = ListLocalVersions(folder);
	for (size_t index = limit; index < versions.size(); ++index) {
		WCHAR path[MAX_PATH]{};
		if (PathCombineW(path, folder, versions[index].c_str())) DeleteFileW(path);
	}
}

bool UploadVersion(const WebDAVSettings &cloud, LPCWSTR path, LPCWSTR name, int limit, DWORD &status,
	bool *pruned = nullptr) {
	if (!TransferWebDAV(cloud, path, name, true, status)) return false;
	std::vector<std::wstring> versions;
	DWORD maintenanceStatus{};
	bool maintenanceComplete = ListWebDAVVersions(cloud, versions, maintenanceStatus);
	if (maintenanceComplete) {
		size_t retained = 0;
		for (const auto &old : versions) {
			if (IsVersionName(old) && ++retained > static_cast<size_t>(limit)) {
				maintenanceComplete = TransferWebDAV(cloud, nullptr, old.c_str(), false, maintenanceStatus, L"DELETE")
					&& maintenanceComplete;
			}
		}
	}
	if (pruned) *pruned = maintenanceComplete;
	return true;
}

bool ApplyConfigArchive(LPCWSTR path, uint32_t selected, uint32_t &applied) {
	std::vector<unsigned char> archive;
	std::vector<ConfigFileData> files;
	if (!ReadAllBytes(path, archive, MaxConfigArchiveSize) || !ParseConfigArchive(archive, files)) return false;

	WCHAR configDir[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(configDir, L"Config", true)) return false;
	struct RestoreFile {
		std::wstring path;
		std::vector<unsigned char> previous;
		bool existed;
		uint32_t index;
		const std::vector<unsigned char> *replacement;
	};
	std::vector<RestoreFile> restore;
	std::vector<SyntaxBackupFile> syntaxFiles;
	const auto addFile = [&](LPCWSTR target, uint32_t index, const std::vector<unsigned char> &replacement) {
		WritePrivateProfileStringW(nullptr, nullptr, nullptr, target);
		auto &item = restore.emplace_back(RestoreFile{target, {}, PathFileExistsW(target) != FALSE, index, &replacement});
		return !item.existed || ReadAllBytes(target, item.previous, MaxConfigFileSize);
	};
	for (const ConfigFileData &file : files) {
		if (!(selected & (1u << file.index))) continue;
		if (file.index == SyntaxConfigIndex) {
			if (!ParseSyntaxBackup(file.bytes, syntaxFiles)) return false;
			for (const auto &syntax : syntaxFiles) {
				WCHAR directory[MAX_PATH]{}, target[MAX_PATH]{};
				const std::wstring name(syntax.name.begin(), syntax.name.end());
				if (!PathCombineW(directory, configDir, SyntaxFolders[syntax.group])
					|| (!PathIsDirectoryW(directory) && SHCreateDirectoryExW(nullptr, directory, nullptr) != ERROR_SUCCESS)
					|| !PathCombineW(target, directory, name.c_str())
					|| !addFile(target, file.index, syntax.bytes)) return false;
			}
			continue;
		}
		WCHAR target[MAX_PATH]{};
		if (!PathCombineW(target, configDir, ConfigFileNames[file.index]) || !addFile(target, file.index, file.bytes)) return false;
	}
	if (restore.empty()) return false;
	applied = 0;
	for (size_t index = 0; index < restore.size(); ++index) {
		const auto &item = restore[index];
		if (!WriteAllBytesAtomic(item.path.c_str(), *item.replacement)) {
			while (index) {
				const auto &previous = restore[--index];
				if (previous.existed) WriteAllBytesAtomic(previous.path.c_str(), previous.previous);
				else DeleteFileW(previous.path.c_str());
				WritePrivateProfileStringW(nullptr, nullptr, nullptr, previous.path.c_str());
			}
			applied = 0;
			return false;
		}
		WritePrivateProfileStringW(nullptr, nullptr, nullptr, item.path.c_str());
		applied |= 1u << item.index;
	}
	return true;
}

struct ConfigManagerContext {
	const WebDAVSettings &cloud;
	bool &cloudEnabled;
	bool &backupOnExit;
	PersonalStorage_ApplySettings applySettings;
	std::vector<std::wstring> versions;
	int limit = ReadBackupLimit();
};

bool IsCloudHistory(HWND dialog) noexcept {
	return IsDlgButtonChecked(dialog, IDC_CONFIG_SOURCE_CLOUD) == BST_CHECKED;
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
	if (!IsVersionName(name)) {
		return name == LegacyManualWebDAV
			? LocalText(L"Previous manual backup", L"旧版手动备份")
			: LocalText(L"Previous automatic backup", L"旧版自动备份");
	}
	const auto *stamp = name.c_str() + BackupPrefix.size();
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

void RefreshVersionHistory(HWND dialog, ConfigManagerContext &context) {
	const bool cloud = IsCloudHistory(dialog);
	SetDlgItemTextW(dialog, IDC_CONFIG_CREATE_VERSION, cloud
		? LocalText(L"Back Up to WebDAV", L"备份到 WebDAV")
		: LocalText(L"Back Up to Local", L"备份到本地"));
	const bool configured = *context.cloud.url != 0;
	const bool canUseCloud = cloud && configured && (!*context.cloud.user || HasSavedPassword(context.cloud));
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_CREATE_VERSION), !cloud || canUseCloud);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_REFRESH), !cloud || canUseCloud);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_RESTORE_VERSION), FALSE);
	EnableWindow(GetDlgItem(dialog, IDC_CONFIG_DELETE_VERSION), FALSE);
	const HWND list = GetDlgItem(dialog, IDC_CONFIG_VERSIONS);
	ListBox_ResetContent(list);
	context.versions.clear();
	WCHAR message[160]{};
	if (cloud) {
		if (!configured) {
			lstrcpyW(message, LocalText(L"Set up the WebDAV connection first.", L"请先配置 WebDAV 连接。"));
		} else if (!canUseCloud) {
			lstrcpyW(message, LocalText(L"Save a password under Connection first.", L"请先在「连接设置」保存密码。"));
		} else {
			SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, LocalText(L"Loading WebDAV history…", L"正在读取 WebDAV 版本…"));
			UpdateWindow(GetDlgItem(dialog, IDC_CONFIG_HISTORY_STATUS));
			DWORD status = 0;
			if (!ListWebDAVVersions(context.cloud, context.versions, status)) {
				swprintf_s(message, LocalText(L"Could not load WebDAV history (HTTP %lu).", L"无法加载 WebDAV 历史记录（HTTP %lu）。"), status);
			}
		}
	} else {
		WCHAR folder[MAX_PATH]{}, legacy[MAX_PATH]{};
		if (PersonalStorage_GetDataFolder(folder, BackupFolder, false)) {
			context.versions = ListLocalVersions(folder);
			if (context.versions.empty() && PathCombineW(legacy, folder, LatestLocalBackup) && PathFileExistsW(legacy)) {
				context.versions.emplace_back(LatestLocalBackup);
			}
		}
	}
	for (const auto &name : context.versions) {
		const auto label = VersionLabel(name);
		ListBox_AddString(list, label.c_str());
	}
	if (context.versions.empty()) {
		if (!*message) lstrcpyW(message, cloud ? LocalText(L"No WebDAV backups.", L"暂无 WebDAV 备份。")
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

uint32_t ArchiveFileCount(LPCWSTR path) noexcept {
	HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return 0;
	unsigned char header[12]{};
	DWORD read = 0;
	const BOOL ok = ReadFile(file, header, sizeof(header), &read, nullptr);
	CloseHandle(file);
	if (!ok || read < sizeof(header) || std::memcmp(header, ConfigArchiveMagic, sizeof(ConfigArchiveMagic)) != 0) return 0;
	return static_cast<uint32_t>(header[8]) | (static_cast<uint32_t>(header[9]) << 8)
		| (static_cast<uint32_t>(header[10]) << 16) | (static_cast<uint32_t>(header[11]) << 24);
}

void ShowVersionDetails(HWND dialog, ConfigManagerContext &context, int index) {
	if (index < 0 || static_cast<size_t>(index) >= context.versions.size()) return;
	WCHAR label[256]{};
	SendDlgItemMessageW(dialog, IDC_CONFIG_VERSIONS, LB_GETTEXT, index, reinterpret_cast<LPARAM>(label));
	WCHAR status[320]{};
	if (!IsCloudHistory(dialog)) {
		WCHAR folder[MAX_PATH]{}, path[MAX_PATH]{};
		WIN32_FILE_ATTRIBUTE_DATA data{};
		if (PersonalStorage_GetDataFolder(folder, BackupFolder, false)
			&& PathCombineW(path, folder, context.versions[static_cast<size_t>(index)].c_str())
			&& GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
			const ULONGLONG bytes = (static_cast<ULONGLONG>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
			if (bytes >= 1024 * 1024) {
				swprintf_s(status, L"%s · %.1f MB", label, static_cast<double>(bytes) / (1024.0 * 1024.0));
			} else {
				swprintf_s(status, L"%s · %.0f KB", label, static_cast<double>(bytes) / 1024.0);
			}
			const uint32_t files = ArchiveFileCount(path);
			if (files) {
				WCHAR suffix[64]{};
				swprintf_s(suffix, LocalText(L" · %u files", L" · %u 个文件"), files);
				lstrcatW(status, suffix);
			}
		}
	}
	SetDlgItemTextW(dialog, IDC_CONFIG_HISTORY_STATUS, *status ? status : label);
}

void DeleteSelectedVersion(HWND dialog, ConfigManagerContext &context) {
	const HWND list = GetDlgItem(dialog, IDC_CONFIG_VERSIONS);
	const int index = ListBox_GetCurSel(list);
	if (index < 0 || static_cast<size_t>(index) >= context.versions.size()) return;
	const std::wstring name = context.versions[static_cast<size_t>(index)];
	WCHAR prompt[512]{};
	swprintf_s(prompt, LocalText(L"Delete the selected backup version?\n\n%s",
		L"确定删除选中的备份版本？\n\n%s"), name.c_str());
	if (ShowCenteredMessageBox(dialog, prompt, LocalText(L"Delete Backup", L"删除备份"),
		MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
	const bool cloud = IsCloudHistory(dialog);
	DWORD status = 0;
	bool deleted = false;
	if (cloud) {
		deleted = TransferWebDAV(context.cloud, nullptr, name.c_str(), false, status, L"DELETE");
	} else {
		WCHAR folder[MAX_PATH]{}, path[MAX_PATH]{};
		deleted = PersonalStorage_GetDataFolder(folder, BackupFolder, false)
			&& PathCombineW(path, folder, name.c_str()) && DeleteFileW(path);
	}
	if (!deleted) {
		WCHAR message[256]{};
		swprintf_s(message, cloud ? LocalText(L"Could not delete the WebDAV version (HTTP %lu).",
			L"无法删除 WebDAV 版本（HTTP %lu）。") : LocalText(L"Could not delete the local backup.",
			L"无法删除本地备份。"), status);
		ShowCenteredMessageBox(dialog, message, LocalText(L"Delete Backup", L"删除备份"), MB_OK | MB_ICONERROR);
		return;
	}
	RefreshVersionHistory(dialog, context);
}

void SaveBackupLimit(HWND dialog, ConfigManagerContext &context) noexcept {
	BOOL valid = FALSE;
	const UINT value = GetDlgItemInt(dialog, IDC_CONFIG_BACKUP_LIMIT, &valid, FALSE);
	if (valid) {
		const int limit = static_cast<int>(std::clamp(value, 1u, static_cast<UINT>(MaximumBackupLimit)));
		if (context.limit != limit) {
			context.limit = limit;
			IniSetInt(BackupINISection, L"VersionLimit", limit);
		}
	}
	SetDlgItemInt(dialog, IDC_CONFIG_BACKUP_LIMIT, context.limit, FALSE);
}

bool PickBackupFile(HWND dialog, LPWSTR path, bool exporting) {
	WCHAR folder[MAX_PATH]{};
	PersonalStorage_GetDataFolder(folder, L"Exports", true);
	if (exporting) lstrcpyW(path, LegacyManualWebDAV);
	OPENFILENAMEW picker{sizeof(picker)};
	picker.hwndOwner = dialog;
	picker.lpstrFile = path;
	picker.nMaxFile = MAX_PATH;
	picker.lpstrInitialDir = folder;
	picker.lpstrFilter = LocalText(L"Notepad4 settings (*.n4cfg)\0*.n4cfg\0\0",
		L"Notepad4 设置 (*.n4cfg)\0*.n4cfg\0\0");
	picker.lpstrDefExt = L"n4cfg";
	picker.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | (exporting ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
	// Keep the system Explorer file dialog on the user's system theme. The
	// dark dialog hook is for personal Win32 dialogs, not the shell picker.
	const BOOL result = exporting ? GetSaveFileNameW(&picker) : GetOpenFileNameW(&picker);
	return result != FALSE;
}

uint32_t SelectedRestoreFiles(HWND dialog) noexcept {
	uint32_t selected = 0;
	for (const auto &module : ConfigRestoreModules) {
		if (IsDlgButtonChecked(dialog, module.control) == BST_CHECKED) selected |= module.files;
	}
	return selected;
}

void RestoreFromDialog(HWND dialog, ConfigManagerContext &context, bool fromFile) {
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
		version = context.versions[index];
		if (!remote) {
			WCHAR folder[MAX_PATH]{};
			if (!PersonalStorage_GetDataFolder(folder, BackupFolder, false)
				|| !PathCombineW(path, folder, version.c_str())) return;
		}
	}

	if (ShowCenteredMessageBox(dialog, LocalText(
		L"Replace the selected settings with this backup? Some startup options take effect next time. Open documents stay open.",
		L"用此备份覆盖所选设置？部分启动选项下次打开时生效，已打开的文档会保留。"),
		title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;

	DWORD status = 0;
	if (remote) {
		WCHAR folder[MAX_PATH]{};
		if (!PersonalStorage_GetDataFolder(folder, L"Recovery", true)
			|| !GetTempFileNameW(folder, L"N4R", 0, path)) return;
		if (!TransferWebDAV(context.cloud, path, version.c_str(), false, status)) {
			DeleteFileW(path);
			WCHAR message[100]{};
			swprintf_s(message, LocalText(L"WebDAV download failed (HTTP %lu).", L"WebDAV 下载失败（HTTP %lu）。"), status);
			ShowCenteredMessageBox(dialog, message, title, MB_OK | MB_ICONERROR);
			return;
		}
	}

	uint32_t applied = 0;
	const bool success = ApplyConfigArchive(path, selected, applied);
	if (remote) DeleteFileW(path);
	if (!success) {
		ShowCenteredMessageBox(dialog, LocalText(L"Could not restore the selected settings. Check the archive and access to the configuration folder.",
			L"无法恢复所选设置。请检查归档和配置目录的访问权限。"), title, MB_OK | MB_ICONERROR);
		return;
	}

	const bool editor = (applied & EditorConfigFile) != 0;
	const bool themes = (applied & ~(EditorConfigFile | MatepathConfigFile)) != 0;
	if (editor || themes) context.applySettings(GetParent(dialog), editor, themes);
	ApplyWebDAVDialogTheme(dialog);
	context.limit = ReadBackupLimit();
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

bool WriteLocalVersion(const std::vector<unsigned char> &archive, LPCWSTR name, int limit, LPWSTR path) {
	WCHAR folder[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(folder, BackupFolder, true)
		|| !PathCombineW(path, folder, name) || !WriteAllBytesAtomic(path, archive)) return false;
	PruneLocalVersions(folder, limit);
	return true;
}

void BackUpFromDialog(HWND dialog, ConfigManagerContext &context) {
	SaveBackupLimit(dialog, context);
	const LPCWSTR title = LocalText(L"Back Up Settings", L"备份设置");
	const auto name = NewVersionName(false);
	WCHAR path[MAX_PATH]{};
	const bool cloud = IsCloudHistory(dialog);
	std::vector<unsigned char> archive;
	if (name.empty() || !BuildConfigArchive(archive, AllConfigFiles)) {
		ShowCenteredMessageBox(dialog, LocalText(L"Could not prepare the settings archive.", L"无法生成设置归档。"),
			title, MB_OK | MB_ICONERROR);
	} else if (cloud) {
		WCHAR folder[MAX_PATH]{};
		if (!PersonalStorage_GetDataFolder(folder, L"Recovery", true) || !GetTempFileNameW(folder, L"N4U", 0, path)) return;
		DWORD status = 0;
		bool pruned = false;
		const bool uploaded = WriteAllBytesAtomic(path, archive)
			&& UploadVersion(context.cloud, path, name.c_str(), context.limit, status, &pruned);
		DeleteFileW(path);
		if (!uploaded) {
			WCHAR message[256]{};
			if (status == HTTP_STATUS_NOT_FOUND || status == HTTP_STATUS_FORBIDDEN) {
				swprintf_s(message, LocalText(
					L"WebDAV upload failed (HTTP %lu). The server did not allow creating the backup folder; check the account permissions.",
					L"WebDAV 上传失败（HTTP %lu）。服务器不允许创建备份文件夹，请检查账号权限。"), status);
			} else {
				swprintf_s(message, LocalText(L"WebDAV upload failed (HTTP %lu).", L"WebDAV 上传失败（HTTP %lu）。"), status);
			}
			ShowCenteredMessageBox(dialog, message, title, MB_OK | MB_ICONERROR);
		} else {
			ShowCenteredMessageBox(dialog, pruned ? LocalText(L"WebDAV backup saved.", L"WebDAV 备份已保存。")
				: LocalText(L"Backup saved. Older WebDAV versions could not all be removed.", L"WebDAV 备份已保存，但部分旧版本未能清理。"),
				title, MB_OK | (pruned ? MB_ICONINFORMATION : MB_ICONWARNING));
		}
	} else {
		const bool saved = WriteLocalVersion(archive, name.c_str(), context.limit, path);
		ShowCenteredMessageBox(dialog, saved ? LocalText(L"Local backup saved.", L"本地备份已保存。")
			: LocalText(L"Could not create the local backup.", L"无法创建本地备份。"),
			title, MB_OK | (saved ? MB_ICONINFORMATION : MB_ICONERROR));
	}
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
		ApplyWebDAVDialogTheme(dialog);
		CenterDlgInParent(dialog);
		return TRUE;
	}
	if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT
		|| message == WM_CTLCOLORLISTBOX || message == WM_CTLCOLORBTN) {
		return PersonalTheme_ControlColor(message, reinterpret_cast<HDC>(wParam));
	}
	if (message == WM_NOTIFY) {
		const LRESULT draw = PersonalTheme_DrawButton(reinterpret_cast<const NMHDR *>(lParam));
		if (draw != -1) {
			SetWindowLongPtrW(dialog, DWLP_MSGRESULT, draw);
			return TRUE;
		}
	}
	if (message == WM_CONTEXTMENU && reinterpret_cast<HWND>(wParam) == GetDlgItem(dialog, IDC_CONFIG_VERSIONS)) {
		auto &context = *reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
		HMENU menu = CreatePopupMenu();
		if (!menu) return TRUE;
		WCHAR label[128]{};
		swprintf_s(label, LocalText(L"Keep only the newest %d versions", L"只保留最近 %d 个版本"),
			context.limit);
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
				DWORD status = 0;
				if (!PruneWebDAVVersions(context.cloud, context.limit, status)) {
					WCHAR statusText[256]{};
					swprintf_s(statusText, LocalText(L"Could not clean up WebDAV versions (HTTP %lu).",
						L"无法清理 WebDAV 版本（HTTP %lu）。"), status);
					ShowCenteredMessageBox(dialog, statusText, LocalText(L"Clean Up Backups", L"清理备份"), MB_OK | MB_ICONERROR);
					return TRUE;
				}
			} else {
				WCHAR folder[MAX_PATH]{};
				if (PersonalStorage_GetDataFolder(folder, BackupFolder, false)) PruneLocalVersions(folder, context.limit);
			}
			RefreshVersionHistory(dialog, context);
		}
		return TRUE;
	}
	if (message != WM_COMMAND) return FALSE;
	auto &context = *reinterpret_cast<ConfigManagerContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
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
			EnableWindow(GetDlgItem(dialog, IDC_CONFIG_RESTORE_VERSION), index >= 0);
			EnableWindow(GetDlgItem(dialog, IDC_CONFIG_DELETE_VERSION), index >= 0);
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
			const bool ok = ExportConfigArchive(path, AllConfigFiles);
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

bool PersonalStorage_GetDataFolder(LPWSTR path, LPCWSTR subfolder, bool create) noexcept {
	if (!path) return false;
	PWSTR documents = nullptr;
	if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &documents))) return false;
	const bool valid = PathCombineW(path, documents, L"Notepad4-TxtSyntax") != nullptr
		&& (!subfolder || !*subfolder || PathAppendW(path, subfolder));
	CoTaskMemFree(documents);
	if (!valid) return false;
	return !create || SHCreateDirectoryExW(nullptr, path, nullptr) == ERROR_SUCCESS || PathIsDirectoryW(path);
}

void PersonalStorage_BackupOnExit(const WebDAVSettings *cloud) noexcept {
	WCHAR folder[MAX_PATH]{}, latest[MAX_PATH]{}, receipt[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(folder, BackupFolder, true)
		|| !PathCombineW(receipt, folder, L"Cloud.receipt")) return;
	HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\Notepad4-TxtSyntax-SettingsBackup");
	if (!mutex) return;
	const DWORD wait = WaitForSingleObject(mutex, 30000);
	if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) {
		std::vector<unsigned char> current, previous;
		if (BuildConfigArchive(current, AllConfigFiles)) {
			const auto versions = ListLocalVersions(folder);
			const auto latestAuto = std::find_if(versions.begin(), versions.end(), [](const std::wstring &name) {
				return name[BackupPrefix.size() + 20] == L'A';
			});
			const bool unchanged = latestAuto != versions.end() && PathCombineW(latest, folder, latestAuto->c_str())
				&& ReadAllBytes(latest, previous, MaxConfigArchiveSize) && current == previous;
			const auto name = unchanged ? *latestAuto : NewVersionName(true);
			const int limit = ReadBackupLimit();
			if (!name.empty() && (unchanged || WriteLocalVersion(current, name.c_str(), limit, latest)) && cloud) {
				// A receipt is valid only for these bytes and this account and endpoint.
				std::vector<unsigned char> stamp = current;
				for (LPCWSTR field : {cloud->url, cloud->user, name.c_str()}) {
					const auto *start = reinterpret_cast<const unsigned char *>(field);
					stamp.insert(stamp.end(), start, start + (wcslen(field) + 1) * sizeof(WCHAR));
				}
				std::vector<unsigned char> confirmed;
				DWORD status = 0;
				if ((!ReadAllBytes(receipt, confirmed, MaxConfigArchiveSize + 4096) || confirmed != stamp)
					&& UploadVersion(*cloud, latest, name.c_str(), limit, status)) {
					WriteAllBytesAtomic(receipt, stamp);
				}
			}
		}
		ReleaseMutex(mutex);
	}
	CloseHandle(mutex);
}

void PersonalStorage_ShowConfigManager(HINSTANCE instance, HWND parent, const WebDAVSettings &cloud,
	bool &cloudEnabled, bool &backupOnExit, PersonalStorage_ApplySettings applySettings) noexcept {
	ConfigManagerContext context{cloud, cloudEnabled, backupOnExit, applySettings};
	ThemedDialogBoxParam(instance, MAKEINTRESOURCEW(IDD_CONFIG_MANAGER), parent, ConfigManagerDialogProc, reinterpret_cast<LPARAM>(&context));
}

bool PersonalStorage_ResetSettings() noexcept {
	WCHAR module[MAX_PATH]{}, folder[MAX_PATH]{}, pending[MAX_PATH]{};
	if (!GetModuleFileNameW(nullptr, module, MAX_PATH) || !PathRemoveFileSpecW(module)
		|| !PersonalStorage_GetDataFolder(folder, L"Config", true)
		|| !PathCombineW(pending, folder, L"PendingImport.n4cfg")) return false;
	std::vector<unsigned char> entries;
	uint32_t count = 0;
	for (uint32_t i = 0; i < SyntaxConfigIndex; ++i) {
		std::vector<unsigned char> bytes;
		WCHAR source[MAX_PATH]{};
		const std::wstring name = std::wstring(ConfigFileNames[i]) + L"-default";
		if (!PathCombineW(source, module, name.c_str())) return false;
		if (!ReadAllBytes(source, bytes, MaxConfigFileSize)) {
			// The editor config is mandatory; theme/matepath defaults are
			// optional so a partial package can still reset the core settings.
			if (i == 0) return false;
			continue;
		}
		PutU32(entries, i);
		PutU32(entries, static_cast<uint32_t>(bytes.size()));
		PutU32(entries, ConfigChecksum(bytes));
		entries.insert(entries.end(), bytes.begin(), bytes.end());
		++count;
	}
	std::vector<unsigned char> archive(std::begin(ConfigArchiveMagic), std::end(ConfigArchiveMagic));
	PutU32(archive, count);
	archive.insert(archive.end(), entries.begin(), entries.end());
	WCHAR iniPath[MAX_PATH]{};
	if (!PathCombineW(iniPath, folder, L"Notepad4.ini") || !PersonalSettings_Reset(iniPath)) return false;
	return WriteAllBytesAtomic(pending, archive);
}

void PersonalStorage_ApplyPendingImport() noexcept {
	WCHAR configDir[MAX_PATH]{}, pending[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(configDir, L"Config", true)
		|| !PathCombineW(pending, configDir, L"PendingImport.n4cfg") || !PathFileExistsW(pending)) return;
	uint32_t applied = 0;
	if (ApplyConfigArchive(pending, AllConfigFiles, applied)) DeleteFileW(pending);
}

bool PersonalStorage_ConfigureWebDAV(HINSTANCE instance, HWND parent, WebDAVSettings &settings) noexcept {
	return ThemedDialogBoxParam(instance, MAKEINTRESOURCEW(IDD_WEBDAV_SETTINGS), parent,
		WebDAVDialogProc, reinterpret_cast<LPARAM>(&settings)) == IDOK;
}
