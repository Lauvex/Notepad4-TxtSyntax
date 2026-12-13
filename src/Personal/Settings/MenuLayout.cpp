#include <windows.h>
#include <cwchar>
#include <iterator>
#include "Personal/Settings/MenuLayout.h"
#include "resource.h"

namespace {

bool ContainsCommand(HMENU menu, UINT command) noexcept {
	const int count = GetMenuItemCount(menu);
	for (int i = 0; i < count; ++i) {
		if (GetMenuItemID(menu, i) == command) {
			return true;
		}
		HMENU child = GetSubMenu(menu, i);
		if (child && ContainsCommand(child, command)) {
			return true;
		}
	}
	return false;
}

bool MoveItem(HMENU source, int index, HMENU destination, int position) noexcept {
	wchar_t label[256]{};
	MENUITEMINFOW item{sizeof(item)};
	item.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
	item.dwTypeData = label;
	item.cch = static_cast<UINT>(std::size(label) - 1);
	if (!GetMenuItemInfoW(source, index, TRUE, &item)) {
		return false;
	}
	if (!InsertMenuItemW(destination, position, TRUE, &item)) {
		return false;
	}
	RemoveMenu(source, index, MF_BYPOSITION);
	return true;
}

bool MovePopup(HMENU source, HMENU destination, UINT member, int position = -1) noexcept {
	const int count = GetMenuItemCount(source);
	for (int i = 0; i < count; ++i) {
		HMENU child = GetSubMenu(source, i);
		if (child && ContainsCommand(child, member)) {
			return MoveItem(source, i, destination, position < 0 ? GetMenuItemCount(destination) : position);
		}
	}
	return false;
}

bool MoveCommand(HMENU source, HMENU destination, UINT command) noexcept {
	const int count = GetMenuItemCount(source);
	for (int i = 0; i < count; ++i) {
		if (GetMenuItemID(source, i) == command) {
			return MoveItem(source, i, destination, GetMenuItemCount(destination));
		}
	}
	return false;
}

HMENU FindDirectPopup(HMENU source, UINT member) noexcept {
	for (int i = 0; i < GetMenuItemCount(source); ++i) {
		HMENU child = GetSubMenu(source, i);
		if (child && ContainsCommand(child, member)) return child;
	}
	return nullptr;
}

void SetLabel(HMENU menu, int position, const wchar_t *label) noexcept {
	MENUITEMINFOW item{sizeof(item)};
	item.fMask = MIIM_STRING;
	item.dwTypeData = const_cast<wchar_t *>(label);
	SetMenuItemInfoW(menu, position, TRUE, &item);
}

void RenamePopup(HMENU menu, UINT member, const wchar_t *label) noexcept {
	for (int i = 0; i < GetMenuItemCount(menu); ++i) {
		HMENU child = GetSubMenu(menu, i);
		if (child && ContainsCommand(child, member)) {
			SetLabel(menu, i, label);
			return;
		}
	}
}

void RenameCommand(HMENU menu, UINT command, const wchar_t *label) noexcept {
	MENUITEMINFOW item{sizeof(item)};
	item.fMask = MIIM_STRING;
	item.dwTypeData = const_cast<wchar_t *>(label);
	SetMenuItemInfoW(menu, command, FALSE, &item);
}

void CleanSeparators(HMENU menu) noexcept {
	bool previousSeparator = true;
	for (int i = 0; i < GetMenuItemCount(menu); ++i) {
		if (HMENU child = GetSubMenu(menu, i)) CleanSeparators(child);
		MENUITEMINFOW item{sizeof(item)};
		item.fMask = MIIM_FTYPE;
		if (!GetMenuItemInfoW(menu, i, TRUE, &item)) {
			previousSeparator = false;
			continue;
		}
		const bool separator = (item.fType & MFT_SEPARATOR) != 0;
		if (separator && previousSeparator) {
			DeleteMenu(menu, i--, MF_BYPOSITION);
		} else previousSeparator = separator;
	}
	const int count = GetMenuItemCount(menu);
	if (count > 0) {
		MENUITEMINFOW item{sizeof(item)};
		item.fMask = MIIM_FTYPE;
		if (GetMenuItemInfoW(menu, count - 1, TRUE, &item) && (item.fType & MFT_SEPARATOR)) {
			DeleteMenu(menu, count - 1, MF_BYPOSITION);
		}
	}
}

bool IsChineseMenu(HMENU menu) noexcept {
	wchar_t first[48]{};
	GetMenuStringW(menu, 0, first, static_cast<int>(std::size(first)), MF_BYPOSITION);
	for (wchar_t ch : first) {
		if (ch >= 0x2e80) {
			return true;
		}
	}
	return false;
}

void AddLayoutSwitch(HMENU settings, bool custom, bool chinese) noexcept {
	AppendMenuW(settings, MF_STRING, IDM_ALL_SETTINGS, chinese ? L"全部设置..." : L"All Settings...");
	AppendMenuW(settings, MF_STRING, IDM_PERSONAL_CONFIG_MANAGER, chinese ? L"备份与恢复..." : L"Backup and Restore...");
	AppendMenuW(settings, MF_SEPARATOR, 0, nullptr);
	HMENU features = CreatePopupMenu();
	if (features) {
		AppendMenuW(features, MF_STRING, IDM_PERSONAL_TABS, chinese ? L"多标签页" : L"Multiple Tabs");
		AppendMenuW(features, MF_STRING, IDM_PERSONAL_HIDE_SINGLE_TAB, chinese ? L"单标签时隐藏标签栏" : L"Hide Tab Bar for Single Tab");
		AppendMenuW(features, MF_STRING, IDM_PERSONAL_SEARCH, chinese ? L"全局搜索" : L"Global Search");
		AppendMenuW(features, MF_STRING, IDM_PERSONAL_RESTORE_TABS,
			chinese ? L"启动时恢复标签页" : L"Restore Tabs on Startup");
		AppendMenuW(settings, MF_POPUP, reinterpret_cast<UINT_PTR>(features),
			chinese ? L"个人功能" : L"Personal Features");
	}
	AppendMenuW(settings, MF_STRING | (custom ? MF_CHECKED : 0), IDM_PERSONAL_MENU_LAYOUT,
		chinese ? L"按功能分组的菜单" : L"Menu Grouped by Function");
}

void Reorganize(HMENU menu, bool chinese) noexcept {
	HMENU file = GetSubMenu(menu, 0);
	HMENU view = GetSubMenu(menu, 3);
	HMENU document = GetSubMenu(menu, 4);
	HMENU settings = GetSubMenu(menu, 5);
	if (!file || !view || !document || !settings) {
		return;
	}

	// Group active document format separately from application defaults.
	MovePopup(file, document, IDM_FILE_READONLY_MODE, 0);
	MovePopup(file, document, IDM_ENCODING_ANSI, 1);
	MovePopup(file, document, IDM_LINEENDINGS_CRLF, 2);
	MovePopup(file, document, CMD_RELOADUTF8, 3);
	MovePopup(document, settings, IDM_VIEW_STYLE_THEME_LIGHT, 0);
	HMENU documentDefaults = CreatePopupMenu();
	if (documentDefaults) {
		if (HMENU encoding = FindDirectPopup(document, IDM_ENCODING_ANSI)) {
			MoveCommand(encoding, documentDefaults, IDM_ENCODING_SETDEFAULT);
		}
		if (HMENU endings = FindDirectPopup(document, IDM_LINEENDINGS_CRLF)) {
			MoveCommand(endings, documentDefaults, IDM_LINEENDINGS_SETDEFAULT);
		}
		InsertMenuW(settings, 1, MF_BYPOSITION | MF_POPUP,
			reinterpret_cast<UINT_PTR>(documentDefaults), chinese ? L"默认编码与换行符" : L"Default Encoding and Line Endings");
		RenameCommand(documentDefaults, IDM_ENCODING_SETDEFAULT,
			chinese ? L"默认编码" : L"Default Encoding");
		RenameCommand(documentDefaults, IDM_LINEENDINGS_SETDEFAULT,
			chinese ? L"默认换行符" : L"Default Line Endings");
	}

	// Window appearance is a View concern; language remains in Settings.
	HMENU appearance = nullptr;
	for (int i = 0; i < GetMenuItemCount(settings); ++i) {
		HMENU child = GetSubMenu(settings, i);
		if (child && ContainsCommand(child, IDM_VIEW_TOOLBAR)) {
			appearance = child;
			break;
		}
	}
	if (appearance) {
		MovePopup(appearance, settings, IDM_LANG_ENGLISH_US);
		MovePopup(settings, view, IDM_VIEW_TOOLBAR);
	}
	MovePopup(settings, view, IDM_VIEW_ALWAYSONTOP);
	MovePopup(settings, view, IDM_VIEW_SHOWFILENAMEONLY);
	HMENU windowBehavior = CreatePopupMenu();
	if (windowBehavior) {
		if (HMENU windowOptions = FindDirectPopup(view, IDM_VIEW_ALWAYSONTOP)) {
			MoveCommand(windowOptions, windowBehavior, IDM_VIEW_REUSEWINDOW);
			MoveCommand(windowOptions, windowBehavior, IDM_VIEW_STICKY_WINDOW_POSITION);
			MoveCommand(windowOptions, windowBehavior, IDM_VIEW_CLEARWINPOS);
		}
		MoveCommand(settings, windowBehavior, IDM_VIEW_SINGLEFILEINSTANCE);
		MovePopup(settings, windowBehavior, IDM_VIEW_NOESCFUNC);
		if (GetMenuItemCount(windowBehavior)) {
			AppendMenuW(settings, MF_POPUP, reinterpret_cast<UINT_PTR>(windowBehavior),
				chinese ? L"窗口与 Esc 键" : L"Windows and Esc Key");
		} else DestroyMenu(windowBehavior);
	}

	HMENU behavior = CreatePopupMenu();
	if (behavior) {
		MoveCommand(settings, behavior, IDM_VIEW_TABSASSPACES);
		MoveCommand(settings, behavior, IDM_VIEW_TABSETTINGS);
		if (GetMenuItemCount(behavior)) {
			InsertMenuW(document, 4, MF_BYPOSITION | MF_POPUP,
				reinterpret_cast<UINT_PTR>(behavior), chinese ? L"缩进与制表符" : L"Indentation and Tabs");
		} else {
			DestroyMenu(behavior);
		}
	}
	HMENU display = CreatePopupMenu();
	if (display) {
		MoveCommand(settings, display, IDM_VIEW_WORDWRAPSETTINGS);
		MoveCommand(settings, display, IDM_VIEW_LONGLINESETTINGS);
		AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(display),
			chinese ? L"自动换行与长行设置" : L"Word Wrap and Long Line Settings");
	}
	HMENU editing = CreatePopupMenu();
	if (editing) {
		MoveCommand(settings, editing, IDM_VIEW_AUTOCOMPLETION_SETTINGS);
		MoveCommand(settings, editing, IDM_VIEW_AUTOCOMPLETION_IGNORECASE);
		MoveCommand(settings, editing, IDM_SET_LATEX_INPUT_METHOD);
		MovePopup(settings, editing, IDM_SET_MULTIPLE_SELECTION);
		AppendMenuW(settings, MF_POPUP, reinterpret_cast<UINT_PTR>(editing),
			chinese ? L"自动完成与选区" : L"Auto Completion and Selection");
	}
	HMENU fileSafety = CreatePopupMenu();
	if (fileSafety) {
		MoveCommand(settings, fileSafety, IDM_VIEW_CHANGENOTIFY);
		MoveCommand(settings, fileSafety, IDM_SET_FILE_AUTOSAVE);
		AppendMenuW(settings, MF_POPUP, reinterpret_cast<UINT_PTR>(fileSafety),
			chinese ? L"文件监控与自动保存" : L"File Monitoring and AutoSave");
	}
	HMENU fontCaret = CreatePopupMenu();
	if (fontCaret) {
		MoveCommand(view, fontCaret, IDM_VIEW_DEFAULT_CODE_FONT);
		MoveCommand(view, fontCaret, IDM_VIEW_DEFAULT_TEXT_FONT);
		MovePopup(view, fontCaret, IDM_VIEW_CARET_STYLE_BLOCK_OVR);
		InsertMenuW(view, 0, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(fontCaret),
			chinese ? L"字体与光标" : L"Fonts and Caret");
	}
	HMENU textLayout = CreatePopupMenu();
	if (textLayout) {
		MoveCommand(view, textLayout, IDM_VIEW_WORDWRAP);
		MoveCommand(view, textLayout, IDM_VIEW_LONGLINEMARKER);
		MoveCommand(view, textLayout, IDM_VIEW_SHOWINDENTGUIDES);
		MoveCommand(view, textLayout, IDM_VIEW_SHOWWHITESPACE);
		MoveCommand(view, textLayout, IDM_VIEW_SHOWEOLS);
		MoveCommand(view, textLayout, IDM_VIEW_WORDWRAPSYMBOLS);
		MoveCommand(view, textLayout, IDM_VIEW_UNICODE_CONTROL_CHAR);
		MovePopup(view, textLayout, IDM_VIEW_WORDWRAPSETTINGS);
		InsertMenuW(view, 1, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(textLayout),
			chinese ? L"换行、空白符与长行" : L"Wrapping, Whitespace and Long Lines");
	}
	HMENU highlights = CreatePopupMenu();
	if (highlights) {
		MoveCommand(view, highlights, IDM_VIEW_MATCHBRACES);
		MoveCommand(view, highlights, IDM_VIEW_HIGHLIGHTCURRENT_BLOCK);
		MovePopup(view, highlights, IDM_VIEW_HIGHLIGHTCURRENTLINE_NONE);
		MovePopup(view, highlights, IDM_VIEW_MARKOCCURRENCES_OFF);
		MovePopup(view, highlights, IDM_VIEW_SHOWCALLTIP_OFF);
		InsertMenuW(view, 2, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(highlights),
			chinese ? L"匹配高亮与提示" : L"Match Highlights and Hints");
	}
	HMENU gutter = CreatePopupMenu();
	if (gutter) {
		MoveCommand(view, gutter, IDM_VIEW_LINENUMBERS);
		MoveCommand(view, gutter, IDM_VIEW_MARGIN);
		MoveCommand(view, gutter, IDM_VIEW_CHANGE_HISTORY_MARKER);
		MoveCommand(view, gutter, IDM_VIEW_SHOW_FOLDING);
		MovePopup(view, gutter, IDM_VIEW_FOLD_DEFAULT);
		InsertMenuW(view, 3, MF_BYPOSITION | MF_POPUP, reinterpret_cast<UINT_PTR>(gutter),
			chinese ? L"行号、页边标记与折叠" : L"Line Numbers, Margins and Folding");
	}
	RenamePopup(view, IDM_VIEW_TOOLBAR, chinese ? L"菜单与工具栏" : L"Menu and Toolbar");
	RenamePopup(view, IDM_VIEW_ALWAYSONTOP, chinese ? L"窗口位置与行为" : L"Window Position and Behavior");
	RenamePopup(view, IDM_VIEW_SHOWFILENAMEONLY, chinese ? L"标题栏显示内容" : L"Title Bar Contents");
	RenamePopup(settings, IDM_VIEW_NOSAVERECENT, chinese ? L"文件与搜索历史" : L"File and Search History");
	RenamePopup(settings, IDM_SET_RENDER_TECH_GDI, chinese ? L"渲染、输入与集成" : L"Rendering, Input and Integration");
	if (HMENU appearanceMenu = FindDirectPopup(view, IDM_VIEW_TOOLBAR)) {
		RenameCommand(appearanceMenu, IDM_VIEW_USE_LARGE_TOOLBAR,
			chinese ? L"切换工具栏大小（100% / 150% / 200%）" : L"Cycle Toolbar Size (100% / 150% / 200%)");
	}
	HMENU syntax = CreatePopupMenu();
	if (syntax) {
		while (GetMenuItemCount(document) > 5) {
			if (!MoveItem(document, 5, syntax, GetMenuItemCount(syntax))) break;
		}
		if (GetMenuItemCount(syntax)) {
			AppendMenuW(document, MF_POPUP, reinterpret_cast<UINT_PTR>(syntax),
				chinese ? L"语法高亮" : L"Syntax Highlighting");
		} else DestroyMenu(syntax);
	}
	CleanSeparators(menu);
	SetLabel(menu, 4, chinese ? L"文档(&D)" : L"&Document");
}

} // namespace

