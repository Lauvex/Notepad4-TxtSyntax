#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// 纯数据层：.n4cfg 配置归档编解码、原子写入与本地版本管理。

constexpr int ConfigArchive_MaximumBackupLimit = 100;
constexpr LPCWSTR ConfigArchive_BackupFolder = L"Backups\\Settings";
constexpr LPCWSTR ConfigArchive_LatestLocalBackup = L"Latest.n4cfg";
constexpr LPCWSTR ConfigArchive_BackupPrefix = L"Notepad4-Settings-";
constexpr LPCWSTR ConfigArchive_LegacyManualWebDAV = L"Notepad4-Settings.n4cfg";
constexpr LPCWSTR ConfigArchive_LegacyAutoWebDAV = L"Notepad4-AutoSettings.n4cfg";
constexpr LPCWSTR ConfigArchive_BackupINISection = L"Settings Backup";
// 归档索引保持稳定以兼容既有 .n4cfg 文件：SyntaxConfigs 为 20，Personal.ini 为 21。
constexpr uint32_t ConfigArchive_EditorFile = 1u << 0;
constexpr uint32_t ConfigArchive_MatepathFile = 1u << 6;
constexpr uint32_t ConfigArchive_SyntaxFile = 1u << 20;
constexpr uint32_t ConfigArchive_PersonalFile = 1u << 21;
constexpr uint32_t ConfigArchive_AllFiles = (1u << 22) - 1u;

bool ConfigArchive_ReadAllBytes(LPCWSTR path, std::vector<unsigned char> &bytes, size_t maximum);
bool ConfigArchive_WriteAllBytesAtomic(LPCWSTR path, const std::vector<unsigned char> &bytes);
bool ConfigArchive_Build(std::vector<unsigned char> &archive, uint32_t selected);
bool ConfigArchive_Export(LPCWSTR path, uint32_t selected);
bool ConfigArchive_Apply(LPCWSTR path, uint32_t selected, uint32_t &applied);
uint32_t ConfigArchive_FileCount(LPCWSTR path) noexcept;

int ConfigArchive_ReadBackupLimit() noexcept;
void ConfigArchive_SaveBackupLimit(int limit) noexcept;
bool ConfigArchive_IsVersionName(std::wstring_view name) noexcept;
std::wstring ConfigArchive_NewVersionName(bool automatic);
std::vector<std::wstring> ConfigArchive_ListLocalVersions(LPCWSTR folder);
void ConfigArchive_PruneLocalVersions(LPCWSTR folder, int limit);
bool ConfigArchive_WriteLocalVersion(const std::vector<unsigned char> &archive, LPCWSTR name, int limit, LPWSTR path);
