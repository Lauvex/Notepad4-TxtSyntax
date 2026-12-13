// This file is part of Notepad4 TxtSyntax.
// See License.txt for details about distribution and modification.

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <algorithm>
#include <string>
#include <vector>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"
#include "DarkMode.h"
#include "Notepad4.h"
#include "Edit.h"
#include "Personal/Settings/MenuLayout.h"
#include "Personal/Storage/PersonalStorage.h"
#include "Personal/Theme/PersonalThemes.h"
#include "Personal/Settings/SettingsDialog.h"
#include "Personal/Settings/PersonalSettings.h"
#include "resource.h"

extern LANGID uiLanguage;
extern DWORD dwAutoSavePeriod;
extern int iLongLinesLimitG;
extern int iWrapColumn;
extern int iAutoSaveOption;

static HWND settingsWindow;
// The main window owns this handle and may replace it while the dialog is open.
static const HMENU *settingsMainMenu;

struct ToggleDefault { UINT command; bool checked; };
static constexpr ToggleDefault toggleDefaults[] = {
	{IDM_VIEW_LINENUMBERS, true}, {IDM_VIEW_MARGIN, false}, {IDM_VIEW_SHOW_FOLDING, true},
	{IDM_VIEW_SHOWWHITESPACE, false}, {IDM_VIEW_SHOWEOLS, false}, {IDM_VIEW_SHOWINDENTGUIDES, false},
	{IDM_VIEW_WORDWRAP, true}, {IDM_VIEW_WORDWRAPSYMBOLS, false},
	{IDM_VIEW_TOOLBAR, true}, {IDM_VIEW_STATUSBAR, true},
	{IDM_PERSONAL_SEARCH, true}, {IDM_PERSONAL_TABS, true}, {IDM_PERSONAL_HIDE_SINGLE_TAB, false},
	{IDM_PERSONAL_RESTORE_TABS, true}, {IDM_PERSONAL_WEBDAV, false},
	{IDM_PERSONAL_MENU_LAYOUT, MenuLayout_DefaultGrouped}, {IDM_CLOSE_BACKUP, true},
};
static const ToggleDefault *ToggleFor(UINT command) noexcept {
	for (const auto &setting : toggleDefaults) if (setting.command == command) return &setting;
	return nullptr;
}


static void Settings_CleanLabel(WCHAR *label) noexcept {
	WCHAR *out = label;
	for (const WCHAR *p = label; *p && *p != L'\t'; ++p) {
	 if (p[0] == L'(' && p[1] == L'&' && p[2] && p[3] == L')') { p += 3; continue; }
	 if (*p != L'&') *out++ = *p;
	}
	*out = 0;
}

static void Settings_AddCategory(HWND list, HMENU menu, LPCWSTR label) {
	const int index = static_cast<int>(SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label)));
	if (index >= 0) SendMessageW(list, LB_SETITEMDATA, index, reinterpret_cast<LPARAM>(menu));
}

static bool Settings_IsChinese() noexcept {
	return Personal_IsChineseUI();
}

static HMENU Settings_Category(HWND list, int index, WCHAR *title, int capacity) {
	if (index < 0 || index >= static_cast<int>(SendMessageW(list, LB_GETCOUNT, 0, 0))) return nullptr;
	SendMessageW(list, LB_GETTEXT, index, reinterpret_cast<LPARAM>(title));
	(void)capacity;
	return reinterpret_cast<HMENU>(SendMessageW(list, LB_GETITEMDATA, index, 0));
}

static bool Settings_IsSwitch(UINT command) noexcept {
	if (ToggleFor(command)) return true;
	switch (command) {
	case IDM_VIEW_CHANGE_HISTORY_MARKER:
	case IDM_VIEW_SAVESETTINGS:
	case IDM_VIEW_MENU:
	case IDM_VIEW_MATCHBRACES:
	case IDM_VIEW_HIGHLIGHTCURRENT_BLOCK:
	case IDM_VIEW_TABSASSPACES:
	case IDM_VIEW_LONGLINEMARKER:
	case IDM_VIEW_AUTOCOMPLETION_IGNORECASE:
	case IDM_SET_LATEX_INPUT_METHOD:
	case IDM_SET_MULTIPLE_SELECTION:
	case IDM_SET_SELECTIONASFINDTEXT:
	case IDM_SET_PASTEBUFFERASFINDTEXT:
	case IDM_SET_UNDO_REDO_SELECTION:
	case IDM_VIEW_UNICODE_CONTROL_CHAR:
	case IDM_VIEW_REUSEWINDOW:
	case IDM_VIEW_STICKY_WINDOW_POSITION:
	case IDM_VIEW_SINGLEFILEINSTANCE:
	case IDM_VIEW_ALWAYSONTOP:
	case IDM_VIEW_MINTOTRAY:
	case IDM_VIEW_FULLSCREEN_ON_START:
	case IDM_VIEW_FULLSCREEN_HIDE_TITLE:
	case IDM_VIEW_NOSAVERECENT:
	case IDM_VIEW_NOSAVEFINDREPL:
	case IDM_SET_USE_INLINE_IME:
	case IDM_VIEW_AUTO_SCALE_TOOLBAR:
	case IDM_VIEW_CARET_STYLE_BLOCK_OVR:
	case IDM_VIEW_CARET_STYLE_NOBLINK:
	case IDM_VIEW_CARET_STYLE_SELECTION:
	case IDM_VIEW_HIGHLIGHTCURRENTLINE_SUBLINE:
	case IDM_VIEW_MARKOCCURRENCES_OFF:
	case IDM_VIEW_MARKOCCURRENCES_CASE:
	case IDM_VIEW_MARKOCCURRENCES_WORD:
	case IDM_VIEW_MARKOCCURRENCES_BOOKMARK:
	case IDM_SET_RTL_LAYOUT_EDIT:
	case IDM_SET_RTL_LAYOUT_OTHER:
	case IDM_VIEW_SAVEBEFORERUNNINGTOOLS:
	case IDM_SET_OPEN_FOLDER_MATEPATH:
		return true;
	default:
		return false;
	}
}

struct SettingsChoice {
	UINT first, last;
	LPCWSTR english, chinese;
	UINT defaultCommand = 0;
};

static constexpr SettingsChoice themeChoice{IDM_VIEW_STYLE_THEME_SYSTEM, IDM_VIEW_STYLE_THEME_DARK, L"Theme", L"主题", IDM_VIEW_STYLE_THEME_SYSTEM};
static constexpr SettingsChoice settingsChoices[] = {
	{IDM_ENCODING_ANSI, IDM_ENCODING_UTF8SIGN, L"Document encoding", L"文档编码"},
	{IDM_LINEENDINGS_CRLF, IDM_LINEENDINGS_LF, L"Document line endings", L"文档换行符", IDM_LINEENDINGS_CRLF},
	{IDM_VIEW_FONTQUALITY_DEFAULT, IDM_VIEW_FONTQUALITY_CLEARTYPE, L"Font rendering", L"字体渲染"},
	{IDM_VIEW_CARET_STYLE_BLOCK, IDM_VIEW_CARET_STYLE_WIDTH3, L"Caret shape", L"光标形状", IDM_VIEW_CARET_STYLE_WIDTH1},
	{IDM_LINE_SELECTION_MODE_NONE, IDM_LINE_SELECTION_MODE_OLDVS, L"Line selection", L"行选择方式", IDM_LINE_SELECTION_MODE_VS},
	{IDM_VIEW_SHOWCALLTIP_OFF, IDM_VIEW_SHOWCALLTIP_ABGR, L"Call tips", L"调用提示", IDM_VIEW_SHOWCALLTIP_OFF},
	{IDM_VIEW_HIGHLIGHTCURRENTLINE_NONE, IDM_VIEW_HIGHLIGHTCURRENTLINE_FRAME, L"Current line highlight", L"当前行高亮"},
	{IDM_VIEW_SCROLLPASTLASTLINE_ONE, IDM_VIEW_SCROLLPASTLASTLINE_QUARTER, L"Scroll past end", L"末行滚动范围"},
	{IDM_SET_RENDER_TECH_GDI, IDM_SET_RENDER_TECH_D3D, L"Rendering technology", L"渲染技术"},
	{IDM_SET_BIDIRECTIONAL_NONE, IDM_SET_BIDIRECTIONAL_R2L, L"Bidirectional text", L"双向文本", IDM_SET_BIDIRECTIONAL_NONE},
	{IDM_VIEW_SHOWFILENAMEONLY, IDM_VIEW_SHOWEXCERPT, L"Title bar contents", L"标题栏显示内容"},
	{IDM_VIEW_NOESCFUNC, IDM_VIEW_ESCEXIT, L"Escape key", L"Esc 键行为"},
	{IDM_LANG_USER_DEFAULT, IDM_LANG_CHINESE_SIMPLIFIED, L"Interface language", L"界面语言", IDM_LANG_USER_DEFAULT},
};

