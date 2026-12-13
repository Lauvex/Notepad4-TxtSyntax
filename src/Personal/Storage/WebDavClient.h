#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "Personal/Storage/PersonalStorage.h"

// 无 UI 的线程安全 WebDAV 客户端与 Windows 凭据管理层。
// 所有函数均可在后台工作线程中调用。

bool WebDav_HasSavedPassword(const WebDAVSettings &settings);
bool WebDav_WritePassword(const WebDAVSettings &settings, LPCWSTR password);
void WebDav_DeletePassword(LPCWSTR url) noexcept;
void WebDav_ResetRootCache() noexcept;
void WebDav_SetFastTimeout(bool fast) noexcept;

void WebDav_Probe(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride = nullptr);
bool WebDav_ProbeWrite(const WebDAVSettings &settings, DWORD &statusCode, LPCWSTR passwordOverride = nullptr);
bool WebDav_Transfer(const WebDAVSettings &settings, LPCWSTR localPath, LPCWSTR remoteKey,
	bool upload, DWORD &statusCode, LPCWSTR method = nullptr, LPCWSTR passwordOverride = nullptr);
bool WebDav_ListVersions(const WebDAVSettings &cloud, std::vector<std::wstring> &versions, DWORD &status);
bool WebDav_PruneVersions(const WebDAVSettings &cloud, int limit, DWORD &status) noexcept;
bool WebDav_UploadVersion(const WebDAVSettings &cloud, LPCWSTR path, LPCWSTR name, int limit,
	DWORD &status, bool *pruned = nullptr);
