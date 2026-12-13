#include "PersonalSettings.h"

#include <shlwapi.h>
#include <cstddef>
#include <cwchar>

namespace {

constexpr LPCWSTR PersonalSection = L"Personal";
constexpr LPCWSTR LegacySection = L"Settings";
constexpr LPCWSTR LegacyFlagsSection = L"Settings2";
constexpr LPCWSTR VersionKey = L"Version";
constexpr LPCWSTR VersionValue = L"2";
constexpr UINT CurrentVersion = 2;

enum class Kind { Bool, Int, String };

struct Entry {
	LPCWSTR key;
	Kind kind;
	size_t offset;
	bool boolDefault;
	LPCWSTR stringDefault;
	int capacity;
	int intDefault = 0;
};

constexpr Entry entries[] = {
	{L"PersonalTabs", Kind::Bool, offsetof(PersonalSettingsValues, tabs), true, nullptr, 0},
	{L"PersonalSearch", Kind::Bool, offsetof(PersonalSettingsValues, search), true, nullptr, 0},
	{L"PersonalMenuLayout", Kind::Bool, offsetof(PersonalSettingsValues, menuLayout), true, nullptr, 0},
	{L"BackupSettingsOnExit", Kind::Bool, offsetof(PersonalSettingsValues, backupOnExit), true, nullptr, 0},
	{L"PersonalWebDAV", Kind::Bool, offsetof(PersonalSettingsValues, webdavEnabled), true, nullptr, 0},
	{L"WebDAVURL", Kind::String,
		offsetof(PersonalSettingsValues, webdav) + offsetof(WebDAVSettings, url), false, L"", 1024},
	{L"WebDAVUser", Kind::String,
		offsetof(PersonalSettingsValues, webdav) + offsetof(WebDAVSettings, user), false, L"", 128},
	{L"WebDAVProxy", Kind::String,
		offsetof(PersonalSettingsValues, webdav) + offsetof(WebDAVSettings, proxy), false, L"", 512},
	{L"PersonalGuideVersion", Kind::Int, offsetof(PersonalSettingsValues, guideVersion), false, nullptr, 0, 0},
	{L"GlobalSearchMatchCase", Kind::Bool, offsetof(PersonalSettingsValues, searchMatchCase), false, nullptr, 0},
	{L"GlobalSearchWholeWord", Kind::Bool, offsetof(PersonalSettingsValues, searchWholeWord), false, nullptr, 0},
	{L"GlobalSearchRegex", Kind::Bool, offsetof(PersonalSettingsValues, searchRegex), false, nullptr, 0},
	{L"RestoreTabs", Kind::Bool, offsetof(PersonalSettingsValues, restoreTabs), true, nullptr, 0},
	{L"HideSingleTab", Kind::Bool, offsetof(PersonalSettingsValues, hideSingleTab), false, nullptr, 0},
	{L"SessionTabs", Kind::String, offsetof(PersonalSettingsValues, sessionTabs), false, L"", 8192},
	{L"SearchHistory", Kind::String, offsetof(PersonalSettingsValues, searchHistory), false, L"", 4096},
	{L"SearchScopeMenu", Kind::Bool, offsetof(PersonalSettingsValues, searchScopeMenu), true, nullptr, 0},
	{L"SearchScopeTabs", Kind::Bool, offsetof(PersonalSettingsValues, searchScopeTabs), true, nullptr, 0},
	{L"SearchScopeText", Kind::Bool, offsetof(PersonalSettingsValues, searchScopeText), true, nullptr, 0},
	{L"SearchScopeRecent", Kind::Bool, offsetof(PersonalSettingsValues, searchScopeRecent), true, nullptr, 0},
};

bool PersonalIniPath(LPCWSTR legacyIniPath, LPWSTR path, int capacity) noexcept {
	if (!legacyIniPath || !*legacyIniPath || !path || capacity <= 0) return false;
	lstrcpynW(path, legacyIniPath, capacity);
	if (!PathRemoveFileSpecW(path)) return false;
	return PathAppendW(path, L"Personal.ini") != FALSE;
}

bool ReadBool(LPCWSTR path, LPCWSTR section, LPCWSTR key, bool defaultValue) noexcept {
	return GetPrivateProfileIntW(section, key, defaultValue ? 1 : 0, path) != 0;
}

bool WriteEntry(LPCWSTR path, const Entry &entry, const PersonalSettingsValues &values) noexcept {
	const auto *base = reinterpret_cast<const unsigned char *>(&values);
	if (entry.kind == Kind::Bool) {
		const bool value = *reinterpret_cast<const bool *>(base + entry.offset);
		return WritePrivateProfileStringW(PersonalSection, entry.key, value ? L"1" : L"0", path) != FALSE;
	}
	if (entry.kind == Kind::Int) {
		WCHAR buffer[32]{};
		const int value = *reinterpret_cast<const int *>(base + entry.offset);
		swprintf_s(buffer, L"%d", value);
		return WritePrivateProfileStringW(PersonalSection, entry.key, buffer, path) != FALSE;
	}
	const auto *value = reinterpret_cast<LPCWSTR>(base + entry.offset);
	return WritePrivateProfileStringW(PersonalSection, entry.key, value, path) != FALSE;
}

} // namespace