static const SettingsChoice *Settings_GetChoice(UINT command) noexcept {
	if ((command >= themeChoice.first && command <= themeChoice.last)
		|| (command >= IDM_STYLE_SOLARIZED_LIGHT && command <= IDM_STYLE_GITHUB_LIGHT)) return &themeChoice;
	for (const auto &choice : settingsChoices) {
		if (command >= choice.first && command <= choice.last) return &choice;
	}
	return nullptr;
}

struct SettingText { LPCWSTR en, cn; };
struct SettingEntry {
	UINT command;
	SettingText detail{};
	SettingText action{};
};

// Choose actions by their effect. The menu provides localized labels and the live command state.
constexpr SettingEntry appearanceSettings[] = {
	{IDM_VIEW_STYLE_THEME_SYSTEM, {L"Applies to the editor and its dialogs.", L"同时应用到编辑器和弹窗。"}},
	{IDM_LANG_USER_DEFAULT}, {IDM_PERSONAL_MENU_LAYOUT}, {IDM_VIEW_MENU},
	{IDM_VIEW_TOOLBAR}, {IDM_VIEW_CUSTOMIZE_TOOLBAR, {}, {L"Customize…", L"自定义…"}}, {IDM_VIEW_AUTO_SCALE_TOOLBAR},
	{IDM_VIEW_USE_LARGE_TOOLBAR, {L"Each click cycles through 100%, 150% and 200%.", L"每次点击在 100%、150% 和 200% 三档之间循环。"}, {L"Cycle Size", L"切换大小"}},
	{IDM_VIEW_STATUSBAR},
};
constexpr SettingEntry displaySettings[] = {
	{IDM_VIEW_DEFAULT_CODE_FONT, {}, {L"Choose Font…", L"选择字体…"}}, {IDM_VIEW_DEFAULT_TEXT_FONT, {}, {L"Choose Font…", L"选择字体…"}},
	{IDM_VIEW_LINENUMBERS}, {IDM_VIEW_MARGIN}, {IDM_VIEW_CHANGE_HISTORY_MARKER}, {IDM_VIEW_SHOW_FOLDING},
	{IDM_VIEW_WORDWRAP}, {IDM_VIEW_WORDWRAPSETTINGS, {L"Adjust wrapped lines and their indentation.", L"调整折行方式以及折行后的缩进。"}, {L"Configure…", L"设置…"}},
	{IDM_VIEW_LONGLINEMARKER}, {IDM_VIEW_LONGLINESETTINGS, {L"Set the column and appearance of the long-line guide.", L"调整长行标记的列位置和显示样式。"}, {L"Configure…", L"设置…"}},
	{IDM_VIEW_SHOWINDENTGUIDES}, {IDM_VIEW_SHOWWHITESPACE}, {IDM_VIEW_SHOWEOLS},
	{IDM_VIEW_WORDWRAPSYMBOLS, {L"Visible when word wrap is on.", L"仅在启用自动换行时显示。"}},
	{IDM_VIEW_UNICODE_CONTROL_CHAR}, {IDM_VIEW_SCROLLPASTLASTLINE_ONE}, {IDM_VIEW_HIGHLIGHTCURRENTLINE_NONE},
	{IDM_VIEW_HIGHLIGHTCURRENTLINE_SUBLINE, {L"Highlight only the wrapped part of the current line.", L"当前行折行时，只高亮光标所在的折行。"}},
	{IDM_VIEW_MATCHBRACES}, {IDM_VIEW_HIGHLIGHTCURRENT_BLOCK},
	{IDM_VIEW_MARKOCCURRENCES_OFF}, {IDM_VIEW_MARKOCCURRENCES_CASE}, {IDM_VIEW_MARKOCCURRENCES_WORD}, {IDM_VIEW_MARKOCCURRENCES_BOOKMARK},
	{IDM_VIEW_SHOWCALLTIP_OFF}, {IDM_VIEW_CARET_STYLE_BLOCK}, {IDM_VIEW_CARET_STYLE_BLOCK_OVR}, {IDM_VIEW_CARET_STYLE_NOBLINK}, {IDM_VIEW_CARET_STYLE_SELECTION},
};
constexpr SettingEntry editingSettings[] = {
	{IDM_VIEW_AUTOCOMPLETION_SETTINGS, {}, {L"Configure…", L"设置…"}},
	{IDM_VIEW_AUTOCOMPLETION_IGNORECASE}, {IDM_SET_LATEX_INPUT_METHOD},
	{IDM_SET_MULTIPLE_SELECTION}, {IDM_LINE_SELECTION_MODE_NONE}, {IDM_SET_UNDO_REDO_SELECTION},
	{IDM_SET_SELECTIONASFINDTEXT}, {IDM_SET_PASTEBUFFERASFINDTEXT}, {IDM_PERSONAL_SEARCH},
	{IDM_VIEW_TABSASSPACES, {L"Affects tabs typed in the active document.", L"影响在当前文档中输入的制表符。"}},
	{IDM_VIEW_TABSETTINGS, {L"Adjust tab width and indentation.", L"调整制表符宽度和缩进。"}, {L"Configure…", L"设置…"}},
};
constexpr SettingEntry fileSettings[] = {
	{IDM_ENCODING_SETDEFAULT, {L"Encoding for new files and encoding detection when opening files.", L"设置新文件编码和打开文件时的编码识别方式。"}, {L"Configure…", L"设置…"}},
	{IDM_LINEENDINGS_SETDEFAULT, {L"Line endings for new files and mixed-ending detection.", L"设置新文件的换行符以及混合换行符提示。"}, {L"Configure…", L"设置…"}},
	{IDM_VIEW_CHANGENOTIFY, {L"Choose how this file responds to changes on disk.", L"设置当前文件遇到磁盘上的改动时如何处理。"}, {L"Configure…", L"设置…"}},
	{IDM_SET_FILE_AUTOSAVE, {}, {L"Configure…", L"设置…"}},
	{IDM_VIEW_NOSAVERECENT}, {IDM_VIEW_NOSAVEFINDREPL}, {IDM_VIEW_SAVEBEFORERUNNINGTOOLS},
	{IDM_VIEW_SAVESETTINGS}, {IDM_CLOSE_BACKUP}, {IDM_PERSONAL_WEBDAV, {L"Upload backups to WebDAV after configuring the connection.", L"配置 WebDAV 连接后，退出时自动同步备份。"}},
	{IDM_PERSONAL_CONFIG_MANAGER, {L"Back up or restore settings locally or through WebDAV.", L"通过本地备份或 WebDAV 恢复配置。"}, {L"Manage…", L"管理…"}},
};
constexpr SettingEntry windowSettings[] = {
	{IDM_PERSONAL_TABS, {L"Open files in tabs in the existing window when possible.", L"打开文件时尽量复用已有窗口，以标签页显示。"}},
	{IDM_PERSONAL_HIDE_SINGLE_TAB, {L"Hide the tab bar when only one document is open.", L"仅打开一个文档时自动隐藏标签栏。"}},
	{IDM_PERSONAL_RESTORE_TABS, {L"Reopen the previous tab session on startup.", L"启动时自动恢复上次打开的标签页。"}},
	{IDM_VIEW_REUSEWINDOW}, {IDM_VIEW_SINGLEFILEINSTANCE}, {IDM_VIEW_ALWAYSONTOP}, {IDM_VIEW_MINTOTRAY},
	{IDM_VIEW_STICKY_WINDOW_POSITION}, {IDM_VIEW_SHOWFILENAMEONLY}, {IDM_VIEW_NOESCFUNC},
	{IDM_VIEW_FULLSCREEN_ON_START}, {IDM_VIEW_FULLSCREEN_HIDE_TITLE},
};
constexpr SettingEntry advancedSettings[] = {
	{IDM_SET_RENDER_TECH_GDI}, {IDM_VIEW_FONTQUALITY_DEFAULT}, {IDM_SET_RTL_LAYOUT_EDIT},
	{IDM_SET_RTL_LAYOUT_OTHER}, {IDM_SET_BIDIRECTIONAL_NONE}, {IDM_SET_USE_INLINE_IME},
	{IDM_SET_OPEN_FOLDER_MATEPATH}, {IDM_SET_SYSTEM_INTEGRATION, {}, {L"Configure…", L"设置…"}},
};

