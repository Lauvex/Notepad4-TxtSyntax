// 纯数据层：.n4cfg 配置归档编解码、原子写入与本地版本管理。
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"
#include "Personal/Storage/PersonalStorage.h"
#include "Personal/Storage/ConfigArchive.h"
#include "Personal/Storage/WebDavClient.h"
#include "Personal/Settings/PersonalSettings.h"
#include "resource.h"

namespace {
constexpr std::wstring_view BackupPrefix = ConfigArchive_BackupPrefix;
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

constexpr auto BackupSuffix = std::wstring_view(L".n4cfg");
constexpr int DefaultBackupLimit = 10;
constexpr int MaximumBackupLimit = ConfigArchive_MaximumBackupLimit;
constexpr LPCWSTR BackupFolder = ConfigArchive_BackupFolder;
constexpr LPCWSTR BackupINISection = ConfigArchive_BackupINISection;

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

void PruneLocalVersions(LPCWSTR folder, int limit) {
	const auto versions = ListLocalVersions(folder);
	for (size_t index = limit; index < versions.size(); ++index) {
		WCHAR path[MAX_PATH]{};
		if (PathCombineW(path, folder, versions[index].c_str())) DeleteFileW(path);
	}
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

bool WriteLocalVersion(const std::vector<unsigned char> &archive, LPCWSTR name, int limit, LPWSTR path) {
	WCHAR folder[MAX_PATH]{};
	if (!PersonalStorage_GetDataFolder(folder, BackupFolder, true)
		|| !PathCombineW(path, folder, name) || !WriteAllBytesAtomic(path, archive)) return false;
	PruneLocalVersions(folder, limit);
	return true;
}
} // namespace

bool ConfigArchive_ReadAllBytes(LPCWSTR path, std::vector<unsigned char> &bytes, size_t maximum) {
	return ReadAllBytes(path, bytes, maximum);
}
bool ConfigArchive_WriteAllBytesAtomic(LPCWSTR path, const std::vector<unsigned char> &bytes) {
	return WriteAllBytesAtomic(path, bytes);
}
bool ConfigArchive_Build(std::vector<unsigned char> &archive, uint32_t selected) {
	return BuildConfigArchive(archive, selected);
}
bool ConfigArchive_Export(LPCWSTR path, uint32_t selected) {
	return ExportConfigArchive(path, selected);
}
bool ConfigArchive_Apply(LPCWSTR path, uint32_t selected, uint32_t &applied) {
	return ApplyConfigArchive(path, selected, applied);
}
uint32_t ConfigArchive_FileCount(LPCWSTR path) noexcept {
	return ArchiveFileCount(path);
}
int ConfigArchive_ReadBackupLimit() noexcept { return ReadBackupLimit(); }
void ConfigArchive_SaveBackupLimit(int limit) noexcept {
	IniSetInt(BackupINISection, L"VersionLimit", std::clamp(limit, 1, MaximumBackupLimit));
}
bool ConfigArchive_IsVersionName(std::wstring_view name) noexcept { return IsVersionName(name); }
std::wstring ConfigArchive_NewVersionName(bool automatic) { return NewVersionName(automatic); }
std::vector<std::wstring> ConfigArchive_ListLocalVersions(LPCWSTR folder) { return ListLocalVersions(folder); }
void ConfigArchive_PruneLocalVersions(LPCWSTR folder, int limit) { PruneLocalVersions(folder, limit); }
bool ConfigArchive_WriteLocalVersion(const std::vector<unsigned char> &archive, LPCWSTR name, int limit, LPWSTR path) {
	return WriteLocalVersion(archive, name, limit, path);
}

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
				std::vector<unsigned char> stamp = current;
				for (LPCWSTR field : {cloud->url, cloud->user, name.c_str()}) {
					const auto *start = reinterpret_cast<const unsigned char *>(field);
					stamp.insert(stamp.end(), start, start + (wcslen(field) + 1) * sizeof(WCHAR));
				}
				std::vector<unsigned char> confirmed;
				DWORD status = 0;
				struct FastTimeoutGuard {
					FastTimeoutGuard() noexcept { WebDav_SetFastTimeout(true); }
					~FastTimeoutGuard() noexcept { WebDav_SetFastTimeout(false); }
				} fastTimeout;
				if ((!ReadAllBytes(receipt, confirmed, MaxConfigArchiveSize + 4096) || confirmed != stamp)
					&& WebDav_UploadVersion(*cloud, latest, name.c_str(), limit, status)) {
					WriteAllBytesAtomic(receipt, stamp);
				}
			}
		}
		ReleaseMutex(mutex);
	}
	CloseHandle(mutex);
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
