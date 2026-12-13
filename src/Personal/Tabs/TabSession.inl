// Personal tab session controller.
// Included by Notepad4.cpp at the tab integration point so it can reuse the
// editor's file state and helpers without a large callback surface.

struct ClosedTab {
	std::wstring path;
	bool pinned = false;
};
static std::vector<ClosedTab> closedTabs;
static bool Tabs_ReopenClosed();

static bool Tabs_IsBarVisible() noexcept {
	return tabsReady && hwndTabBar && (!bHideSingleTab || documentTabs.size() > 1);
}

static void Tabs_SyncBarVisibility() noexcept {
	if (!hwndTabBar) return;
	const bool show = Tabs_IsBarVisible();
	const bool visible = IsWindowVisible(hwndTabBar) != FALSE;
	if (show != visible) {
		ShowWindow(hwndTabBar, show ? SW_SHOW : SW_HIDE);
		RECT rc{};
		GetClientRect(hwndMain, &rc);
		SendMessage(hwndMain, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
	}
}

static void Tabs_FlashPin(size_t index) noexcept {
	if (!hwndTabBar || index >= documentTabs.size()) return;
	tabPinFlashIndex = static_cast<int>(index);
	tabPinFlashStep = 0;
	SetTimer(hwndTabBar, ID_TAB_PIN_FLASH, 110, nullptr);
	InvalidateRect(hwndTabBar, nullptr, FALSE);
}



static TOOLINFOW Tabs_ActionTool() noexcept {
	TOOLINFOW tool{sizeof(tool)};
	tool.hwnd = hwndMain;
	tool.uFlags = TTF_TRACK | TTF_ABSOLUTE;
	tool.uId = 1;
	tool.hinst = g_hInstance;
	return tool;
}

void Tabs_ActionTip(int index = -1, int action = 0, POINT point = {}) noexcept {
	if (!hwndTabTooltip) return;
	auto tool = Tabs_ActionTool();
	SendMessageW(hwndTabTooltip, TTM_TRACKACTIVATE, FALSE, reinterpret_cast<LPARAM>(&tool));
	if (!action || static_cast<size_t>(index) >= documentTabs.size() || GetCapture() == hwndTabBar) return;
	const bool pinned = documentTabs[index].pinned;
	const UINT caption = action == 1 ? (pinned ? IDS_TAB_UNPIN : IDS_TAB_PIN) : (pinned ? IDS_TAB_CLOSE_PINNED : IDS_TAB_CLOSE);
	tool.lpszText = MAKEINTRESOURCEW(caption);
	SendMessageW(hwndTabTooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&tool));
	ClientToScreen(hwndTabBar, &point);
	point.y += TabBar_Height() / 2;
	SendMessageW(hwndTabTooltip, TTM_TRACKPOSITION, 0, MAKELPARAM(point.x, point.y));
	SendMessageW(hwndTabTooltip, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&tool));
}

void Tabs_SetLabel(size_t index, LPCWSTR path, bool modified) noexcept;

void Tabs_ShowOverflow(HWND hwnd, const RECT &button) noexcept {
	HMENU menu = CreatePopupMenu();
	if (!menu) return;
	for (size_t index = 0; index < documentTabs.size(); ++index) {
		LPCWSTR path = index == activeTabIndex ? szCurFile : documentTabs[index].path;
		WCHAR untitled[64]{};
		if (!*path) {
			GetString(IDS_UNTITLED, untitled, COUNTOF(untitled));
			path = untitled;
		}
		std::wstring label;
		for (const WCHAR *ch = path; *ch; ++ch) {
			if (*ch == L'&') label += L'&';
			label += *ch;
		}
		AppendMenuW(menu, MF_STRING | (index == activeTabIndex ? MF_CHECKED : 0), index + 1, label.c_str());
	}
	POINT anchor{button.right, button.bottom};
	ClientToScreen(hwnd, &anchor);
	const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTALIGN | TPM_RIGHTBUTTON,
		anchor.x, anchor.y, 0, hwndMain, nullptr);
	DestroyMenu(menu);
	if (selected && selected <= documentTabs.size()) {
		Tabs_SwitchTo(selected - 1);
		TabBar_EnsureVisible(hwnd, static_cast<int>(selected - 1));
	}
}