HMENU MenuLayout_Create(HINSTANCE resourceInstance, bool custom) noexcept {
	HMENU menu = LoadMenuW(resourceInstance, MAKEINTRESOURCEW(IDR_MAINWND));
	if (!menu) {
		return nullptr;
	}
	const bool chinese = IsChineseMenu(menu);
	if (custom) {
		Reorganize(menu, chinese);
	}
	AddLayoutSwitch(GetSubMenu(menu, 5), custom, chinese);
	HMENU file = GetSubMenu(menu, 0);
	if (file) {
		InsertMenuW(file, 2, MF_BYPOSITION | MF_STRING, IDM_TAB_REOPEN,
			chinese ? L"重新打开已关闭标签\tCtrl+Shift+T" : L"Reopen Closed Tab\tCtrl+Shift+T");
		InsertMenuW(file, 3, MF_BYPOSITION | MF_STRING, IDM_TAB_CLOSE,
			chinese ? L"关闭标签页\tCtrl+Shift+F4" : L"Close Tab\tCtrl+Shift+F4");
	}
	HMENU help = GetSubMenu(menu, 7);
	if (help) {
		HMENU official = CreatePopupMenu();
		if (official) {
			constexpr UINT commands[] = {
				IDM_HELP_PROJECT_HOME, IDM_HELP_LATEST_RELEASE, IDM_HELP_LATEST_BUILD,
				IDM_HELP_REPORT_ISSUE, IDM_HELP_FEATURE_REQUEST, IDM_HELP_ONLINE_WIKI,
				IDM_CMDLINE_HELP, IDM_HELP_ABOUT
			};
			for (UINT command : commands) MoveCommand(help, official, command);
			CleanSeparators(help);
			AppendMenuW(help, MF_POPUP, reinterpret_cast<UINT_PTR>(official),
				chinese ? L"官方 Notepad4" : L"Official Notepad4");
		}
		AppendMenuW(help, MF_STRING, IDM_HELP_PERSONAL_PROJECT_HOME,
			chinese ? L"个人版项目主页(&P)" : L"&Personal Edition Project Home");
		AppendMenuW(help, MF_STRING, IDM_PERSONAL_GUIDE,
			chinese ? L"个人版功能与设置" : L"Personal Edition Features and Settings");
		AppendMenuW(help, MF_STRING, IDM_HELP_KEYBOARD_SHORTCUTS,
			chinese ? L"快捷键汇总(&K)..." : L"&Keyboard Shortcuts...");
	}
	return menu;
}

std::wstring MenuLayout_GetLabel(const wchar_t *label) {
	std::wstring text;
	for (const wchar_t *p = label; *p && *p != L'\t'; ++p) {
		if (p[0] == L'(' && p[1] == L'&' && p[2] && p[3] == L')') {
			p += 3;
			continue;
		}
		if (*p == L'&' && *++p == 0) break;
		text += *p;
	}
	return text;
}