struct SettingsPage {
	SettingText name;
	const SettingEntry *items;
	size_t count;
};
constexpr SettingsPage pages[] = {
	{{L"Appearance", L"外观"}, appearanceSettings, COUNTOF(appearanceSettings)},
	{{L"Editor Display", L"编辑区显示"}, displaySettings, COUNTOF(displaySettings)},
	{{L"Editing", L"编辑"}, editingSettings, COUNTOF(editingSettings)},
	{{L"Files and Backup", L"文件与备份"}, fileSettings, COUNTOF(fileSettings)},
	{{L"Windows and Tabs", L"窗口与标签页"}, windowSettings, COUNTOF(windowSettings)},
	{{L"Advanced", L"高级"}, advancedSettings, COUNTOF(advancedSettings)},
};

static const SettingEntry *Settings_Entry(UINT command) noexcept {
	const auto *choice = Settings_GetChoice(command);
	for (const auto &page : pages) {
		for (size_t i = 0; i < page.count; ++i) {
			const auto &entry = page.items[i];
			if (entry.command == command || (choice && Settings_GetChoice(entry.command) == choice)) return &entry;
		}
	}
	return nullptr;
}

static HMENU Settings_CreatePages(HWND tree, bool chinese) {
	const HMENU root = CreateMenu();
	const HMENU source = MenuLayout_Create(g_hInstance, true);
	if (!root || !source) {
		if (root) DestroyMenu(root);
		if (source) DestroyMenu(source);
		return nullptr;
	}
	for (const auto &page : pages) {
		const HMENU group = CreatePopupMenu();
		if (!group) continue;
		for (size_t i = 0; i < page.count; ++i) {
			const UINT command = page.items[i].command;
			const auto *choice = Settings_GetChoice(command);
			const auto append = [&](UINT id) {
				WCHAR label[256]{};
				if (GetMenuStringW(source, id, label, COUNTOF(label), MF_BYCOMMAND)) AppendMenuW(group, MF_STRING, id, label);
			};
			if (choice == &themeChoice) {
				for (UINT id : {IDM_VIEW_STYLE_THEME_SYSTEM, IDM_VIEW_STYLE_THEME_LIGHT, IDM_VIEW_STYLE_THEME_DARK, IDM_STYLE_SOLARIZED_LIGHT,
					IDM_STYLE_TANGO_WARM_DARK, IDM_STYLE_GRUVBOX_LIGHT, IDM_STYLE_GRUVBOX_DARK,
					IDM_STYLE_GITHUB_LIGHT, IDM_STYLE_ONE_DARK}) append(id);
			} else if (choice) {
				for (UINT id = choice->first; id <= choice->last; ++id) append(id);
			} else append(command);
		}
		WCHAR label[96]{};
		lstrcpynW(label, chinese ? page.name.cn : page.name.en, COUNTOF(label));
		if (AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(group), label)) Settings_AddCategory(tree, group, label);
		else DestroyMenu(group);
	}
	DestroyMenu(source);
	return root;
}

// Commands that can change in place while a native popup is tracking the mouse.
bool SettingsDialog_KeepMenuOpen(UINT command) noexcept {
	// Radio/check choices and simple switches apply in place, so the tracked
	// popup can stay open. Menu visibility, always-on-top and the interface
	// language need the menu to close before the window is rebuilt.
	if (command >= IDM_LANG_USER_DEFAULT && command <= IDM_LANG_LAST_LANGUAGE) return false;
	if (command == IDM_VIEW_MENU || command == IDM_VIEW_ALWAYSONTOP) return false;
	if (Settings_GetChoice(command)) return true;
	switch (command) {
	case IDM_PERSONAL_MENU_LAYOUT:
	case IDM_PERSONAL_TABS:
	case IDM_PERSONAL_HIDE_SINGLE_TAB:
	case IDM_PERSONAL_RESTORE_TABS:
		return true;
	default:
		return Settings_IsSwitch(command);
	}
}