void Tabs_SetLabel(size_t index, LPCWSTR path, bool modified) noexcept {
	if (!hwndTabBar) return;
	WCHAR label[MAX_PATH + 8];
	if (StrNotEmpty(path)) lstrcpyn(label, PathFindFileName(path), COUNTOF(label));
	else GetString(IDS_UNTITLED, label, COUNTOF(label));
	if (modified) lstrcat(label, L" *");
	TCITEMW item{};
	item.mask = TCIF_TEXT;
	item.pszText = label;
	TabCtrl_SetItem(hwndTabBar, static_cast<int>(index), &item);
}

static void Tabs_Store(DocumentTab &tab) noexcept {
	tab.editor.RetainCurrentDocument();
	lstrcpyn(tab.path, szCurFile, COUNTOF(tab.path));
	lstrcpyn(tab.excerpt, szTitleExcerpt, COUNTOF(tab.excerpt));
	tab.fileVars = fvCurFile;
	tab.watchedFile = fdCurFile;
	tab.watchingMode = iFileWatchingMode;
	tab.resetFileWatching = bResetFileWatching;
	tab.modified = IsDocumentModified();
	tab.readOnlyFile = bReadOnlyFile;
	tab.readOnlyMode = bReadOnlyMode;
#if defined(_WIN64)
	tab.largeFileMode = bLargeFileMode;
#endif
	tab.encoding = iCurrentEncoding;
	tab.originalEncoding = iOriginalEncoding;
	tab.eolMode = iCurrentEOLMode;
	tab.lexerID = pLexCurrent->rid;
	tab.lexerLanguage = np2LexLangIndex;
	tab.syntaxScheme = Style_SyntaxCurrentScheme();
	tab.revision = dwCurrentDocReversion;
	tab.savedRevision = dwLastSavedDocReversion;
	tab.editor.CaptureView();
	tab.autoSaveTimer = bAutoSaveTimerSet;
	if (bAutoSaveTimerSet) {
		KillTimer(hwndMain, ID_AUTOSAVETIMER);
		bAutoSaveTimerSet = false;
	}
	if (autoSaveCount) {
		tab.autoSaveSize = autoSaveCount;
		memcpy(tab.autoSavePaths, autoSavePathList, sizeof(autoSavePathList));
		autoSaveCount = 0;
		memset(autoSavePathList, 0, sizeof(autoSavePathList));
	}
	InstallFileWatching(true);
}

static void Tabs_Restore(DocumentTab &tab) noexcept {
	tab.editor.AttachDocument();
	lstrcpyn(szCurFile, tab.path, COUNTOF(szCurFile));
	lstrcpyn(szTitleExcerpt, tab.excerpt, COUNTOF(szTitleExcerpt));
	SetDlgItemText(hwndMain, IDC_FILENAME, szCurFile);
	fvCurFile = tab.fileVars;
	fdCurFile = tab.watchedFile;
	iFileWatchingMode = static_cast<FileWatchingMode>(tab.watchingMode);
	bResetFileWatching = tab.resetFileWatching;
	bDocumentModified = tab.modified;
	bReadOnlyFile = tab.readOnlyFile;
	bReadOnlyMode = tab.readOnlyMode;
#if defined(_WIN64)
	bLargeFileMode = tab.largeFileMode;
#endif
	iCurrentEncoding = tab.encoding;
	iOriginalEncoding = tab.originalEncoding;
	iCurrentEOLMode = tab.eolMode;
	np2LexLangIndex = tab.lexerLanguage;
	dwCurrentDocReversion = tab.revision;
	dwLastSavedDocReversion = tab.savedRevision;
	autoSaveCount = tab.autoSaveSize;
	memcpy(autoSavePathList, tab.autoSavePaths, sizeof(autoSavePathList));
	tab.autoSaveSize = 0;
	memset(tab.autoSavePaths, 0, sizeof(tab.autoSavePaths));
	Style_SyntaxRestoreScheme(tab.syntaxScheme);
	Style_SetLexerFromID(tab.lexerID);
	bDocumentModified = tab.modified;
	np2LexLangIndex = tab.lexerLanguage;
	iCurrentEncoding = tab.encoding;
	iOriginalEncoding = tab.originalEncoding;
	iCurrentEOLMode = tab.eolMode;
	fvCurFile.Apply();
	SciCall_SetCodePage((iCurrentEncoding == CPI_DEFAULT) ? iDefaultCodePage : SC_CP_UTF8);
	SciCall_SetEOLMode(iCurrentEOLMode);
	SciCall_SetReadOnly(bReadOnlyMode);
	tab.editor.RestoreView();
	if (tab.autoSaveTimer) {
		bAutoSaveTimerSet = true;
		SetTimer(hwndMain, ID_AUTOSAVETIMER, dwAutoSavePeriod, nullptr);
	}
	InstallFileWatching(false);
	if (iFileWatchingMode != FileWatchingMode_None && !StrIsEmpty(szCurFile)) {
		const auto disk = TabDiskStamp::Read(szCurFile);
		if (tab.noticedFile != disk) {
			tab.noticedFile = disk;
			tab.notices.missingOnDisk = !disk.exists;
			tab.notices.changedOnDisk = disk.exists;
		}
	}
	UpdateStatusBarCache(StatusItem_Encoding);
	UpdateStatusBarCache(StatusItem_EolMode);
	UpdateStatusBarCache(StatusItem_Lexer);
	Tabs_InvalidateStatus();
	UpdateStatusbar();
	UpdateWindowTitle();
	UpdateToolbar();
}

