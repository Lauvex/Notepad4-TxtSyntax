#pragma once

#include <windows.h>
#include "Personal/Storage/PersonalStorage.h"

// Personal settings live in Config\Personal.ini instead of the upstream
// [Settings] section. The schema below is the single source of truth used by
// load, save and (later) the settings window and reset logic.
struct PersonalSettingsValues {
	bool tabs = true;
	bool search = true;
	bool menuLayout = true;
	bool backupOnExit = true;
	bool webdavEnabled = true;
	int guideVersion = 0;
	bool searchMatchCase = false;
	bool searchWholeWord = false;
	bool searchRegex = false;
	bool restoreTabs = true;
	bool hideSingleTab = false;
	WCHAR sessionTabs[8192]{};
	WCHAR searchHistory[4096]{};
	bool searchScopeMenu = true, searchScopeTabs = true, searchScopeText = true, searchScopeRecent = true;
	WebDAVSettings webdav{};
};

bool PersonalSettings_Load(LPCWSTR legacyIniPath, PersonalSettingsValues &values);
bool PersonalSettings_Save(LPCWSTR legacyIniPath, const PersonalSettingsValues &values);
bool PersonalSettings_Reset(LPCWSTR legacyIniPath);
bool PersonalSettings_GetWindowSize(LPCWSTR legacyIniPath, int &width, int &height);
bool PersonalSettings_SetWindowSize(LPCWSTR legacyIniPath, int width, int height);
