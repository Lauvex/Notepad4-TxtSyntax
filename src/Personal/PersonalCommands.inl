// Personal command handlers, kept out of the upstream command switch.
static void Personal_RebuildMenu(HWND hwnd) noexcept {
	if (HMENU menu = MenuLayout_Create(g_hInstance, bPersonalMenuLayout)) {
		HMENU old = hmenuMain;
		hmenuMain = menu;
		SetMenu(hwnd, bShowMenu ? menu : nullptr);
		DestroyMenu(old);
		DrawMenuBar(hwnd);
	}
}

static void Personal_ToggleTabs(HWND hwnd) noexcept {
	if (!bPersonalTabs) {
		bPersonalTabs = true;
		Tabs_Initialize();
	} else {
		if (!pendingTabFiles.empty()) SendMessageW(hwnd, TabSessionDispatchMessage, 0, 0);
		if (documentTabs.size() > 1) {
			const LANGID language = uiLanguage == LANG_USER_DEFAULT ? GetUserDefaultUILanguage() : uiLanguage;
			const bool chinese = PRIMARYLANGID(language) == LANG_CHINESE
				&& !IsChineseTraditionalSubLang(SUBLANGID(language));
			if (ShowCenteredMessageBox(hwnd, chinese
				? L"关闭多标签页后会保留当前文档，并关闭其他标签页。是否继续？"
				: L"Turning off tabs keeps the current document and closes the other tabs. Continue?",
				WC_NOTEPAD4, MB_OKCANCEL | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDOK) return;
		}
		if (!Tabs_CanExit(true)) return;
		Tabs_Disable();
		bPersonalTabs = false;
	}
	PersonalSettings_SaveCurrent();
}

static void Personal_ApplyPendingMenuState(HWND hwnd) noexcept {
	if (bPendingMenuLayout) {
		bPendingMenuLayout = false;
		Personal_RebuildMenu(hwnd);
	}
	if (bPendingTabsToggle) {
		bPendingTabsToggle = false;
		Personal_ToggleTabs(hwnd);
	}
}

static bool Personal_HandleCommand(HWND hwnd, UINT command) noexcept {
	switch (command) {
	case IDM_PERSONAL_MENU_LAYOUT:
		bPersonalMenuLayout = !bPersonalMenuLayout;
		if (selectedPopup) {
			// The menu structure must be rebuilt. End tracking without making the
			// user close the dropdown manually; WM_EXITMENULOOP applies it.
			bPendingMenuLayout = true;
			EndMenu();
		} else {
			Personal_RebuildMenu(hwnd);
		}
		PersonalSettings_SaveCurrent();
		return true;
	case IDM_PERSONAL_TABS:
		if (selectedPopup) {
			bPendingTabsToggle = true;
			return true;
		}
		Personal_ToggleTabs(hwnd);
		return true;
	case IDM_PERSONAL_HIDE_SINGLE_TAB:
		bHideSingleTab = !bHideSingleTab;
		Tabs_SyncBarVisibility();
		PersonalSettings_SaveCurrent();
		return true;
	case IDM_TAB_CLOSE:
		if (tabsReady) Tabs_CloseCurrent();
		return true;
	case IDM_TAB_REOPEN:
		if (tabsReady) Tabs_ReopenClosed();
		return true;
	case IDM_TAB_PREV:
	case IDM_TAB_NEXT:
		if (tabsReady && documentTabs.size() > 1) {
			const size_t offset = command == IDM_TAB_NEXT ? 1 : documentTabs.size() - 1;
			Tabs_SwitchTo((activeTabIndex + offset) % documentTabs.size());
		}
		return true;
	case IDM_PERSONAL_SEARCH:
		bPersonalSearch = !bPersonalSearch;
		PersonalSettings_SaveCurrent();
		return true;
	case IDM_PERSONAL_RESTORE_TABS:
		bRestoreSessionTabs = !bRestoreSessionTabs;
		PersonalSettings_SaveCurrent();
		return true;
	case IDM_CLOSE_BACKUP:
		backupSettingsOnExit = !backupSettingsOnExit;
		PersonalSettings_SaveCurrent();
		return true;
	case IDM_ALL_SETTINGS:
		SettingsDialog_Show(hwnd, hmenuMain);
		return true;
	case IDM_PERSONAL_CONFIG_MANAGER:
		SaveSettingsNow(false, true);
		PersonalStorage_ShowConfigManager(g_hInstance, hwnd, webdavSettings, bPersonalWebDAV, backupSettingsOnExit, ApplyRestoredSettings);
		return true;
	case IDM_PERSONAL_WEBDAV:
		if (StrIsEmpty(webdavSettings.url)) {
			if (!PersonalStorage_ConfigureWebDAV(g_hInstance, hwnd, webdavSettings)) return true;
			bPersonalWebDAV = true;
		} else {
			bPersonalWebDAV = !bPersonalWebDAV;
		}
		PersonalSettings_SaveCurrent();
		return true;
	case IDM_WEBDAV_SETTINGS:
		if (PersonalStorage_ConfigureWebDAV(g_hInstance, hwnd, webdavSettings)) {
			PersonalSettings_SaveCurrent();
		}
		return true;
	case IDM_PERSONAL_GUIDE:
		PersonalGuide_Show(hwnd);
		return true;
	default:
		return false;
	}
}