static void Settings_DrawChoice(const DRAWITEMSTRUCT *item) noexcept {
	const bool dark = PersonalTheme_IsDark();
	const bool selected = (item->itemState & ODS_SELECTED) != 0;
	const bool field = (item->itemState & ODS_COMBOBOXEDIT) != 0;
	const auto colors = PersonalTheme_DialogColors();
	const COLORREF background = selected && !field
		? (dark ? RGB(65, 65, 65) : GetSysColor(COLOR_HIGHLIGHT)) : colors.field;
	COLORREF text = selected && !field && !dark ? GetSysColor(COLOR_HIGHLIGHTTEXT) : colors.text;
	SetDCBrushColor(item->hDC, background);
	FillRect(item->hDC, &item->rcItem, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
	if (item->itemID == UINT(-1)) return;
	const auto command = static_cast<UINT>(SendMessageW(item->hwndItem, CB_GETITEMDATA, item->itemID, 0));
	const UINT state = GetMenuState(*settingsMainMenu, command, MF_BYCOMMAND);
	if (state == UINT(-1) || (state & (MF_DISABLED | MF_GRAYED))) text = Chrome_MixColor(text, background, 48);
	WCHAR label[256]{};
	SendMessageW(item->hwndItem, CB_GETLBTEXT, item->itemID, reinterpret_cast<LPARAM>(label));
	RECT bounds = item->rcItem;
	InflateRect(&bounds, -4, 0);
	SetBkMode(item->hDC, TRANSPARENT);
	SetTextColor(item->hDC, text);
	DrawTextW(item->hDC, label, -1, &bounds, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
	if ((item->itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS) DrawFocusRect(item->hDC, &bounds);
}

static LRESULT CALLBACK Settings_TreeProc(HWND tree, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) noexcept {
	if (message == WM_ERASEBKGND) {
		const HDC dc = reinterpret_cast<HDC>(wParam);
		RECT rc{};
		GetClientRect(tree, &rc);
		SetDCBrushColor(dc, PersonalTheme_DialogColors().field);
		FillRect(dc, &rc, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		return 1;
	}
	if (message == WM_NCDESTROY) RemoveWindowSubclass(tree, Settings_TreeProc, id);
	return DefSubclassProc(tree, message, wParam, lParam);
}

static void Settings_ApplyTheme(HWND dialog) {
	const bool dark = PersonalTheme_IsDark();
	DarkMode_SetDarkTitleBar(dialog, dark);
	const HWND tree = GetDlgItem(dialog, IDC_SETTINGS_TREE);
	DarkMode_SetDarkTitleBar(tree, dark);
	SetWindowTheme(tree, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	const HWND form = GetDlgItem(dialog, IDC_SETTINGS_FORM);
	DarkMode_SetDarkTitleBar(form, dark);
	SetWindowTheme(form, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	for (HWND control = GetWindow(form, GW_CHILD); control; control = GetWindow(control, GW_HWNDNEXT)) {
		WCHAR windowClass[16]{};
		GetClassNameW(control, windowClass, COUNTOF(windowClass));
		DarkMode_SetDarkTitleBar(control, dark);
		SetWindowTheme(control, dark ? (StrCaseEqual(windowClass, WC_COMBOBOXW) ? L"DarkMode_CFD" : L"DarkMode_Explorer") : nullptr, nullptr);
	}
	for (int id : {IDC_RESET_ALL, IDC_SETTINGS_RESET_CATEGORY, IDCANCEL}) {
		SetWindowTheme(GetDlgItem(dialog, id), dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	}
	RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

static void Settings_DrawCategory(const DRAWITEMSTRUCT *item) {
	const bool dark = PersonalTheme_IsDark();
	const auto colors = PersonalTheme_DialogColors();
	const bool selected = (item->itemState & ODS_SELECTED) != 0;
	const COLORREF background = selected
		? (dark ? RGB(54, 54, 54) : RGB(228, 236, 248))
		: colors.field;
	const HBRUSH brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
	SetDCBrushColor(item->hDC, background);
	FillRect(item->hDC, &item->rcItem, brush);
	const UINT dpi = GetWindowDPI(item->hwndItem);
	if (selected) {
		const COLORREF accent = dark ? RGB(76, 154, 255) : GetSysColor(COLOR_HIGHLIGHT);
		const int barWidth = std::max(3, MulDiv(3, dpi, USER_DEFAULT_SCREEN_DPI));
		const int vPad = MulDiv(5, dpi, USER_DEFAULT_SCREEN_DPI);
		RECT bar{item->rcItem.left, item->rcItem.top + vPad, item->rcItem.left + barWidth, item->rcItem.bottom - vPad};
		SetDCBrushColor(item->hDC, accent);
		FillRect(item->hDC, &bar, brush);
	}
	WCHAR text[128]{};
	if (SendMessageW(item->hwndItem, LB_GETTEXT, item->itemID, reinterpret_cast<LPARAM>(text)) < 0) return;
	RECT rect = item->rcItem;
	rect.left += MulDiv(16, dpi, USER_DEFAULT_SCREEN_DPI);
	SetBkMode(item->hDC, TRANSPARENT);
	SetTextColor(item->hDC, selected && dark ? RGB(255, 255, 255) : colors.text);
	HGDIOBJ oldFont = SelectObject(item->hDC, reinterpret_cast<HFONT>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0)));
	DrawTextW(item->hDC, text, -1, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
	SelectObject(item->hDC, oldFont);
}

constexpr UINT SettingsSearchTimer = 1;
constexpr int SettingsCombo = 1001;

static void Settings_ScrollTo(HWND form, int position) {
	const int before = GetScrollPos(form, SB_VERT);
	SCROLLINFO info{sizeof(info), SIF_POS};
	info.nPos = position;
	const int after = SetScrollInfo(form, SB_VERT, &info, TRUE);
	if (before == after) return;

	struct ChildPosition { HWND window; POINT point; };
	std::vector<ChildPosition> positions;
	for (HWND child = GetWindow(form, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
		RECT bounds{};
		GetWindowRect(child, &bounds);
		MapWindowPoints(nullptr, form, reinterpret_cast<POINT *>(&bounds), 2);
		positions.push_back({child, {bounds.left, bounds.top + before - after}});
	}
	constexpr UINT flags = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS;
	HDWP batch = BeginDeferWindowPos(static_cast<int>(positions.size()));
	for (const auto &child : positions) {
		if (batch) batch = DeferWindowPos(batch, child.window, nullptr, child.point.x, child.point.y, 0, 0, flags);
	}
	if (!batch || !EndDeferWindowPos(batch)) {
		for (const auto &child : positions) SetWindowPos(child.window, nullptr, child.point.x, child.point.y, 0, 0, flags);
	}
	RedrawWindow(form, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

static void Settings_EnsureVisible(HWND form, HWND child) {
	if (GetParent(child) != form) return;
	RECT area{}, bounds{};
	GetClientRect(form, &area);
	GetWindowRect(child, &bounds);
	MapWindowPoints(nullptr, form, reinterpret_cast<POINT *>(&bounds), 2);
	const int delta = bounds.top < 0 ? bounds.top : max(0L, bounds.bottom - area.bottom);
	if (delta) Settings_ScrollTo(form, GetScrollPos(form, SB_VERT) + delta);
}

static void Settings_Refresh(HWND dialog);
static void Settings_Invoke(HWND dialog, UINT command) noexcept;

static LRESULT CALLBACK Settings_FormProc(HWND form, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR) {
	if (message == WM_NCDESTROY) {
		RemoveWindowSubclass(form, Settings_FormProc, id);
		return DefSubclassProc(form, message, wParam, lParam);
	}
	if (message == WM_CONTEXTMENU) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		if (point.x == -1 && point.y == -1) GetCursorPos(&point);
		POINT client = point;
		ScreenToClient(form, &client);
		const HWND control = ChildWindowFromPointEx(form, client, CWP_SKIPINVISIBLE | CWP_SKIPTRANSPARENT);
		if (!control || control == form) return 0;
		UINT command = static_cast<UINT>(GetDlgCtrlID(control));
		UINT resetCommand = command;
		if (command == SettingsCombo) {
			const LRESULT index = SendMessageW(control, CB_GETCURSEL, 0, 0);
			if (index < 0) return 0;
			const UINT current = static_cast<UINT>(SendMessageW(control, CB_GETITEMDATA, index, 0));
			const SettingsChoice *choice = Settings_GetChoice(current);
			if (!choice || !choice->defaultCommand || choice->defaultCommand == current) return 0;
			resetCommand = choice->defaultCommand;
		} else {
			const ToggleDefault *defaultValue = ToggleFor(command);
			if (!defaultValue) return 0;
			const UINT state = GetMenuState(*settingsMainMenu, command, MF_BYCOMMAND);
			if (state == UINT(-1) || defaultValue->checked == ((state & MF_CHECKED) != 0)) return 0;
		}
		HMENU menu = CreatePopupMenu();
		if (!menu) return 0;
		AppendMenuW(menu, MF_STRING, 1, Settings_IsChinese() ? L"恢复默认" : L"Reset to default");
		const UINT selected = TrackPopupMenu(menu,
			TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x, point.y, 0, form, nullptr);
		DestroyMenu(menu);
		if (selected == 1) {
			Settings_Invoke(GetParent(form), resetCommand);
			Settings_Refresh(GetParent(form));
		}
		return 0;
	}
	if (message == WM_COMMAND) return SendMessageW(GetParent(form), message, wParam, lParam);
	if (message == WM_MEASUREITEM && wParam == SettingsCombo) {
		reinterpret_cast<MEASUREITEMSTRUCT *>(lParam)->itemHeight = MulDiv(21, GetWindowDPI(form), USER_DEFAULT_SCREEN_DPI);
		return TRUE;
	}
	if (message == WM_DRAWITEM && wParam == SettingsCombo) {
		Settings_DrawChoice(reinterpret_cast<const DRAWITEMSTRUCT *>(lParam));
		return TRUE;
	}
	if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX
		|| message == WM_CTLCOLORBTN) {
		const HDC dc = reinterpret_cast<HDC>(wParam);
		const auto colors = PersonalTheme_DialogColors();
		const bool field = message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX;
		const COLORREF bg = field ? colors.field : colors.panel;
		const bool isDetail = message == WM_CTLCOLORSTATIC
			&& GetWindowLongPtrW(reinterpret_cast<HWND>(lParam), GWLP_USERDATA) == 1;
		SetTextColor(dc, isDetail ? Chrome_MixColor(colors.panel, colors.text, 66) : colors.text);
		SetBkColor(dc, bg);
		SetDCBrushColor(dc, bg);
		return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
	}
	if (message == WM_ERASEBKGND) return TRUE;
	if (message == WM_PAINT || message == WM_PRINTCLIENT) {
		PAINTSTRUCT paint{};
		const HDC dc = message == WM_PAINT ? BeginPaint(form, &paint) : reinterpret_cast<HDC>(wParam);
		RECT area{};
		GetClientRect(form, &area);
		SetDCBrushColor(dc, PersonalTheme_DialogColors().panel);
		FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		if (message == WM_PAINT) EndPaint(form, &paint);
		return 0;
	}
	if (message == WM_VSCROLL || message == WM_MOUSEWHEEL) {
		SCROLLINFO info{sizeof(info), SIF_ALL};
		GetScrollInfo(form, SB_VERT, &info);
		const int step = MulDiv(23, GetWindowDPI(form), USER_DEFAULT_SCREEN_DPI);
		if (message == WM_MOUSEWHEEL) {
			UINT lines = 3;
			SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
			const int amount = lines == WHEEL_PAGESCROLL ? static_cast<int>(info.nPage) : step * static_cast<int>(lines);
			const int combined = amount * GET_WHEEL_DELTA_WPARAM(wParam) + static_cast<int>(GetWindowLongPtrW(form, GWLP_USERDATA));
			info.nPos -= combined / WHEEL_DELTA;
			SetWindowLongPtrW(form, GWLP_USERDATA, combined % WHEEL_DELTA);
		} else switch (LOWORD(wParam)) {
		case SB_LINEUP: info.nPos -= step; break;
		case SB_LINEDOWN: info.nPos += step; break;
		case SB_PAGEUP: info.nPos -= info.nPage; break;
		case SB_PAGEDOWN: info.nPos += info.nPage; break;
		case SB_THUMBTRACK: info.nPos = info.nTrackPos; break;
		case SB_THUMBPOSITION: info.nPos = HIWORD(wParam); break;
		case SB_TOP: info.nPos = info.nMin; break;
		case SB_BOTTOM: info.nPos = info.nMax; break;
		}
		Settings_ScrollTo(form, info.nPos);
		return 0;
	}
	return DefSubclassProc(form, message, wParam, lParam);
}

struct SettingsForm {
	HWND form;
	HFONT font;
	int width, height, padding, rowHeight;
	bool chinese;
	int rows = 0;

	HWND Add(LPCWSTR windowClass, LPCWSTR label, DWORD style, int id, int x, int w, int h) const {
		const HWND control = CreateWindowExW(0, windowClass, label, WS_CHILD | WS_VISIBLE | style,
			x, height, w, h, form, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_hInstance, nullptr);
		SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
		return control;
	}
};

static void Settings_Refresh(HWND dialog) {
	MsgInitMenu(GetWindow(dialog, GW_OWNER), reinterpret_cast<WPARAM>(*settingsMainMenu), 0);
	for (HWND field = GetWindow(GetDlgItem(dialog, IDC_SETTINGS_FORM), GW_CHILD); field; field = GetWindow(field, GW_HWNDNEXT)) {
		const int id = GetDlgCtrlID(field);
		if (id == SettingsCombo) {
			const LRESULT count = SendMessageW(field, CB_GETCOUNT, 0, 0);
			LRESULT selected = -1;
			bool enabled = false;
			for (LRESULT index = 0; index < count; ++index) {
				const UINT command = static_cast<UINT>(SendMessageW(field, CB_GETITEMDATA, index, 0));
				const UINT state = GetMenuState(*settingsMainMenu, command, MF_BYCOMMAND);
				if (state == UINT(-1)) continue;
				enabled |= !(state & (MF_DISABLED | MF_GRAYED));
				if (state & MF_CHECKED) selected = index;
			}
			SendMessageW(field, CB_SETCURSEL, selected, 0);
			EnableWindow(field, enabled);
		} else if (id >= 40000) {
			const UINT command = id;
			const UINT state = GetMenuState(*settingsMainMenu, command, MF_BYCOMMAND);
			const bool enabled = state != UINT(-1) && !(state & (MF_DISABLED | MF_GRAYED));
			EnableWindow(field, enabled);
			if (Settings_IsSwitch(command)) {
				SendMessageW(field, BM_SETCHECK, enabled && (state & MF_CHECKED) ? BST_CHECKED : BST_UNCHECKED, 0);
			}
		}
	}
}

static void Settings_Invoke(HWND dialog, UINT command) noexcept {
	const HWND source = Dialog_SetCommandSource(dialog);
	SendWMCommand(GetWindow(dialog, GW_OWNER), command);
	Dialog_SetCommandSource(source);
}

static bool Settings_RequiresRestart(UINT command) noexcept {
	return (command >= IDM_LANG_USER_DEFAULT && command <= IDM_LANG_CHINESE_SIMPLIFIED)
		|| (command >= IDM_SET_RENDER_TECH_GDI && command <= IDM_SET_RENDER_TECH_D3D);
}

static void Settings_AddRows(SettingsForm &layout, HMENU menu, LPCWSTR query, LPCWSTR title) {
	std::vector<const SettingsChoice *> drawn;
	for (int index = 0; index < GetMenuItemCount(menu); ++index) {
		WCHAR label[512]{};
		if (!GetMenuStringW(menu, index, label, COUNTOF(label), MF_BYPOSITION)) continue;
		Settings_CleanLabel(label);
		if (const HMENU child = GetSubMenu(menu, index)) {
			if (*query) Settings_AddRows(layout, child, query, label);
			continue;
		}
		const UINT command = GetMenuItemID(menu, index);
		const auto *entry = Settings_Entry(command);
		if (!entry) continue;
		const LPCWSTR detail = layout.chinese ? entry->detail.cn : entry->detail.en;
		const bool matchesDetail = *query && detail && StrStrIW(detail, query);
		const int controlWidth = layout.width - layout.padding * 2;
		if (const SettingsChoice *choice = Settings_GetChoice(command)) {
			if (std::find(drawn.begin(), drawn.end(), choice) != drawn.end()) continue;
			drawn.push_back(choice);
			std::wstring fieldName = layout.chinese ? choice->chinese : choice->english;
			if (Settings_RequiresRestart(command)) fieldName += layout.chinese ? L"（需重启）" : L" (restart required)";
			bool matches = !*query || matchesDetail || StrStrIW(fieldName.c_str(), query) || StrStrIW(title, query);
			std::vector<std::pair<UINT, std::wstring>> options;
			for (int i = 0; i < GetMenuItemCount(menu); ++i) {
				const UINT option = GetMenuItemID(menu, i);
				if (Settings_GetChoice(option) != choice) continue;
				WCHAR optionName[256]{};
				GetMenuStringW(menu, i, optionName, COUNTOF(optionName), MF_BYPOSITION);
				Settings_CleanLabel(optionName);
				matches |= StrStrIW(optionName, query) != nullptr;
				options.emplace_back(option, optionName);
			}
			if (!matches || options.empty()) continue;
			const int labelWidth = controlWidth / 3;
			layout.Add(WC_STATICW, fieldName.c_str(), SS_CENTERIMAGE, 0, layout.padding, labelWidth, layout.rowHeight);
			const HWND combo = layout.Add(WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
				SettingsCombo, layout.padding + labelWidth, controlWidth - labelWidth, layout.rowHeight * 9);
			RECT field{};
			GetWindowRect(combo, &field);
			SetWindowPos(combo, nullptr, layout.padding + labelWidth,
				layout.height + max(0L, (layout.rowHeight - (field.bottom - field.top)) / 2), 0, 0,
				SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
			for (const auto &[option, name] : options) {
				const LRESULT item = SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
				if (item >= 0) SendMessageW(combo, CB_SETITEMDATA, item, option);
			}
		} else {
			if (*query && !matchesDetail && !StrStrIW(label, query) && !StrStrIW(title, query)) continue;
			const bool isSwitch = Settings_IsSwitch(command);
			const int buttonWidth = controlWidth / 3;
			const int labelWidth = isSwitch ? controlWidth : controlWidth - buttonWidth;
			if (isSwitch) {
				layout.Add(WC_BUTTONW, label, WS_TABSTOP | BS_AUTOCHECKBOX, command,
					layout.padding, labelWidth, layout.rowHeight);
			} else {
				const LPCWSTR action = layout.chinese ? entry->action.cn : entry->action.en;
				layout.Add(WC_STATICW, label, SS_CENTERIMAGE | SS_ENDELLIPSIS, 0, layout.padding, labelWidth, layout.rowHeight);
				layout.Add(WC_BUTTONW, action ? action : (layout.chinese ? L"打开…" : L"Open…"), WS_TABSTOP | BS_PUSHBUTTON,
					command, layout.padding + labelWidth, buttonWidth, layout.rowHeight);
			}
		}
		layout.height += layout.rowHeight;
		++layout.rows;
		LPCWSTR numberLabel = nullptr;
		int numberValue = 0;
		int numberId = 0;
		if (command == IDM_VIEW_TABSETTINGS) {
			numberLabel = layout.chinese ? L"制表符宽度" : L"Tab width";
			numberValue = SciCall_GetTabWidth();
			numberId = IDC_SETTINGS_TAB_WIDTH;
		} else if (command == IDM_SET_FILE_AUTOSAVE) {
			numberLabel = layout.chinese ? L"自动保存间隔（秒）" : L"Auto save interval (seconds)";
			numberValue = static_cast<int>(dwAutoSavePeriod / 1000);
			numberId = IDC_SETTINGS_AUTOSAVE_PERIOD;
		} else if (command == IDM_VIEW_LONGLINESETTINGS) {
			numberLabel = layout.chinese ? L"长行列数" : L"Long line column";
			numberValue = fvCurFile.iLongLinesLimit;
			numberId = IDC_SETTINGS_LONGLINE_LIMIT;
		} else if (command == IDM_EDIT_COLUMNWRAP) {
			numberLabel = layout.chinese ? L"列宽" : L"Column";
			numberValue = iWrapColumn;
			numberId = IDC_SETTINGS_COLUMN_WRAP;
		}
		if (numberLabel) {
			const int labelWidth = controlWidth / 3;
			layout.Add(WC_STATICW, numberLabel, SS_CENTERIMAGE, 0, layout.padding, labelWidth, layout.rowHeight);
			WCHAR numberText[16]{};
			swprintf_s(numberText, L"%d", numberValue);
			layout.Add(WC_EDITW, numberText, WS_TABSTOP | ES_NUMBER, numberId,
				layout.padding + labelWidth, controlWidth - labelWidth, layout.rowHeight);
			layout.height += layout.rowHeight + layout.padding;
		}
		const bool isSwitch = !Settings_GetChoice(command) && Settings_IsSwitch(command);
		if (detail) {
			const int inset = isSwitch ? MulDiv(20, GetWindowDPI(layout.form), USER_DEFAULT_SCREEN_DPI) : 0;
			const HDC dc = GetDC(layout.form);
			RECT bounds{0, 0, controlWidth - inset, 0};
			const HGDIOBJ old = SelectObject(dc, layout.font);
			DrawTextW(dc, detail, -1, &bounds, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
			SelectObject(dc, old);
			ReleaseDC(layout.form, dc);
			const HWND detailCtrl = layout.Add(WC_STATICW, detail, SS_NOPREFIX, 0, layout.padding + inset, controlWidth - inset, bounds.bottom);
			if (detailCtrl) SetWindowLongPtrW(detailCtrl, GWLP_USERDATA, 1);
			layout.height += bounds.bottom;
		}
		layout.height += layout.padding;
	}
}

static void Settings_Fill(HWND dialog) {
	const HWND tree = GetDlgItem(dialog, IDC_SETTINGS_TREE);
	const HWND form = GetDlgItem(dialog, IDC_SETTINGS_FORM);
	WCHAR title[256]{}, query[128]{};
	GetDlgItemTextW(dialog, IDC_SETTINGS_QUERY, query, COUNTOF(query));
	const int selection = static_cast<int>(SendMessageW(tree, LB_GETCURSEL, 0, 0));
	const HMENU category = Settings_Category(tree, selection, title, COUNTOF(title));
	SendMessageW(form, WM_SETREDRAW, FALSE, 0);
	while (HWND child = GetWindow(form, GW_CHILD)) DestroyWindow(child);
	RECT area{}, units{0, 0, 6, 17};
	GetClientRect(form, &area);
	MapDialogRect(dialog, &units);
	SettingsForm layout{form, reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)),
		area.right, units.right, units.right, units.bottom, Settings_IsChinese()};
	if (*query) {
		const int count = static_cast<int>(SendMessageW(tree, LB_GETCOUNT, 0, 0));
		for (int index = 0; index < count; ++index) {
			const HMENU menu = Settings_Category(tree, index, title, COUNTOF(title));
			if (menu) Settings_AddRows(layout, menu, query, title);
		}
		WCHAR heading[64]{};
		swprintf_s(heading, layout.chinese ? L"搜索结果（%d 项）" : L"Search results (%d)", layout.rows);
		SetDlgItemTextW(dialog, IDC_SETTINGS_HEADING, heading);
	} else {
		SetDlgItemTextW(dialog, IDC_SETTINGS_HEADING, title);
		Settings_AddRows(layout, category, query, title);
	}
	if (layout.height == layout.padding) {
		layout.Add(WC_STATICW, layout.chinese ? L"没有找到匹配的设置。" : L"No matching settings.",
			SS_CENTERIMAGE, 0, layout.padding, layout.width - layout.padding * 2, layout.rowHeight);
	}
	SCROLLINFO scroll{sizeof(scroll), SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL, 0,
		layout.height, static_cast<UINT>(area.bottom), 0, 0};
	SetScrollInfo(form, SB_VERT, &scroll, TRUE);
	SetWindowLongPtrW(form, GWLP_USERDATA, 0);
	bool canReset = false;
	if (!*query) {
		const int count = GetMenuItemCount(category);
		for (int index = 0; index < count && !canReset; ++index) {
			const UINT command = GetMenuItemID(category, index);
			canReset = ToggleFor(command) != nullptr;
			if (!canReset) {
				const SettingsChoice *choice = Settings_GetChoice(command);
				canReset = choice && choice->defaultCommand && command == choice->first;
			}
		}
	}
	EnableWindow(GetDlgItem(dialog, IDC_SETTINGS_RESET_CATEGORY), canReset);
	SendMessageW(form, WM_SETREDRAW, TRUE, 0);
	Settings_Refresh(dialog);
	Settings_ApplyTheme(dialog);
}

static void Settings_ResetCategory(HWND dialog, HMENU menu) {
	for (int index = 0; index < GetMenuItemCount(menu); ++index) {
		if (HMENU child = GetSubMenu(menu, index)) {
			Settings_ResetCategory(dialog, child);
			continue;
		}
		const UINT command = GetMenuItemID(menu, index);
		if (const auto *setting = ToggleFor(command)) {
			MsgInitMenu(GetWindow(dialog, GW_OWNER), reinterpret_cast<WPARAM>(*settingsMainMenu), 0);
			const UINT state = GetMenuState(*settingsMainMenu, command, MF_BYCOMMAND);
			if (state != UINT(-1) && !(state & (MF_DISABLED | MF_GRAYED)) && setting->checked != ((state & MF_CHECKED) != 0)) {
				Settings_Invoke(dialog, command);
			}
		} else if (const SettingsChoice *choice = Settings_GetChoice(command)) {
			if (choice->defaultCommand && command == choice->first) {
				MsgInitMenu(GetWindow(dialog, GW_OWNER), reinterpret_cast<WPARAM>(*settingsMainMenu), 0);
				const UINT state = GetMenuState(*settingsMainMenu, choice->defaultCommand, MF_BYCOMMAND);
				if (state != UINT(-1) && !(state & (MF_DISABLED | MF_GRAYED)) && !(state & MF_CHECKED)) {
					Settings_Invoke(dialog, choice->defaultCommand);
				}
			}
		}
	}
}

static void ResizeSettingsSearch(HWND dialog) noexcept {
	const HWND edit = GetDlgItem(dialog, IDC_SETTINGS_QUERY);
	RECT rect{}, label{};
	GetWindowRect(edit, &rect);
	GetWindowRect(GetDlgItem(dialog, IDC_SETTINGS_QUERY_LABEL), &label);
	MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&rect), 2);
	MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&label), 2);
	const int height = GetSingleLineEditHeight(edit);
	SetWindowPos(edit, nullptr, rect.left, label.top + (label.bottom - label.top - height) / 2,
		rect.right - rect.left, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

static int Settings_ButtonWidth(HWND dialog, int id, int minimum) noexcept {
	WCHAR text[128]{};
	GetDlgItemTextW(dialog, id, text, COUNTOF(text));
	const UINT dpi = GetWindowDPI(dialog);
	int width = MulDiv(minimum, dpi, USER_DEFAULT_SCREEN_DPI);
	if (*text) {
		HDC dc = GetDC(dialog);
		HGDIOBJ oldFont = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)));
		SIZE size{};
		if (GetTextExtentPoint32W(dc, text, lstrlenW(text), &size)) {
			width = std::max(width, static_cast<int>(size.cx) + MulDiv(28, dpi, USER_DEFAULT_SCREEN_DPI));
		}
		SelectObject(dc, oldFont);
		ReleaseDC(dialog, dc);
	}
	return width;
}

// The settings window is resizable: the tree keeps a readable width, the form
// takes the remaining space, and the action row stays pinned to the bottom.
static void Settings_Layout(HWND dialog) noexcept {
	RECT client{};
	GetClientRect(dialog, &client);
	const int clientWidth = static_cast<int>(client.right);
	const int clientHeight = static_cast<int>(client.bottom);
	const UINT dpi = GetWindowDPI(dialog);
	const int pad = MulDiv(10, dpi, USER_DEFAULT_SCREEN_DPI);
	const int gap = MulDiv(8, dpi, USER_DEFAULT_SCREEN_DPI);
	const int row = MulDiv(20, dpi, USER_DEFAULT_SCREEN_DPI);
	const int buttonHeight = MulDiv(26, dpi, USER_DEFAULT_SCREEN_DPI);
	const HWND label = GetDlgItem(dialog, IDC_SETTINGS_QUERY_LABEL);
	const HWND query = GetDlgItem(dialog, IDC_SETTINGS_QUERY);
	const HWND tree = GetDlgItem(dialog, IDC_SETTINGS_TREE);
	const HWND heading = GetDlgItem(dialog, IDC_SETTINGS_HEADING);
	const HWND form = GetDlgItem(dialog, IDC_SETTINGS_FORM);
	if (!label || !query || !tree || !heading || !form) return;
	constexpr UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;

	const int labelWidth = MulDiv(66, dpi, USER_DEFAULT_SCREEN_DPI);
	SetWindowPos(label, nullptr, pad, pad, labelWidth, row, flags);
	const int queryX = pad + labelWidth + gap;
	SetWindowPos(query, nullptr, queryX, pad,
		std::max(MulDiv(120, dpi, USER_DEFAULT_SCREEN_DPI), clientWidth - queryX - pad), row, flags);

	const int buttonY = std::max(pad + row + gap, clientHeight - pad - buttonHeight);
	const int resetWidth = Settings_ButtonWidth(dialog, IDC_RESET_ALL, 100);
	const int categoryWidth = Settings_ButtonWidth(dialog, IDC_SETTINGS_RESET_CATEGORY, 140);
	const int closeWidth = Settings_ButtonWidth(dialog, IDCANCEL, 88);
	SetWindowPos(GetDlgItem(dialog, IDC_RESET_ALL), nullptr, pad, buttonY, resetWidth, buttonHeight, flags);
	SetWindowPos(GetDlgItem(dialog, IDC_SETTINGS_RESET_CATEGORY), nullptr,
		pad + resetWidth + gap, buttonY, categoryWidth, buttonHeight, flags);
	SetWindowPos(GetDlgItem(dialog, IDCANCEL), nullptr,
		std::max(pad, clientWidth - pad - closeWidth), buttonY, closeWidth, buttonHeight, flags);

	const int contentTop = pad + row + gap;
	const int contentBottom = std::max(contentTop + MulDiv(60, dpi, USER_DEFAULT_SCREEN_DPI), buttonY - gap);
	const int treeWidth = std::clamp(clientWidth / 3,
		MulDiv(140, dpi, USER_DEFAULT_SCREEN_DPI), MulDiv(220, dpi, USER_DEFAULT_SCREEN_DPI));
	SetWindowPos(tree, nullptr, pad, contentTop, treeWidth, contentBottom - contentTop, flags);

	const int formX = pad + treeWidth + gap * 2;
	const int formWidth = std::max(MulDiv(120, dpi, USER_DEFAULT_SCREEN_DPI), clientWidth - formX - pad);
	SetWindowPos(heading, nullptr, formX, contentTop, formWidth, row, flags);
	const int formY = contentTop + row + gap;
	SetWindowPos(form, nullptr, formX, formY, formWidth,
		std::max(MulDiv(60, dpi, USER_DEFAULT_SCREEN_DPI), contentBottom - formY), flags);
	ResizeSettingsSearch(dialog);
}

static INT_PTR CALLBACK AllSettingsProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
	const HWND tree = GetDlgItem(dialog, IDC_SETTINGS_TREE);
	if (message == WM_GETMINMAXINFO) {
		auto *info = reinterpret_cast<MINMAXINFO *>(lParam);
		const UINT dpi = GetWindowDPI(dialog);
		info->ptMinTrackSize.x = MulDiv(680, dpi, USER_DEFAULT_SCREEN_DPI);
		info->ptMinTrackSize.y = MulDiv(440, dpi, USER_DEFAULT_SCREEN_DPI);
		return TRUE;
	}
	if (message == WM_TIMER && wParam == SettingsSearchTimer) {
		KillTimer(dialog, SettingsSearchTimer);
		Settings_Fill(dialog);
		return TRUE;
	}
	if (message == WM_SIZE) {
		if (wParam != SIZE_MINIMIZED && GetWindowLongPtrW(dialog, DWLP_USER)) {
			Settings_Layout(dialog);
			Settings_Fill(dialog);
		}
		return TRUE;
	}
	if (message == WM_INITDIALOG) {
		ResizeSettingsSearch(dialog);
		const bool cn = Settings_IsChinese();
		SendMessageW(GetDlgItem(dialog, IDC_SETTINGS_QUERY), EM_SETCUEBANNER, TRUE,
			reinterpret_cast<LPARAM>(cn ? L"搜索设置…" : L"Search settings…"));
		const HWND form = GetDlgItem(dialog, IDC_SETTINGS_FORM);
		SetWindowLongPtrW(form, GWL_EXSTYLE, GetWindowLongPtrW(form, GWL_EXSTYLE) | WS_EX_CONTROLPARENT);
		SetWindowSubclass(form, Settings_FormProc, 0, 0);
		if (tree) SetWindowSubclass(tree, Settings_TreeProc, 0, 0);
		if (HMENU menu = Settings_CreatePages(tree, cn)) {
			SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(menu));
			SendMessageW(tree, LB_SETCURSEL, 0, 0);
		}
		Settings_Layout(dialog);
		CenterDlgInParent(dialog);
		int savedWidth = 0, savedHeight = 0;
		const UINT initDpi = GetWindowDPI(dialog);
		const bool hasSaved = PersonalSettings_GetWindowSize(szIniFile, savedWidth, savedHeight);
		const int targetWidth = hasSaved ? std::max(savedWidth, 780) : 860;
		const int targetHeight = hasSaved ? std::max(savedHeight, 540) : 600;
		SetWindowPos(dialog, nullptr, 0, 0, MulDiv(targetWidth, initDpi, USER_DEFAULT_SCREEN_DPI),
			MulDiv(targetHeight, initDpi, USER_DEFAULT_SCREEN_DPI), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
		Settings_Fill(dialog);
		return TRUE;
	}
	if (message == WM_DPICHANGED) {
		Settings_Layout(dialog);
		Settings_Fill(dialog);
		return FALSE;
	}
	if (message == WM_NCDESTROY) {
		KillTimer(dialog, SettingsSearchTimer);
		if (const auto menu = reinterpret_cast<HMENU>(GetWindowLongPtrW(dialog, DWLP_USER))) DestroyMenu(menu);
		settingsWindow = nullptr;
		return FALSE;
	}
	if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wParam) == IDCANCEL)) {
		RECT client{};
		if (GetClientRect(dialog, &client)) {
			const UINT dpi = GetWindowDPI(dialog);
			PersonalSettings_SetWindowSize(szIniFile,
				MulDiv(static_cast<int>(client.right), USER_DEFAULT_SCREEN_DPI, dpi),
				MulDiv(static_cast<int>(client.bottom), USER_DEFAULT_SCREEN_DPI, dpi));
		}
		DestroyWindow(dialog);
		return TRUE;
	}
	if (message == WM_PAINT) {
		PAINTSTRUCT paint{};
		HDC dc = BeginPaint(dialog, &paint);
		const auto colors = PersonalTheme_DialogColors();
		RECT client{};
		GetClientRect(dialog, &client);
		SetDCBrushColor(dc, colors.panel);
		FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		if (tree) {
			RECT treeRect{};
			GetWindowRect(tree, &treeRect);
			MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&treeRect), 2);
			const int sepX = treeRect.right + MulDiv(7, GetWindowDPI(dialog), USER_DEFAULT_SCREEN_DPI);
			RECT sep{sepX, treeRect.top, sepX + 1, treeRect.bottom};
			SetDCBrushColor(dc, colors.border);
			FillRect(dc, &sep, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		}
		EndPaint(dialog, &paint);
		return TRUE;
	}
	if (message == WM_CTLCOLORLISTBOX && reinterpret_cast<HWND>(lParam) == tree) {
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
	if (message == WM_MEASUREITEM) {
		auto *measure = reinterpret_cast<MEASUREITEMSTRUCT *>(lParam);
		if (measure->CtlID == IDC_SETTINGS_TREE) {
			measure->itemHeight = MulDiv(34, GetWindowDPI(dialog), USER_DEFAULT_SCREEN_DPI);
			return TRUE;
		}
		return FALSE;
	}
	if (message == WM_DRAWITEM) {
		const auto *item = reinterpret_cast<const DRAWITEMSTRUCT *>(lParam);
		if (item->CtlID == IDC_SETTINGS_TREE) {
			Settings_DrawCategory(item);
			return TRUE;
		}
		return FALSE;
	}
	if (message == WM_NOTIFY) {
		return FALSE;
	}
	if (message != WM_COMMAND) return FALSE;
	const UINT control = LOWORD(wParam);
	if (control == IDC_SETTINGS_TREE && HIWORD(wParam) == LBN_SELCHANGE) {
		Settings_Fill(dialog);
		return TRUE;
	}
	if (control == IDC_SETTINGS_QUERY && HIWORD(wParam) == EN_CHANGE) {
		SetTimer(dialog, SettingsSearchTimer, 120, nullptr);
		return TRUE;
	}
	if (control == IDC_SETTINGS_TAB_WIDTH && HIWORD(wParam) == EN_KILLFOCUS) {
		BOOL valid = FALSE;
		const UINT width = GetDlgItemInt(dialog, IDC_SETTINGS_TAB_WIDTH, &valid, FALSE);
		if (valid && width >= 1 && width <= 256) SciCall_SetTabWidth(static_cast<int>(width));
		SetDlgItemInt(dialog, IDC_SETTINGS_TAB_WIDTH, SciCall_GetTabWidth(), FALSE);
		Settings_Refresh(dialog);
		return TRUE;
	}
	if (control == IDC_SETTINGS_AUTOSAVE_PERIOD && HIWORD(wParam) == EN_KILLFOCUS) {
		BOOL valid = FALSE;
		const UINT seconds = GetDlgItemInt(dialog, IDC_SETTINGS_AUTOSAVE_PERIOD, &valid, FALSE);
		if (valid && seconds >= 1 && seconds <= 3600) {
			dwAutoSavePeriod = seconds * 1000;
			if (iAutoSaveOption & AutoSaveOption_Periodic) AutoSave_Start(true);
		}
		SetDlgItemInt(dialog, IDC_SETTINGS_AUTOSAVE_PERIOD, static_cast<int>(dwAutoSavePeriod / 1000), FALSE);
		Settings_Refresh(dialog);
		return TRUE;
	}
	if (control == IDC_SETTINGS_LONGLINE_LIMIT && HIWORD(wParam) == EN_KILLFOCUS) {
		BOOL valid = FALSE;
		const UINT limit = GetDlgItemInt(dialog, IDC_SETTINGS_LONGLINE_LIMIT, &valid, FALSE);
		if (valid && limit <= NP2_LONG_LINE_LIMIT) {
			iLongLinesLimitG = fvCurFile.iLongLinesLimit = static_cast<int>(limit);
			SciCall_SetEdgeColumn(static_cast<int>(limit));
		}
		SetDlgItemInt(dialog, IDC_SETTINGS_LONGLINE_LIMIT, fvCurFile.iLongLinesLimit, FALSE);
		Settings_Refresh(dialog);
		return TRUE;
	}
	if (control == IDC_SETTINGS_COLUMN_WRAP && HIWORD(wParam) == EN_KILLFOCUS) {
		BOOL valid = FALSE;
		const UINT column = GetDlgItemInt(dialog, IDC_SETTINGS_COLUMN_WRAP, &valid, FALSE);
		if (valid && column >= 1 && column <= NP2_LONG_LINE_LIMIT) iWrapColumn = static_cast<int>(column);
		SetDlgItemInt(dialog, IDC_SETTINGS_COLUMN_WRAP, iWrapColumn, FALSE);
		Settings_Refresh(dialog);
		return TRUE;
	}
	const bool cn = Settings_IsChinese();
	if (control == IDC_RESET_ALL) {
		if (ShowCenteredMessageBox(dialog, cn ? L"下次启动时恢复全部默认设置？" : L"Restore all factory settings on next launch?",
			L"Notepad4", MB_YESNO | MB_DEFBUTTON2) == IDYES) {
			const bool ok = PersonalStorage_ResetSettings();
			if (ok) LoadSettings();
			Settings_Fill(dialog);
			ShowCenteredMessageBox(dialog, ok ? (cn ? L"请关闭应用后重新启动。" : L"Close and restart to apply.")
				: (cn ? L"缺少默认配置文件，未执行重置。" : L"Factory configuration files are unavailable."), L"Notepad4", MB_OK);
		}
		return TRUE;
	}
	if (control == IDC_SETTINGS_RESET_CATEGORY) {
		WCHAR title[256]{};
		const int selection = static_cast<int>(SendMessageW(tree, LB_GETCURSEL, 0, 0));
	const HMENU category = Settings_Category(tree, selection, title, COUNTOF(title));
		if (category && ShowCenteredMessageBox(dialog, cn ? L"恢复此分类中支持即时重置的开关？" : L"Reset the supported switches in this category?",
			L"Notepad4", MB_YESNO | MB_DEFBUTTON2) == IDYES) {
			Settings_ResetCategory(dialog, category);
			Settings_Fill(dialog);
		}
		return TRUE;
	}
	const HWND field = reinterpret_cast<HWND>(lParam);
	if (!field || GetParent(field) != GetDlgItem(dialog, IDC_SETTINGS_FORM)) return FALSE;
	UINT command = control;
	if (control == SettingsCombo) {
		if (HIWORD(wParam) != CBN_SELENDOK) return FALSE;
		const LRESULT row = SendMessageW(field, CB_GETCURSEL, 0, 0);
		if (row == CB_ERR) return TRUE;
		command = static_cast<UINT>(SendMessageW(field, CB_GETITEMDATA, row, 0));
	} else if (control < 40000 || HIWORD(wParam) != BN_CLICKED) return FALSE;
	const UINT state = GetMenuState(*settingsMainMenu, command, MF_BYCOMMAND);
	if (state == UINT(-1) || (state & (MF_DISABLED | MF_GRAYED))) {
		Settings_Refresh(dialog);
		return TRUE;
	}
	if (control != SettingsCombo || !(state & MF_CHECKED)) Settings_Invoke(dialog, command);
	if (IsWindow(dialog)) Settings_Refresh(dialog);
	return TRUE;
}

