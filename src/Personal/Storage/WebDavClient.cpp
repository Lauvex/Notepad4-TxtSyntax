// 无 UI 的线程安全 WebDAV 客户端与 Windows 凭据管理层。
#include <windows.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <wincred.h>
#include <xmllite.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>
#include "config.h"
#include "Personal/Storage/WebDavClient.h"
#include "Personal/Storage/ConfigArchive.h"

namespace {
bool TransferWebDAVRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, LPCWSTR localPath, LPCWSTR remoteKey,
	bool upload, DWORD &statusCode, LPCWSTR method = nullptr, LPCWSTR passwordOverride = nullptr);
bool TransferWebDAV(const WebDAVSettings &settings, LPCWSTR localPath, LPCWSTR remoteKey,
	bool upload, DWORD &statusCode, LPCWSTR method = nullptr, LPCWSTR passwordOverride = nullptr);
bool ProbeWriteRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, DWORD &statusCode, LPCWSTR passwordOverride = nullptr);
bool EnsureFolderRaw(const WebDAVSettings &settings, LPCWSTR rootUrl, DWORD &statusCode, LPCWSTR passwordOverride = nullptr);
std::wstring ResolveWebDAVRoot(const WebDAVSettings &settings, LPCWSTR passwordOverride = nullptr);
std::wstring BaseWebDAVURL(LPCWSTR url);
std::wstring ChildWebDAVURL(LPCWSTR url);
void ResetWebDAVRootCache() noexcept;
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
std::mutex webdavCacheMutex;
std::atomic<bool> g_fastTimeout{false};

void ApplyWebDAVTimeouts(HINTERNET session) noexcept {
	if (g_fastTimeout.load(std::memory_order_relaxed)) {
		WinHttpSetTimeouts(session, 3000, 3000, 5000, 5000);
	} else {
		WinHttpSetTimeouts(session, 10000, 10000, 20000, 20000);
	}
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
	ApplyWebDAVTimeouts(session);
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
	std::lock_guard lock(webdavCacheMutex);
	webdavCachedBase.clear();
	webdavCachedRoot.clear();
}

std::wstring ResolveWebDAVRoot(const WebDAVSettings &settings, LPCWSTR passwordOverride) {
	const std::wstring base = BaseWebDAVURL(settings.url);
	if (base.empty()) return base;
	{
		std::lock_guard lock(webdavCacheMutex);
		if (!webdavCachedRoot.empty() && webdavCachedBase == base) return webdavCachedRoot;
	}
	const std::wstring child = ChildWebDAVURL(base.c_str());
	DWORD status = 0;
	if (!child.empty()) {
		EnsureFolderRaw(settings, child.c_str(), status, passwordOverride);
		if (ProbeWriteRaw(settings, child.c_str(), status, passwordOverride)) {
			std::lock_guard lock(webdavCacheMutex);
		webdavCachedBase = base;
			webdavCachedRoot = child;
			return webdavCachedRoot;
		}
	}
	if (ProbeWriteRaw(settings, base.c_str(), status, passwordOverride)) {
		std::lock_guard lock(webdavCacheMutex);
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
	ApplyWebDAVTimeouts(session);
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

constexpr LPCWSTR LegacyManualWebDAV = ConfigArchive_LegacyManualWebDAV;
constexpr LPCWSTR LegacyAutoWebDAV = ConfigArchive_LegacyAutoWebDAV;
bool IsVersionName(std::wstring_view name) noexcept { return ConfigArchive_IsVersionName(name); }
bool ReadAllBytes(LPCWSTR path, std::vector<unsigned char> &bytes, size_t maximum) { return ConfigArchive_ReadAllBytes(path, bytes, maximum); }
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
	if (!GetSystemDirectoryW(dllPath, static_cast<UINT>(std::size(dllPath))) || !PathAppendW(dllPath, L"xmllite.dll")) return false;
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

} // namespace

bool WebDav_HasSavedPassword(const WebDAVSettings &settings) { return HasSavedPassword(settings); }
bool WebDav_WritePassword(const WebDAVSettings &settings, LPCWSTR password) { return WritePassword(settings, password); }
void WebDav_DeletePassword(LPCWSTR url) noexcept { DeletePassword(url); }
void WebDav_ResetRootCache() noexcept { ResetWebDAVRootCache(); }
void WebDav_SetFastTimeout(bool fast) noexcept { g_fastTimeout.store(fast, std::memory_order_relaxed); }
void WebDav_Probe(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride) {
	ProbeWebDAV(settings, statusCode, passwordOverride);
}
bool WebDav_ProbeWrite(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride) {
	return ProbeWrite(settings, statusCode, passwordOverride);
}
bool WebDav_Transfer(const WebDAVSettings &settings, LPCWSTR localPath, LPCWSTR remoteKey,
	bool upload, DWORD &statusCode, LPCWSTR method, LPCWSTR passwordOverride) {
	return TransferWebDAV(settings, localPath, remoteKey, upload, statusCode, method, passwordOverride);
}
bool WebDav_ListVersions(const WebDAVSettings &cloud, std::vector<std::wstring> &versions, DWORD &status) {
	return ListWebDAVVersions(cloud, versions, status);
}
bool WebDav_PruneVersions(const WebDAVSettings &cloud, int limit, DWORD &status) noexcept {
	return PruneWebDAVVersions(cloud, limit, status);
}
bool WebDav_UploadVersion(const WebDAVSettings &cloud, LPCWSTR path, LPCWSTR name, int limit,
	DWORD &status, bool *pruned) {
	return UploadVersion(cloud, path, name, limit, status, pruned);
}