static void Tabs_RefreshActiveLabel() noexcept {
	if (!tabsReady || activeTabIndex >= documentTabs.size()) return;
	Tabs_SetLabel(activeTabIndex, szCurFile, IsDocumentModified());
}

static void Tabs_SyncActiveDocument() noexcept {
	if (tabsReady && activeTabIndex < documentTabs.size()) {
		DocumentTab &tab = documentTabs[activeTabIndex];
		tab.editor.RetainCurrentDocument();
		Tabs_RefreshActiveLabel();
	}
}

static void Tabs_UpdateFont() noexcept {
	if (!hwndTabBar) return;
	NONCLIENTMETRICSW metrics{sizeof(metrics)};
	if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) return;
	metrics.lfMenuFont.lfHeight = MulDiv(metrics.lfMenuFont.lfHeight, g_uCurrentDPI, g_uSystemDPI);
	const HFONT font = CreateFontIndirectW(&metrics.lfMenuFont);
	if (!font) return;
	SendMessageW(hwndTabBar, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
	tabNoticeBar.SetFont(font);
	if (hTabFont) DeleteObject(hTabFont);
	hTabFont = font;
}

static void Tabs_Initialize() noexcept {
	if (tabsReady || !hwndMain || !hwndEdit) return;
	hwndTabBar = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | TCS_FOCUSNEVER
		| TCS_FIXEDWIDTH | TCS_OWNERDRAWFIXED,
		0, 0, 0, 0, hwndMain, reinterpret_cast<HMENU>(IDC_DOCUMENT_TABS), g_hInstance, nullptr);
	if (!hwndTabBar) return;
	Tabs_UpdateFont();
	hwndTabTooltip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX,
		0, 0, 0, 0, hwndMain, nullptr, g_hInstance, nullptr);
	if (hwndTabTooltip) {
		TOOLINFOW tool{sizeof(tool)};
		tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
		tool.hwnd = hwndMain;
		tool.uId = reinterpret_cast<UINT_PTR>(hwndTabBar);
		tool.lpszText = LPSTR_TEXTCALLBACKW;
		SendMessageW(hwndTabTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
		tool = Tabs_ActionTool();
		tool.lpszText = MAKEINTRESOURCEW(IDS_TAB_PIN);
		SendMessageW(hwndTabTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
	}
	const TabBarUiHost uiHost{&tabWorkspace, szCurFile, IsDocumentModified, Tabs_SwitchTo, Tabs_CloseAt,
		[]() noexcept { return !closedTabs.empty(); }, Tabs_ReopenClosed};
	TabBarUi_Attach(hwndTabBar, hwndTabTooltip, uiHost);
	documentTabs.clear();
	auto &first = tabWorkspace.Add();
	first.notices = startupTabNotices;
	first.openedFile = TabDiskStamp::Read(szCurFile);
	first.noticedFile = first.openedFile;
	startupTabNotices = {};
	tabButtonHoverIndex = -1;
	tabButtonHoverKind = 0;
	activeTabIndex = 0;
	tabsReady = true;
	Tabs_SyncActiveDocument();
	TCITEMW item{};
	item.mask = TCIF_TEXT;
	item.pszText = const_cast<LPWSTR>(L"");
	TabCtrl_InsertItem(hwndTabBar, 0, &item);
	Tabs_RefreshActiveLabel();
	Tabs_RefreshNotice();
	RECT rc;
	GetClientRect(hwndMain, &rc);
	SendMessage(hwndMain, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
	TabBar_UpdateLayout(hwndTabBar);
	Tabs_SyncBarVisibility();
	PersonalTheme_RefreshUI();
	SetPropW(hwndMain, TabSessionWindowProperty, reinterpret_cast<HANDLE>(1));
}

static bool Tabs_SwitchTo(size_t index) noexcept {
	if (!tabsReady || index >= documentTabs.size() || index == activeTabIndex) return false;
	tabSwitching = true;
	Tabs_Store(documentTabs[activeTabIndex]);
	activeTabIndex = index;
	Tabs_Restore(documentTabs[index]);
	Tabs_RefreshNotice();
	TabCtrl_SetCurSel(hwndTabBar, static_cast<int>(index));
	TabBar_UpdateLayout(hwndTabBar);
	tabSwitching = false;
	SetFocus(hwndEdit);
	return true;
}

static bool Tabs_SameFile(LPCWSTR first, LPCWSTR second) noexcept {
	if (!first || !second || !*first || !*second) return false;
	WCHAR left[MAX_PATH]{}, right[MAX_PATH]{};
	if (PathIsRelativeW(first)) PathCombineW(left, g_wchWorkingDirectory, first);
	else lstrcpynW(left, first, COUNTOF(left));
	if (PathIsRelativeW(second)) PathCombineW(right, g_wchWorkingDirectory, second);
	else lstrcpynW(right, second, COUNTOF(right));
	WCHAR canonicalLeft[MAX_PATH]{}, canonicalRight[MAX_PATH]{};
	if (PathCanonicalizeW(canonicalLeft, left)) lstrcpynW(left, canonicalLeft, COUNTOF(left));
	if (PathCanonicalizeW(canonicalRight, right)) lstrcpynW(right, canonicalRight, COUNTOF(right));
	if (PathEqual(left, right)) return true;
	HANDLE leftFile = CreateFileW(left, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	HANDLE rightFile = CreateFileW(right, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	BY_HANDLE_FILE_INFORMATION leftInfo{}, rightInfo{};
	const bool same = leftFile != INVALID_HANDLE_VALUE && rightFile != INVALID_HANDLE_VALUE
		&& GetFileInformationByHandle(leftFile, &leftInfo) && GetFileInformationByHandle(rightFile, &rightInfo)
		&& leftInfo.dwVolumeSerialNumber == rightInfo.dwVolumeSerialNumber
		&& leftInfo.nFileIndexHigh == rightInfo.nFileIndexHigh && leftInfo.nFileIndexLow == rightInfo.nFileIndexLow;
	if (leftFile != INVALID_HANDLE_VALUE) CloseHandle(leftFile);
	if (rightFile != INVALID_HANDLE_VALUE) CloseHandle(rightFile);
	return same;
}

static bool Tabs_OpenDocument(FileLoadFlag flag, LPCWSTR path) {
	WCHAR chosenPath[MAX_PATH]{};
	if (!(flag & FileLoadFlag_New) && (!path || !*path)) {
		if (!OpenFileDlg(chosenPath, COUNTOF(chosenPath), nullptr)) return false;
		path = chosenPath;
	}
	if (path && *path && !(flag & FileLoadFlag_New)) {
		for (size_t index = 0; index < documentTabs.size(); ++index) {
			LPCWSTR openPath = index == activeTabIndex ? szCurFile : documentTabs[index].path;
			if (Tabs_SameFile(openPath, path)) {
				Tabs_SwitchTo(index);
				return true;
			}
		}
	}
	if (!*szCurFile && !documentTabs[activeTabIndex].pinned && !IsDocumentModified() && SciCall_GetLength() == 0) {
		tabLoadInternal = true;
		const bool loaded = FileLoad(static_cast<FileLoadFlag>(flag | FileLoadFlag_DontSave), path);
		tabLoadInternal = false;
		Tabs_SyncActiveDocument();
		return loaded;
	}
	const size_t previous = activeTabIndex;
	tabSwitching = true;
	Tabs_Store(documentTabs[previous]);
	HANDLE blank = SciCall_CreateDocument(0, 0);
	if (!blank) {
		Tabs_Restore(documentTabs[previous]);
		tabSwitching = false;
		return false;
	}
	auto &openedTab = tabWorkspace.Add();
	openedTab.watchingMode = iFileWatchingMode;
	openedTab.resetFileWatching = bResetFileWatching;
	activeTabIndex = documentTabs.size() - 1;
	TCITEMW item{};
	item.mask = TCIF_TEXT;
	item.pszText = const_cast<LPWSTR>(L"");
	if (TabCtrl_InsertItem(hwndTabBar, static_cast<int>(activeTabIndex), &item) < 0) {
		SciCall_ReleaseDocument(blank);
		documentTabs.pop_back();
		activeTabIndex = previous;
		Tabs_Restore(documentTabs[previous]);
		tabSwitching = false;
		return false;
	}
	SciCall_SetDocPointer(blank);
	SciCall_ReleaseDocument(blank);
	SetStrEmpty(szCurFile);
	SetStrEmpty(szTitleExcerpt);
	bDocumentModified = false;
	bReadOnlyFile = false;
	bReadOnlyMode = false;
	dwCurrentDocReversion = 0;
	dwLastSavedDocReversion = 0;
	FileLoadFlag openFlag = static_cast<FileLoadFlag>(flag | FileLoadFlag_DontSave);
	tabLoadInternal = true;
	const bool opened = FileLoad(openFlag, path);
	tabLoadInternal = false;
	if (opened) {
		Tabs_SetLabel(previous, documentTabs[previous].path, documentTabs[previous].modified);
		Tabs_SyncActiveDocument();
		Tabs_RefreshActiveLabel();
		TabCtrl_SetCurSel(hwndTabBar, static_cast<int>(activeTabIndex));
		TabBar_UpdateLayout(hwndTabBar);
		Tabs_SyncBarVisibility();
	} else {
		TabCtrl_DeleteItem(hwndTabBar, static_cast<int>(activeTabIndex));
		tabWorkspace.Current().editor.ReleaseDocument();
		documentTabs.pop_back();
		activeTabIndex = previous;
		Tabs_Restore(documentTabs[previous]);
		Tabs_RefreshNotice();
	}
	tabSwitching = false;
	SetFocus(hwndEdit);
	return opened;
}

static bool Tabs_CloseAt(size_t closing) {
	if (!tabsReady || closing >= documentTabs.size()) return false;
	if (documentTabs[closing].pinned) {
		Tabs_FlashPin(closing);
		return false;
	}
	const size_t previous = activeTabIndex;
	WCHAR closingPath[MAX_PATH]{};
	lstrcpynW(closingPath, closing == activeTabIndex ? szCurFile : documentTabs[closing].path, COUNTOF(closingPath));
	const bool closingPinned = documentTabs[closing].pinned;
	if (closing == previous || documentTabs[closing].modified) {
		if (closing != previous) Tabs_SwitchTo(closing);
		if (!FileSave(FileSaveFlag_Ask)) {
			const auto &notices = tabWorkspace.Current().notices;
			if (closing != previous && !notices.saveConflict && !notices.encodingLoss) Tabs_SwitchTo(previous);
			return false;
		}
		Tabs_SyncActiveDocument();
	}
	const bool last = documentTabs.size() == 1;
	if (!last && closing == activeTabIndex) {
		const size_t next = closing != previous ? previous : closing == documentTabs.size() - 1 ? closing - 1 : closing + 1;
		Tabs_SwitchTo(next);
	}
	DocumentTab &tab = documentTabs[closing];
	tab.editor.ReleaseDocument();
	for (int i = 0; i < tab.autoSaveSize; ++i) NP2HeapFree(tab.autoSavePaths[i]);
	if (last) {
		tab.autoSaveSize = 0;
		std::fill(std::begin(tab.autoSavePaths), std::end(tab.autoSavePaths), nullptr);
		tabLoadInternal = true;
		FileLoad(static_cast<FileLoadFlag>(FileLoadFlag_DontSave | FileLoadFlag_New), L"");
		tabLoadInternal = false;
		Tabs_SyncActiveDocument();
	} else {
		documentTabs.erase(documentTabs.begin() + closing);
		TabCtrl_DeleteItem(hwndTabBar, static_cast<int>(closing));
		if (closing < activeTabIndex) --activeTabIndex;
		TabCtrl_SetCurSel(hwndTabBar, static_cast<int>(activeTabIndex));
		TabBar_UpdateLayout(hwndTabBar);
		Tabs_SyncBarVisibility();
	}
	if (*closingPath) {
		closedTabs.push_back({closingPath, closingPinned});
		if (closedTabs.size() > 20) closedTabs.erase(closedTabs.begin());
	}
	return true;
}

static bool Tabs_ReopenClosed() {
	if (!tabsReady || closedTabs.empty()) return false;
	const ClosedTab closed = closedTabs.back();
	closedTabs.pop_back();
	if (!Tabs_OpenDocument(FileLoadFlag_Default, closed.path.c_str())) {
		closedTabs.push_back(closed);
		return false;
	}
	if (closed.pinned && activeTabIndex < documentTabs.size()) {
		documentTabs[activeTabIndex].pinned = true;
		InvalidateRect(hwndTabBar, nullptr, FALSE);
	}
	return true;
}

static bool Tabs_CloseCurrent() {
	return Tabs_CloseAt(activeTabIndex);
}

static bool Tabs_CanExit(bool keepCurrent) {
	if (!tabsReady) return true;
	const size_t original = activeTabIndex;
	for (size_t index = 0; index < documentTabs.size(); ++index) {
		if (keepCurrent && index == original) continue;
		if (index != activeTabIndex) Tabs_SwitchTo(index);
		if (!FileSave(FileSaveFlag_Ask)) {
			const auto &notices = tabWorkspace.Current().notices;
			if (!notices.saveConflict && !notices.encodingLoss && original != activeTabIndex) Tabs_SwitchTo(original);
			return false;
		}
	}
	if (original != activeTabIndex) Tabs_SwitchTo(original);
	return true;
}

static void Tabs_Disable() noexcept {
	if (!tabsReady) return;
	KillTimer(hwndTabBar, ID_TAB_PIN_FLASH);
	tabPinFlashIndex = -1;
	tabPinFlashStep = 0;
	Tabs_SyncActiveDocument();
	for (size_t index = 0; index < documentTabs.size(); ++index) {
		DocumentTab &tab = documentTabs[index];
		if (index != activeTabIndex) {
			for (int i = 0; i < tab.autoSaveSize; ++i) NP2HeapFree(tab.autoSavePaths[i]);
		}
		tab.editor.ReleaseDocument();
	}
	documentTabs.clear();
	tabsReady = false;
	tabNoticeBar.Destroy();
	RemovePropW(hwndMain, TabSessionWindowProperty);
	TabBarUi_Detach(hwndTabBar, hwndTabTooltip);
	if (hwndTabTooltip) DestroyWindow(hwndTabTooltip);
	hwndTabTooltip = nullptr;
	DestroyWindow(hwndTabBar);
	hwndTabBar = nullptr;
	if (hTabFont) DeleteObject(hTabFont);
	hTabFont = nullptr;
	RECT rc;
	GetClientRect(hwndMain, &rc);
	SendMessage(hwndMain, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
}

static void PersonalSettings_SaveTabSession(PersonalSettingsValues &values) noexcept {
	values.sessionTabs[0] = 0;
	if (!tabsReady) return;
	// Untitled tabs are not persisted. Store the active index among the saved
	// paths instead of the full tab index, otherwise a leading untitled tab
	// shifts the restored active tab.
	int savedActive = 0;
	int savedCount = 0;
	std::wstring session;
	for (size_t index = 0; index < documentTabs.size(); ++index) {
		LPCWSTR path = index == activeTabIndex ? szCurFile : documentTabs[index].path;
		if (path && *path) {
			if (index == activeTabIndex) savedActive = savedCount;
			session += L'|';
			session += path;
			++savedCount;
		}
	}
	session = std::to_wstring(savedActive) + session;
	wcsncpy_s(values.sessionTabs, session.c_str(), _TRUNCATE);
}