void SettingsDialog_Show(HWND owner, const HMENU &mainMenu) {
	if (!settingsWindow) {
		settingsMainMenu = &mainMenu;
		settingsWindow = CreateThemedDialogParam(g_hInstance, MAKEINTRESOURCEW(IDD_ALL_SETTINGS), owner, AllSettingsProc, 0);
	}
	if (settingsWindow) {
		ShowWindow(settingsWindow, SW_SHOW);
		SetForegroundWindow(settingsWindow);
	}
}

bool SettingsDialog_HandleMessage(MSG *message) noexcept {
	if (!settingsWindow || (message->hwnd != settingsWindow && !IsChild(settingsWindow, message->hwnd))) return false;
	const HWND form = GetDlgItem(settingsWindow, IDC_SETTINGS_FORM);
	if (message->message == WM_MOUSEWHEEL) {
		RECT viewport{};
		GetClientRect(form, &viewport);
		MapWindowPoints(form, nullptr, reinterpret_cast<POINT *>(&viewport), 2);
		const POINT cursor{GET_X_LPARAM(message->lParam), GET_Y_LPARAM(message->lParam)};
		const HWND focus = GetFocus();
		const bool openCombo = focus && GetDlgCtrlID(focus) == SettingsCombo && SendMessageW(focus, CB_GETDROPPEDSTATE, 0, 0);
		if (message->hwnd != form && !openCombo && PtInRect(&viewport, cursor)) {
			SendMessageW(form, WM_MOUSEWHEEL, message->wParam, message->lParam);
			return true;
		}
	}
	const bool handled = IsDialogMessageW(settingsWindow, message) != FALSE;
	if (handled && message->message == WM_KEYDOWN && message->wParam == VK_TAB && IsWindow(form)) {
		Settings_EnsureVisible(form, GetFocus());
	}
	return handled;
}

void SettingsDialog_Refresh() {
	if (settingsWindow) {
		Settings_Refresh(settingsWindow);
		Settings_ApplyTheme(settingsWindow);
	}
}