bool PersonalSettings_Load(LPCWSTR legacyIniPath, PersonalSettingsValues &values) {
	values = {};
	WCHAR path[MAX_PATH]{};
	if (!PersonalIniPath(legacyIniPath, path, MAX_PATH)) return false;
	const bool existing = PathFileExistsW(path) != FALSE;
	const LPCWSTR source = existing ? path : legacyIniPath;
	const LPCWSTR section = existing ? PersonalSection : LegacySection;
	if (!source || !*source) return false;
	auto *base = reinterpret_cast<unsigned char *>(&values);
	for (const auto &entry : entries) {
		if (entry.kind == Kind::Bool) {
			*reinterpret_cast<bool *>(base + entry.offset) = ReadBool(source, section, entry.key, entry.boolDefault);
		} else if (entry.kind == Kind::Int) {
			*reinterpret_cast<int *>(base + entry.offset) = GetPrivateProfileIntW(section, entry.key, entry.intDefault, source);
		} else {
			auto *value = reinterpret_cast<LPWSTR>(base + entry.offset);
			GetPrivateProfileStringW(section, entry.key, entry.stringDefault, value, entry.capacity, source);
		}
	}
	if (existing && values.guideVersion == 0) {
		// Migration from the upstream [Flags] key used before Personal.ini.
		const UINT legacy = GetPrivateProfileIntW(LegacyFlagsSection, L"PersonalGuideVersion", 0, legacyIniPath);
		if (legacy) {
			values.guideVersion = static_cast<int>(legacy);
			WCHAR buffer[32]{};
			swprintf_s(buffer, L"%d", values.guideVersion);
			WritePrivateProfileStringW(PersonalSection, L"PersonalGuideVersion", buffer, path);
			WritePrivateProfileStringW(LegacyFlagsSection, L"PersonalGuideVersion", nullptr, legacyIniPath);
		}
	}
	if (existing) {
		const int version = GetPrivateProfileIntW(PersonalSection, VersionKey, 0, path);
		if (version < static_cast<int>(CurrentVersion)) {
			// Personal Edition defaults are all-on. Apply that default once when
			// upgrading an older Personal.ini; later user choices are preserved.
			values.tabs = true;
			values.search = true;
			values.menuLayout = true;
			values.backupOnExit = true;
			values.webdavEnabled = true;
			values.restoreTabs = true;
			PersonalSettings_Save(legacyIniPath, values);
		}
	}
	if (!existing) {
		// First run with the new layout: move the legacy [Settings] values into
		// Personal.ini and remove them from the upstream section so the two files
		// never carry the same key.
		values.guideVersion = static_cast<int>(GetPrivateProfileIntW(LegacyFlagsSection, L"PersonalGuideVersion", values.guideVersion, legacyIniPath));
		if (PersonalSettings_Save(legacyIniPath, values)) {
			for (const auto &entry : entries) {
				WritePrivateProfileStringW(LegacySection, entry.key, nullptr, legacyIniPath);
			}
			WritePrivateProfileStringW(LegacyFlagsSection, L"PersonalGuideVersion", nullptr, legacyIniPath);
		}
	}
	return true;
}

bool PersonalSettings_Save(LPCWSTR legacyIniPath, const PersonalSettingsValues &values) {
	WCHAR path[MAX_PATH]{};
	if (!PersonalIniPath(legacyIniPath, path, MAX_PATH)) return false;
	bool success = true;
	for (const auto &entry : entries) {
		success = WriteEntry(path, entry, values) && success;
	}
	success = WritePrivateProfileStringW(PersonalSection, VersionKey, VersionValue, path) != FALSE && success;
	return success;
}

bool PersonalSettings_Reset(LPCWSTR legacyIniPath) {
	WCHAR path[MAX_PATH]{};
	if (!PersonalIniPath(legacyIniPath, path, MAX_PATH)) return false;
	const PersonalSettingsValues defaults;
	bool success = true;
	for (const auto &entry : entries) {
		success = WriteEntry(path, entry, defaults) && success;
	}
	success = WritePrivateProfileStringW(PersonalSection, VersionKey, VersionValue, path) != FALSE && success;
	// Window size is stored outside the schema struct; reset it with the rest of
	// Personal.ini so "reset all" does not leave a remembered dialog size behind.
	// Deleting a missing key is a no-op, so do not fold its return value into the
	// reset result.
	WritePrivateProfileStringW(PersonalSection, L"SettingsWidth", nullptr, path);
	WritePrivateProfileStringW(PersonalSection, L"SettingsHeight", nullptr, path);
	return success;
}

bool PersonalSettings_GetWindowSize(LPCWSTR legacyIniPath, int &width, int &height) {
	WCHAR path[MAX_PATH]{};
	if (!PersonalIniPath(legacyIniPath, path, MAX_PATH)) return false;
	width = GetPrivateProfileIntW(PersonalSection, L"SettingsWidth", 0, path);
	height = GetPrivateProfileIntW(PersonalSection, L"SettingsHeight", 0, path);
	return width >= 320 && height >= 240;
}

bool PersonalSettings_SetWindowSize(LPCWSTR legacyIniPath, int width, int height) {
	WCHAR path[MAX_PATH]{};
	if (!PersonalIniPath(legacyIniPath, path, MAX_PATH)) return false;
	WCHAR value[32]{};
	swprintf_s(value, L"%d", width);
	const bool okWidth = WritePrivateProfileStringW(PersonalSection, L"SettingsWidth", value, path) != FALSE;
	swprintf_s(value, L"%d", height);
	const bool okHeight = WritePrivateProfileStringW(PersonalSection, L"SettingsHeight", value, path) != FALSE;
	return okWidth && okHeight;
}
