#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <cwchar>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <algorithm>
#include <cctype>
#include "SciCall.h"
#include "Helpers.h"
#include "DarkMode.h"
#include "Personal/Search/GlobalSearch.h"
#include "Styles.h"
#include "Personal/Theme/PersonalThemes.h"
#include "resource.h"
#include "Personal/Settings/MenuLayout.h"

namespace {

struct Entry {
	GlobalSearchResult result;
	std::wstring menuPath;
};

struct MenuMatch {
	UINT command;
	std::wstring label;
	std::wstring parentPath;
	int rank;
};

constexpr auto QueryWhitespace = L" \t\r\n\u3000";
constexpr auto MenuPathSeparator = L" · ";

// Search history is stored as one INI value. Escape '|' (the entry separator)
// and '\' so regex alternation and backslashes survive a save/load round trip.
void AppendHistoryEntry(std::wstring &out, std::wstring_view entry) {
	for (const wchar_t ch : entry) {
		if (ch == L'\\' || ch == L'|') out.push_back(L'\\');
		out.push_back(ch);
	}
}

struct SearchContext {
	const HMENU &menu;
	const MRUList *recent;
	GlobalSearchTabProvider tabProvider;
	std::vector<GlobalSearchTab> tabs;
	std::vector<Entry> entries;
	GlobalSearchActionHandler handler;
	void *handlerContext;
	bool chinese;
	bool matchCase = false;
	bool wholeWord = false;
	bool useRegex = false;
	bool scopeMenu = true;
	bool scopeTabs = true;
	bool scopeText = true;
	bool scopeRecent = true;
	bool updating = false;
	bool queryChanged = false;
	bool manuallySized = false;
	std::optional<GlobalSearchResult> pendingAction;
	std::wstring activeQuery;
	std::unordered_map<HTREEITEM, std::wstring> menuGroups;
	std::unordered_set<std::wstring> collapsedMenuGroups;
};

HWND searchWindow = nullptr;
SearchContext *searchContext = nullptr;
bool g_searchMatchCase = false;
bool g_searchWholeWord = false;
bool g_searchRegex = false;
std::vector<std::wstring> g_searchHistory;
bool g_scopeMenu = true, g_scopeTabs = true, g_scopeText = true, g_scopeRecent = true;

bool g_inOptionsMenu = false;

void ApplyPaletteFrame(HWND dialog, bool dark) noexcept {
	if (HMODULE dwm = GetModuleHandleW(L"dwmapi.dll")) {
		using Setter = HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
		if (auto set = reinterpret_cast<Setter>(GetProcAddress(dwm, "DwmSetWindowAttribute"))) {
			const DWORD cornerRound = 2; // DWMWCP_ROUND
			set(dialog, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &cornerRound, sizeof(cornerRound));
			const COLORREF border = dark ? RGB(72, 72, 72) : RGB(204, 204, 204);
			set(dialog, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
		}
	}
}

void ApplyDialogTheme(HWND dialog) noexcept {
	const bool dark = StyleTheme_IsDark(styleThemeActive);
	HWND query = GetDlgItem(dialog, IDC_GLOBAL_QUERY);
	HWND tree = GetDlgItem(dialog, IDC_GLOBAL_TREE);
	const auto *ctx = reinterpret_cast<const SearchContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
	SendMessageW(query, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(dark ? L""
		: (ctx && ctx->chinese ? L"搜索功能、文件或内容" : L"Search commands, files, or text")));
	SetWindowTheme(query, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	DarkMode_SetDarkTitleBar(tree, dark);
	SetWindowTheme(tree, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	if (HWND options = GetDlgItem(dialog, IDC_GLOBAL_OPTIONS)) {
		SetWindowTheme(options, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
	}
	const auto colors = PersonalTheme_DialogColors();
	TreeView_SetBkColor(tree, colors.field);
	TreeView_SetTextColor(tree, colors.text);
	TreeView_SetLineColor(tree, colors.border);
	DarkMode_SetDarkTitleBar(dialog, dark);
	ApplyPaletteFrame(dialog, dark);
	RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

bool Matches(const wchar_t *text, const std::wstring &query) noexcept {
	if (query.empty()) return true;
	if (!text || !*text) return false;
	if (StrStrIW(text, query.c_str()) != nullptr) return true;
	// Subsequence fuzzy fallback (case-insensitive)
	size_t qi = 0;
	for (const wchar_t *p = text; *p && qi < query.size(); ++p) {
		if (towlower(*p) == towlower(query[qi])) {
			++qi;
		}
	}
	return qi == query.size();
}

// Search snippets and needles must use the document's code page, not the
// process ANSI code page; Notepad4 can open files in other encodings.
UINT DocumentEncoding() noexcept {
	const UINT codePage = SciCall_GetCodePage();
	return codePage == SC_CP_UTF8 ? CP_UTF8 : (codePage ? codePage : GetACP());
}

int FindFlags(const SearchContext &ctx) noexcept {
	int flags = 0;
	if (ctx.matchCase) flags |= SCFIND_MATCHCASE;
	if (ctx.wholeWord) flags |= SCFIND_WHOLEWORD;
	if (ctx.useRegex) flags |= SCFIND_REGEXP;
	return flags;
}

HTREEITEM AddNode(HWND tree, HTREEITEM parent, const wchar_t *label, LPARAM value) noexcept {
	TVINSERTSTRUCTW item{};
	item.hParent = parent;
	item.hInsertAfter = TVI_LAST;
	item.item.mask = TVIF_TEXT | TVIF_PARAM;
	item.item.pszText = const_cast<wchar_t *>(label);
	item.item.lParam = value;
	return TreeView_InsertItem(tree, &item);
}

void AddResult(SearchContext &ctx, HWND tree, HTREEITEM parent, const wchar_t *label,
	const GlobalSearchResult &result, std::wstring menuPath = {}) {
	ctx.entries.push_back({result, std::move(menuPath)});
	AddNode(tree, parent, label, static_cast<LPARAM>(ctx.entries.size()));
}

int MenuMatchRank(const std::wstring &label, const std::wstring &fullPath,
	const std::wstring &query, const std::vector<std::wstring> &terms) noexcept {
	if (const auto *match = StrStrIW(label.c_str(), query.c_str())) {
		return match != label.c_str() ? 2 : label.size() == query.size() ? 0 : 1;
	}
	const auto containsAllTerms = [&](const std::wstring &text) {
		return std::all_of(terms.begin(), terms.end(), [&](const std::wstring &term) {
			return Matches(text.c_str(), term);
		});
	};
	if (terms.size() > 1 && containsAllTerms(label)) return 3;
	if (Matches(fullPath.c_str(), query)) return 4;
	return terms.size() > 1 && containsAllTerms(fullPath) ? 5 : -1;
}

void CollectMenuMatches(HMENU menu, const std::wstring &query, const std::vector<std::wstring> &terms,
	const std::wstring &path, std::vector<MenuMatch> &matches) {
	for (int index = 0; index < GetMenuItemCount(menu); ++index) {
		wchar_t raw[512]{};
		if (!GetMenuStringW(menu, index, raw, COUNTOF(raw), MF_BYPOSITION)) continue;
		const std::wstring label = MenuLayout_GetLabel(raw);
		const std::wstring fullPath = path.empty() ? label : path + MenuPathSeparator + label;
		if (HMENU child = GetSubMenu(menu, index)) {
			CollectMenuMatches(child, query, terms, fullPath, matches);
			continue;
		}
		const UINT command = GetMenuItemID(menu, index);
		if (!command || command == UINT(-1)) continue;
		const int rank = MenuMatchRank(label, fullPath, query, terms);
		if (rank >= 0) matches.push_back({command, label, path, rank});
	}
}

void AddCommandMatch(SearchContext &ctx, HWND tree, HTREEITEM parent, const MenuMatch &match) {
	GlobalSearchResult result;
	result.action = GlobalSearchAction::Command;
	result.command = match.command;
	AddResult(ctx, tree, parent, match.label.c_str(), result,
		match.parentPath.empty() ? match.label : match.parentPath + MenuPathSeparator + match.label);
}

void AddMenuResults(SearchContext &ctx, HWND tree, const std::wstring &query) {
	std::vector<std::wstring> terms;
	for (auto start = query.find_first_not_of(QueryWhitespace); start != std::wstring::npos;) {
		const auto end = query.find_first_of(QueryWhitespace, start);
		terms.push_back(query.substr(start, end == std::wstring::npos ? end : end - start));
		start = end == std::wstring::npos ? end : query.find_first_not_of(QueryWhitespace, end);
	}
	std::vector<MenuMatch> matches;
	CollectMenuMatches(ctx.menu, query, terms, L"", matches);
	if (matches.empty()) return;
	std::stable_sort(matches.begin(), matches.end(), [](const MenuMatch &a, const MenuMatch &b) {
		return a.rank < b.rank;
	});

	const auto commands = AddNode(tree, TVI_ROOT, ctx.chinese ? L"功能与设置" : L"Commands and Settings", 0);
	ctx.menuGroups.emplace(commands, L"");
	std::unordered_map<std::wstring, HTREEITEM> groups;
	for (const auto &match : matches) {
		HTREEITEM group = commands;
		if (!match.parentPath.empty()) {
			auto &pathGroup = groups[match.parentPath];
			if (!pathGroup) {
				pathGroup = AddNode(tree, commands, match.parentPath.c_str(), 0);
				ctx.menuGroups.emplace(pathGroup, match.parentPath);
			}
			group = pathGroup;
		}
		AddCommandMatch(ctx, tree, group, match);
	}
	for (const auto &[node, path] : ctx.menuGroups) {
		if (!ctx.collapsedMenuGroups.contains(path)) TreeView_Expand(tree, node, TVE_EXPAND);
	}
}

std::wstring FormatRecentFileRow(LPCWSTR path) {
	const LPCWSTR name = PathFindFileNameW(path);
	std::wstring row(name);
	if (name != path) {
		const std::wstring dir(path, name - 1);
		WCHAR compactDir[MAX_PATH]{};
		if (PathCompactPathExW(compactDir, dir.c_str(), 44, 0) && *compactDir) {
			row.append(L"    ·    ").append(compactDir);
		} else {
			row.append(L"    ·    ").append(dir);
		}
	}
	return row;
}

void AddRecentFiles(SearchContext &ctx, HWND tree, const std::wstring &query) {
	HTREEITEM root = AddNode(tree, TVI_ROOT,
		ctx.chinese ? L"最近文件" : L"Recent Files", 0);
	bool any = false;
	for (int i = 0; i < ctx.recent->iSize; ++i) {
		const wchar_t *path = ctx.recent->pszItems[i];
		if (!path || !Matches(path, query)) continue;
		GlobalSearchResult result;
		result.action = GlobalSearchAction::File;
		lstrcpynW(result.path, path, MAX_PATH);
		const std::wstring row = FormatRecentFileRow(path);
		AddResult(ctx, tree, root, row.c_str(), result);
		any = true;
	}
	if (!any) TreeView_DeleteItem(tree, root);
	else if (!query.empty()) TreeView_Expand(tree, root, TVE_EXPAND);
}

std::wstring LineSnippet(Sci_Position position) {
	const Sci_Line line = SciCall_LineFromPosition(position);
	const Sci_Position start = SciCall_PositionFromLine(line);
	const Sci_Position end = SciCall_GetLineEndPosition(line);
	if (end <= start) return {};
	char bytes[512]{};
	Sci_Position textEnd = end;
	if (textEnd - start > static_cast<Sci_Position>(std::size(bytes) - 1)) {
		textEnd = start + static_cast<Sci_Position>(std::size(bytes) - 1);
	}
	Sci_TextRangeFull range{{start, textEnd}, bytes};
	SciCall_GetTextRangeFull(&range);
	const Sci_Position length = textEnd - start;
	if (length <= 0) return {};
	const UINT encoding = DocumentEncoding();
	const int chars = MultiByteToWideChar(encoding, 0, bytes, static_cast<int>(length), nullptr, 0);
	if (chars <= 0) return {};
	std::wstring text(static_cast<size_t>(chars), L'\0');
	MultiByteToWideChar(encoding, 0, bytes, static_cast<int>(length), text.data(), chars);
	const auto first = text.find_first_not_of(L" \t");
	if (first == std::wstring::npos) return {};
	const auto last = text.find_last_not_of(L" \t");
	text = text.substr(first, last - first + 1);
	if (text.size() > 72) text = text.substr(0, 72) + L"…";
	return text;
}

void AddOpenTabs(SearchContext &ctx, HWND tree, const std::wstring &query) {
	if (ctx.tabs.empty()) return;
	struct RestoreDocument {
		HANDLE document = SciCall_GetDocPointer();
		Sci_Position anchor = SciCall_GetAnchor();
		Sci_Position caret = SciCall_GetCurrentPos();
		Sci_Line firstLine = SciCall_GetFirstVisibleLine();
		int xOffset = SciCall_GetXOffset();
		~RestoreDocument() noexcept {
			if (SciCall_GetDocPointer() != document) SciCall_SetDocPointer(document);
			SciCall_SetSel(anchor, caret);
			SciCall_SetFirstVisibleLine(firstLine);
			SciCall_SetXOffset(xOffset);
		}
	} restore;
	HTREEITEM root = AddNode(tree, TVI_ROOT, ctx.chinese ? L"已打开的标签页" : L"Open Tabs", 0);
	bool any = false;
	for (size_t index = 0; index < ctx.tabs.size(); ++index) {
		const GlobalSearchTab &tab = ctx.tabs[index];
		const bool titleMatch = Matches(tab.title.c_str(), query);
		GlobalSearchResult tabResult;
		tabResult.action = GlobalSearchAction::Tab;
		tabResult.tabIndex = index;
		tabResult.document = tab.document;
		HTREEITEM branch = nullptr;
		int count = 0;
		if (!query.empty() && tab.document && tab.document != restore.document) {
			if (SciCall_GetDocPointer() != tab.document) SciCall_SetDocPointer(tab.document);
			const UINT encoding = DocumentEncoding();
			const int bytes = WideCharToMultiByte(encoding, 0, query.c_str(), static_cast<int>(query.size()),
				nullptr, 0, nullptr, nullptr);
			if (bytes > 0) {
				std::string needle(static_cast<size_t>(bytes), '\0');
				WideCharToMultiByte(encoding, 0, query.c_str(), static_cast<int>(query.size()),
					needle.data(), bytes, nullptr, nullptr);
				Sci_Position start = 0;
				const Sci_Position end = SciCall_GetLength();
				while (start < end && count < 50) {
					Sci_TextToFindFull find{{start, end}, needle.data(),
						static_cast<Sci_PositionU>(needle.size()), {0, 0}};
					const Sci_Position position = SciCall_FindTextFull(FindFlags(ctx), &find);
					if (position < 0) break;
					const Sci_Line line = SciCall_LineFromPosition(position) + 1;
					const auto snippet = LineSnippet(position);
					wchar_t label[256];
					swprintf_s(label, ctx.chinese ? L"第 %lld 行：%s" : L"Line %lld: %s",
						static_cast<long long>(line), snippet.empty() ? query.c_str() : snippet.c_str());
					GlobalSearchResult result;
					result.action = GlobalSearchAction::TabText;
					result.tabIndex = index;
					result.position = position;
					result.length = find.chrgText.cpMax - position;
					result.document = tab.document;
					if (!branch) branch = AddNode(tree, root, tab.title.c_str(), 0);
					AddResult(ctx, tree, branch, label, result);
					start = find.chrgText.cpMax > position ? find.chrgText.cpMax : position + 1;
					++count;
				}
			}
		}
		if (branch) {
			AddResult(ctx, tree, branch, ctx.chinese ? L"切换到标签页" : L"Switch to Tab", tabResult);
			TreeView_Expand(tree, branch, TVE_EXPAND);
		} else if (titleMatch) {
			AddResult(ctx, tree, root, tab.title.c_str(), tabResult);
		}
		any |= branch != nullptr || titleMatch;
	}
	if (!any) TreeView_DeleteItem(tree, root);
	else if (!query.empty()) TreeView_Expand(tree, root, TVE_EXPAND);
}

void AddTextMatches(SearchContext &ctx, HWND tree, const std::wstring &query) {
	if (query.empty() || SciCall_GetLength() == 0) return;
	const UINT encoding = DocumentEncoding();
	const int length = WideCharToMultiByte(encoding, 0, query.c_str(),
		static_cast<int>(query.size()), nullptr, 0, nullptr, nullptr);
	if (length <= 0) return;
	std::string needle(static_cast<size_t>(length), '\0');
	WideCharToMultiByte(encoding, 0, query.c_str(), static_cast<int>(query.size()),
		needle.data(), length, nullptr, nullptr);

	HTREEITEM root = AddNode(tree, TVI_ROOT,
		ctx.chinese ? L"当前文档内容" : L"Current Document Text", 0);
	Sci_Position start = 0;
	int count = 0;
	const Sci_Position end = SciCall_GetLength();
	while (start < end && count < 50) {
		Sci_TextToFindFull find{{start, end}, needle.data(),
			static_cast<Sci_PositionU>(needle.size()), {0, 0}};
		const Sci_Position position = SciCall_FindTextFull(FindFlags(ctx), &find);
		if (position < 0) break;
		wchar_t label[256];
		const auto line = SciCall_LineFromPosition(position) + 1;
		const auto snippet = LineSnippet(position);
		swprintf_s(label, ctx.chinese ? L"第 %lld 行：%s" : L"Line %lld: %s",
			static_cast<long long>(line), snippet.empty() ? query.c_str() : snippet.c_str());
		GlobalSearchResult result;
		result.action = GlobalSearchAction::TextPosition;
		result.position = position;
		result.length = find.chrgText.cpMax - position;
		result.document = SciCall_GetDocPointer();
		AddResult(ctx, tree, root, label, result);
		start = find.chrgText.cpMax > position ? find.chrgText.cpMax : position + 1;
		++count;
	}
	if (!count) TreeView_DeleteItem(tree, root);
	else TreeView_Expand(tree, root, TVE_EXPAND);
}

constexpr UINT ResizeSearchAfterDpiChange = WM_APP + 16;
constexpr UINT ExecuteSearchResult = WM_APP + 17;

constexpr int MaximumSearchRows = 15;

void ResizeSearchWindow(HWND dialog, bool expanded) noexcept {
	const auto *ctx = reinterpret_cast<const SearchContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
	if (ctx && ctx->manuallySized) return;
	RECT window{}, client{}, units{0, 5, 0, 7};
	GetWindowRect(dialog, &window);
	GetClientRect(dialog, &client);
	MapDialogRect(dialog, &units);
	const int editHeight = GetSingleLineEditHeight(GetDlgItem(dialog, IDC_GLOBAL_QUERY));
	int contentHeight = editHeight + 2 * units.bottom;
	if (expanded) {
		const HWND results = GetDlgItem(dialog, IDC_GLOBAL_TREE);
		int rows = 0;
		for (HTREEITEM item = TreeView_GetRoot(results); item && rows < MaximumSearchRows;
			item = TreeView_GetNextVisible(results, item)) ++rows;
		const int dpi = GetWindowDPI(dialog);
		const int minTree = MulDiv(140, dpi, USER_DEFAULT_SCREEN_DPI);
		const int maxTree = MulDiv(380, dpi, USER_DEFAULT_SCREEN_DPI);
		const int treeHeight = std::clamp(std::max(1, rows) * TreeView_GetItemHeight(results) + 6, minTree, maxTree);
		contentHeight += units.top + treeHeight;
	}
	int height = window.bottom - window.top - client.bottom + contentHeight;
	int top = window.top;
	MONITORINFO monitor{sizeof(monitor)};
	if (expanded && GetMonitorInfoW(MonitorFromWindow(dialog, MONITOR_DEFAULTTONEAREST), &monitor)) {
		height = std::min(height, static_cast<int>(monitor.rcWork.bottom - monitor.rcWork.top));
		top = std::clamp(top, static_cast<int>(monitor.rcWork.top), static_cast<int>(monitor.rcWork.bottom) - height);
	}
	if (height != window.bottom - window.top || top != window.top) {
		SetWindowPos(dialog, nullptr, window.left, top, window.right - window.left, height,
			SWP_NOZORDER | SWP_NOACTIVATE);
	}
}

bool IsSameResult(const GlobalSearchResult &a, const GlobalSearchResult &b) noexcept {
	const bool aText = a.action == GlobalSearchAction::TextPosition || a.action == GlobalSearchAction::TabText;
	const bool bText = b.action == GlobalSearchAction::TextPosition || b.action == GlobalSearchAction::TabText;
	return (a.action == b.action || (aText && bText)) && a.command == b.command
		&& a.document == b.document && a.position == b.position && lstrcmpiW(a.path, b.path) == 0;
}

void AddDefaultRecommendations(SearchContext &ctx, HWND tree) {
	if (!ctx.tabs.empty()) {
		HTREEITEM tabsRoot = AddNode(tree, TVI_ROOT, ctx.chinese ? L"已打开的标签页" : L"Open Tabs", 0);
		for (size_t index = 0; index < ctx.tabs.size(); ++index) {
			GlobalSearchResult result;
			result.action = GlobalSearchAction::Tab;
			result.tabIndex = index;
			result.document = ctx.tabs[index].document;
			AddResult(ctx, tree, tabsRoot, ctx.tabs[index].title.c_str(), result);
		}
		TreeView_Expand(tree, tabsRoot, TVE_EXPAND);
	}
	if (ctx.recent && ctx.recent->iSize > 0) {
		HTREEITEM recentRoot = AddNode(tree, TVI_ROOT, ctx.chinese ? L"最近文件" : L"Recent Files", 0);
		int added = 0;
		for (int i = 0; i < ctx.recent->iSize && added < 6; ++i) {
			const wchar_t *path = ctx.recent->pszItems[i];
			if (!path || !*path) continue;
			GlobalSearchResult result;
			result.action = GlobalSearchAction::File;
			lstrcpynW(result.path, path, MAX_PATH);
			const std::wstring row = FormatRecentFileRow(path);
			AddResult(ctx, tree, recentRoot, row.c_str(), result);
			++added;
		}
		if (added > 0) TreeView_Expand(tree, recentRoot, TVE_EXPAND);
		else TreeView_DeleteItem(tree, recentRoot);
	}
	constexpr UINT quickCommands[] = {
		IDM_ALL_SETTINGS,
		IDM_PERSONAL_CONFIG_MANAGER,
		IDM_HELP_KEYBOARD_SHORTCUTS,
		IDM_VIEW_SCHEME,
		IDM_VIEW_SCHEME_CONFIG,
		IDM_VIEW_DEFAULT_CODE_FONT,
		IDM_VIEW_STYLE_THEME_SYSTEM,
		IDM_VIEW_STYLE_THEME_LIGHT,
		IDM_VIEW_STYLE_THEME_DARK,
	};
	HTREEITEM cmdRoot = AddNode(tree, TVI_ROOT, ctx.chinese ? L"常用命令" : L"Quick Commands", 0);
	int cmdAdded = 0;
	for (UINT cmdId : quickCommands) {
		WCHAR label[128]{};
		if (GetMenuStringW(ctx.menu, cmdId, label, COUNTOF(label), MF_BYCOMMAND) > 0) {
			// Strip menu mnemonic & shortcut tab
			WCHAR clean[128]{};
			int out = 0;
			for (const WCHAR *p = label; *p && *p != L'\t' && out < 127; ++p) {
				if (p[0] == L'(' && p[1] == L'&' && p[2] && p[3] == L')') { p += 3; continue; }
				if (*p != L'&') clean[out++] = *p;
			}
			clean[out] = 0;
			GlobalSearchResult result;
			result.action = GlobalSearchAction::Command;
			result.command = cmdId;
			AddResult(ctx, tree, cmdRoot, clean, result);
			++cmdAdded;
		}
	}
	if (cmdAdded > 0) TreeView_Expand(tree, cmdRoot, TVE_EXPAND);
	else TreeView_DeleteItem(tree, cmdRoot);
}

void Refresh(HWND hwnd, SearchContext &ctx, const GlobalSearchResult *previous = nullptr) {
	ctx.queryChanged = false;
	wchar_t buffer[256]{};
	GetDlgItemTextW(hwnd, IDC_GLOBAL_QUERY, buffer, static_cast<int>(std::size(buffer)));
	std::wstring query = buffer;
	const auto last = query.find_last_not_of(QueryWhitespace);
	if (last == std::wstring::npos) query.clear();
	else {
		query.erase(last + 1);
		query.erase(0, query.find_first_not_of(QueryWhitespace));
	}
	if (query != ctx.activeQuery) {
		ctx.activeQuery = query;
		ctx.collapsedMenuGroups.clear();
	}
	if (ctx.tabProvider) ctx.tabs = ctx.tabProvider(ctx.handlerContext);
	HWND tree = GetDlgItem(hwnd, IDC_GLOBAL_TREE);
	ctx.updating = true;
	SendMessageW(tree, WM_SETREDRAW, FALSE, 0);
	TreeView_DeleteAllItems(tree);
	ctx.menuGroups.clear();
	ctx.entries.clear();
	if (!query.empty()) {
		if (ctx.scopeMenu) AddMenuResults(ctx, tree, query);
		if (ctx.scopeTabs) AddOpenTabs(ctx, tree, query);
		if (ctx.scopeText) AddTextMatches(ctx, tree, query);
		if (ctx.scopeRecent) AddRecentFiles(ctx, tree, query);
		if (!TreeView_GetRoot(tree)) AddNode(tree, TVI_ROOT,
			ctx.chinese ? L"没有找到匹配项" : L"No matching results", 0);
	} else {
		AddDefaultRecommendations(ctx, tree);
	}
	SendMessageW(tree, WM_SETREDRAW, TRUE, 0);
	InvalidateRect(tree, nullptr, TRUE);
	WCHAR title[128]{};
	swprintf_s(title, ctx.chinese ? L"全局搜索 — %zu 项" : L"Global Search — %zu results", ctx.entries.size());
	SetWindowTextW(hwnd, title);
	const HTREEITEM first = TreeView_GetRoot(tree);
	for (HTREEITEM group = first; group; group = TreeView_GetNextSibling(tree, group)) {
		TreeView_SetItemState(tree, group, TVIS_BOLD, TVIS_BOLD);
	}
	HTREEITEM selected = first;
	while (selected && (TreeView_GetItemState(tree, selected, TVIS_EXPANDED) & TVIS_EXPANDED)) {
		selected = TreeView_GetChild(tree, selected);
	}
	bool restored = false;
	if (previous) {
		for (HTREEITEM node = first; node; node = TreeView_GetNextVisible(tree, node)) {
			TVITEMW item{};
			item.mask = TVIF_PARAM;
			item.hItem = node;
			if (TreeView_GetItem(tree, &item) && item.lParam > 0
				&& IsSameResult(ctx.entries[static_cast<size_t>(item.lParam - 1)].result, *previous)) {
				selected = node;
				restored = true;
				break;
			}
		}
	}
	if (selected) TreeView_SelectItem(tree, selected);
	ShowWindow(tree, SW_SHOW);
	ctx.updating = false;
	ResizeSearchWindow(hwnd, true);
	if (restored) TreeView_EnsureVisible(tree, selected);
	else if (first) TreeView_SelectSetFirstVisible(tree, first);
}

void ActivateSelection(HWND hwnd, SearchContext &ctx) {
	// A queued search still displays the previous query's results.
	if (ctx.queryChanged) {
		KillTimer(hwnd, 1);
		Refresh(hwnd, ctx);
	}
	if (ctx.pendingAction) return;
	HWND tree = GetDlgItem(hwnd, IDC_GLOBAL_TREE);
	HTREEITEM selected = TreeView_GetSelection(tree);
	if (!selected) return;
	TVITEMW item{};
	item.mask = TVIF_PARAM;
	item.hItem = selected;
	if (!TreeView_GetItem(tree, &item)) return;
	if (item.lParam == 0) {
		TreeView_Expand(tree, selected, TVE_TOGGLE);
		return;
	}
	const size_t index = static_cast<size_t>(item.lParam - 1);
	if (index < ctx.entries.size()) {
		WCHAR query[256]{};
		GetDlgItemTextW(hwnd, IDC_GLOBAL_QUERY, query, COUNTOF(query));
		if (*query) {
			const std::wstring text = query;
			auto found = std::find(g_searchHistory.begin(), g_searchHistory.end(), text);
			if (found != g_searchHistory.end()) g_searchHistory.erase(found);
			g_searchHistory.insert(g_searchHistory.begin(), text);
			if (g_searchHistory.size() > 10) g_searchHistory.resize(10);
		}
		ctx.pendingAction = ctx.entries[index].result;
		if (!PostMessageW(hwnd, ExecuteSearchResult, 0, 0)) ctx.pendingAction.reset();
	}
}

void ShowSearchOptions(HWND owner, POINT point) {
	SearchContext *ctx = searchContext;
	if (!ctx) return;
	HMENU menu = CreatePopupMenu();
	if (!menu) return;
	AppendMenuW(menu, MF_STRING | (ctx->matchCase ? MF_CHECKED : 0), 1,
		ctx->chinese ? L"区分大小写" : L"Match case");
	AppendMenuW(menu, MF_STRING | (ctx->wholeWord ? MF_CHECKED : 0), 2,
		ctx->chinese ? L"全词匹配" : L"Whole word");
	AppendMenuW(menu, MF_STRING | (ctx->useRegex ? MF_CHECKED : 0), 3,
		ctx->chinese ? L"正则表达式" : L"Regular expression");
	AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(menu, MF_STRING | (ctx->scopeMenu ? MF_CHECKED : 0), 4,
		ctx->chinese ? L"搜索菜单命令" : L"Search menu commands");
	AppendMenuW(menu, MF_STRING | (ctx->scopeTabs ? MF_CHECKED : 0), 5,
		ctx->chinese ? L"搜索已打开标签" : L"Search open tabs");
	AppendMenuW(menu, MF_STRING | (ctx->scopeText ? MF_CHECKED : 0), 6,
		ctx->chinese ? L"搜索当前文档内容" : L"Search current document");
	AppendMenuW(menu, MF_STRING | (ctx->scopeRecent ? MF_CHECKED : 0), 7,
		ctx->chinese ? L"搜索最近文件" : L"Search recent files");
	if (!g_searchHistory.empty()) {
		AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
		for (size_t i = 0; i < g_searchHistory.size(); ++i) {
			AppendMenuW(menu, MF_STRING, static_cast<UINT>(8 + i), g_searchHistory[i].c_str());
		}
	}
	g_inOptionsMenu = true;
	const UINT selected = TrackPopupMenu(menu,
		TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, point.x, point.y, 0, owner, nullptr);
	g_inOptionsMenu = false;
	DestroyMenu(menu);
	if (selected == 1) {
		ctx->matchCase = !ctx->matchCase;
		g_searchMatchCase = ctx->matchCase;
	} else if (selected == 2) {
		ctx->wholeWord = !ctx->wholeWord;
		g_searchWholeWord = ctx->wholeWord;
	} else if (selected == 3) {
		ctx->useRegex = !ctx->useRegex;
		g_searchRegex = ctx->useRegex;
	} else if (selected == 4) {
		ctx->scopeMenu = !ctx->scopeMenu;
		g_scopeMenu = ctx->scopeMenu;
	} else if (selected == 5) {
		ctx->scopeTabs = !ctx->scopeTabs;
		g_scopeTabs = ctx->scopeTabs;
	} else if (selected == 6) {
		ctx->scopeText = !ctx->scopeText;
		g_scopeText = ctx->scopeText;
	} else if (selected == 7) {
		ctx->scopeRecent = !ctx->scopeRecent;
		g_scopeRecent = ctx->scopeRecent;
	} else if (selected >= 8 && selected < 8 + g_searchHistory.size() && searchWindow) {
		SetDlgItemTextW(searchWindow, IDC_GLOBAL_QUERY, g_searchHistory[selected - 8].c_str());
		Refresh(searchWindow, *ctx);
		return;
	} else {
		return;
	}
	if (searchWindow) Refresh(searchWindow, *ctx);
}

void MoveTreeSelection(HWND tree, int delta) noexcept {
	std::vector<HTREEITEM> items;
	for (HTREEITEM node = TreeView_GetRoot(tree); node; node = TreeView_GetNextVisible(tree, node)) {
		TVITEMW item{};
		item.mask = TVIF_PARAM;
		item.hItem = node;
		if (TreeView_GetItem(tree, &item) && item.lParam > 0) {
			items.push_back(node);
		}
	}
	if (items.empty()) return;
	const HTREEITEM current = TreeView_GetSelection(tree);
	int index = -1;
	for (size_t i = 0; i < items.size(); ++i) {
		if (items[i] == current) {
			index = static_cast<int>(i);
			break;
		}
	}
	int target = 0;
	if (index < 0) {
		target = delta >= 0 ? 0 : static_cast<int>(items.size()) - 1;
	} else {
		target = std::clamp(index + delta, 0, static_cast<int>(items.size()) - 1);
	}
	TreeView_SelectItem(tree, items[static_cast<size_t>(target)]);
	TreeView_EnsureVisible(tree, items[static_cast<size_t>(target)]);
}

LRESULT CALLBACK QuerySubclassProc(HWND edit, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR subclassId, DWORD_PTR refData) noexcept {
	UNREFERENCED_PARAMETER(refData);
	if (message == WM_CONTEXTMENU && searchContext) {
		POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		if (point.x == -1 && point.y == -1) GetCursorPos(&point);
		ShowSearchOptions(edit, point);
		return 0;
	}
	if (message == WM_NCDESTROY) RemoveWindowSubclass(edit, QuerySubclassProc, subclassId);
	if (message == WM_PAINT && StyleTheme_IsDark(styleThemeActive) && GetWindowTextLengthW(edit) == 0) {
		const LRESULT result = DefSubclassProc(edit, message, wParam, lParam);
		HDC dc = GetDC(edit);
		if (dc) {
			RECT client{};
			GetClientRect(edit, &client);
			client.left += 4;
			SetBkMode(dc, TRANSPARENT);
			SetTextColor(dc, RGB(170, 170, 170));
			HFONT font = reinterpret_cast<HFONT>(SendMessageW(edit, WM_GETFONT, 0, 0));
			HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
			const auto *ctx = reinterpret_cast<const SearchContext *>(GetWindowLongPtrW(GetParent(edit), DWLP_USER));
			DrawTextW(dc, ctx && ctx->chinese ? L"搜索功能、文件或内容" : L"Search commands, files, or text",
				-1, &client, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
			if (oldFont) SelectObject(dc, oldFont);
			ReleaseDC(edit, dc);
		}
		return result;
	}
	if (message == WM_KEYDOWN) {
		HWND dialog = GetParent(edit);
		if (wParam == VK_RETURN && searchContext) {
			ActivateSelection(dialog, *searchContext);
			return 0;
		}
		if (wParam == VK_ESCAPE) {
			DestroyWindow(dialog);
			return 0;
		}
		if ((wParam == VK_DOWN || wParam == VK_UP || wParam == VK_PRIOR || wParam == VK_NEXT) && searchContext) {
			if (searchContext->queryChanged) {
				KillTimer(dialog, 1);
				Refresh(dialog, *searchContext);
			}
			const HWND tree = GetDlgItem(dialog, IDC_GLOBAL_TREE);
			if (IsWindowVisible(tree)) {
				const int delta = wParam == VK_DOWN ? 1 : wParam == VK_UP ? -1 : wParam == VK_NEXT ? 5 : -5;
				MoveTreeSelection(tree, delta);
			}
			return 0;
		}
	}
	return DefSubclassProc(edit, message, wParam, lParam);
}

INT_PTR CALLBACK SearchDialogProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
	auto *ctx = reinterpret_cast<SearchContext *>(GetWindowLongPtrW(hwnd, DWLP_USER));
	switch (message) {
	case WM_INITDIALOG: {
		ctx = reinterpret_cast<SearchContext *>(lParam);
		SetWindowLongPtrW(hwnd, DWLP_USER, reinterpret_cast<LONG_PTR>(ctx));
		SendMessageW(GetDlgItem(hwnd, IDC_GLOBAL_QUERY), EM_SETCUEBANNER, TRUE,
			reinterpret_cast<LPARAM>(ctx->chinese ? L"搜索功能、文件或内容" : L"Search commands, files, or text"));
		SetWindowSubclass(GetDlgItem(hwnd, IDC_GLOBAL_QUERY), QuerySubclassProc, 0, 0);
		const HICON icon = LoadIconW(g_exeInstance, MAKEINTRESOURCEW(IDR_MAINWND));
		if (icon) {
			SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
			SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
		}
		ShowWindow(GetDlgItem(hwnd, IDOK), SW_HIDE);
		ShowWindow(GetDlgItem(hwnd, IDCANCEL), SW_HIDE);
		Refresh(hwnd, *ctx);
		// Dialogs do not necessarily receive WM_SIZE after creation, so lay the
		// query/options pair out explicitly instead of relying on the template.
		SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, 0);
		ApplyDialogTheme(hwnd);
		SetFocus(GetDlgItem(hwnd, IDC_GLOBAL_QUERY));
		return FALSE;
	}
	case WM_ACTIVATE:
		if (LOWORD(wParam) == WA_INACTIVE && !g_inOptionsMenu) {
			DestroyWindow(hwnd);
		}
		return TRUE;
	case WM_PAINT: {
		PAINTSTRUCT ps{};
		HDC dc = BeginPaint(hwnd, &ps);
		const auto colors = PersonalTheme_DialogColors();
		RECT client{};
		GetClientRect(hwnd, &client);
		SetDCBrushColor(dc, colors.panel);
		FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		RECT queryRect{};
		if (HWND query = GetDlgItem(hwnd, IDC_GLOBAL_QUERY)) {
			GetWindowRect(query, &queryRect);
			MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT *>(&queryRect), 2);
			const int sepY = queryRect.bottom + MulDiv(5, GetWindowDPI(hwnd), USER_DEFAULT_SCREEN_DPI);
			SetDCBrushColor(dc, colors.border);
			RECT sep{client.left, sepY, client.right, sepY + 1};
			FillRect(dc, &sep, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		}
		EndPaint(hwnd, &ps);
		return TRUE;
	}
	case WM_CTLCOLORDLG:
	case WM_CTLCOLOREDIT:
	case WM_CTLCOLORSTATIC:
	case WM_CTLCOLORBTN:
		return FALSE;
	case WM_NCCALCSIZE:
		if (wParam == TRUE) {
			auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(lParam);
			InflateRect(&params->rgrc[0], -1, -1);
			SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, 0);
			return TRUE;
		}
		return FALSE;
	case WM_NCPAINT: {
		HDC dc = GetWindowDC(hwnd);
		if (dc) {
			RECT wr{};
			GetWindowRect(hwnd, &wr);
			OffsetRect(&wr, -wr.left, -wr.top);
			const bool dark = StyleTheme_IsDark(styleThemeActive);
			SetDCBrushColor(dc, dark ? RGB(72, 72, 72) : RGB(190, 190, 190));
			FrameRect(dc, &wr, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			ReleaseDC(hwnd, dc);
		}
		return TRUE;
	}
	case WM_GETMINMAXINFO: {
		auto *info = reinterpret_cast<MINMAXINFO *>(lParam);
		const int dpi = GetWindowDPI(hwnd);
		info->ptMinTrackSize.x = MulDiv(460, dpi, USER_DEFAULT_SCREEN_DPI);
		info->ptMinTrackSize.y = MulDiv(220, dpi, USER_DEFAULT_SCREEN_DPI);
		return TRUE;
	}
	case WM_NCHITTEST: {
		POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
		RECT wr{};
		GetWindowRect(hwnd, &wr);
		const int edge = MulDiv(6, GetWindowDPI(hwnd), USER_DEFAULT_SCREEN_DPI);
		const bool left = pt.x >= wr.left && pt.x < wr.left + edge;
		const bool right = pt.x <= wr.right && pt.x > wr.right - edge;
		const bool bottom = pt.y <= wr.bottom && pt.y > wr.bottom - edge;
		LRESULT hit = HTNOWHERE;
		if (bottom && left) hit = HTBOTTOMLEFT;
		else if (bottom && right) hit = HTBOTTOMRIGHT;
		else if (left) hit = HTLEFT;
		else if (right) hit = HTRIGHT;
		else if (bottom) hit = HTBOTTOM;
		if (hit != HTNOWHERE) {
			SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, hit);
			return TRUE;
		}
		return FALSE;
	}
	case WM_SIZING:
		if (ctx) ctx->manuallySized = true;
		return FALSE;
	case WM_DPICHANGED:
		PostMessageW(hwnd, ResizeSearchAfterDpiChange, 0, 0);
		return FALSE;
	case ResizeSearchAfterDpiChange:
		ResizeSearchWindow(hwnd, IsWindowVisible(GetDlgItem(hwnd, IDC_GLOBAL_TREE)));
		SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, 0);
		return TRUE;
	case WM_SIZE: {
		RECT client{}, spacing{0, 5, 7, 7};
		GetClientRect(hwnd, &client);
		MapDialogRect(hwnd, &spacing);
		const HWND query = GetDlgItem(hwnd, IDC_GLOBAL_QUERY);
		const HWND options = GetDlgItem(hwnd, IDC_GLOBAL_OPTIONS);
		const HWND tree = GetDlgItem(hwnd, IDC_GLOBAL_TREE);
		if (!query || !tree) return FALSE;
		const int height = GetSingleLineEditHeight(query);
		RECT optionsRect{};
		if (options) GetWindowRect(options, &optionsRect);
		const int optionsWidth = options ? optionsRect.right - optionsRect.left : 0;
		const int right = static_cast<int>(spacing.right);
		const int optionsX = options
			? std::max(right, static_cast<int>(client.right) - right - optionsWidth)
			: static_cast<int>(client.right);
		// Keep the query edit clear of the options button; the old full-width
		// layout painted the edit over the "..." button on every resize.
		const int queryWidth = options
			? std::max(0, optionsX - right - right)
			: std::max(0L, client.right - 2 * spacing.right);
		SetWindowPos(query, nullptr, spacing.right, spacing.bottom, queryWidth, height, SWP_NOZORDER | SWP_NOACTIVATE);
		if (options) {
			SetWindowPos(options, nullptr, optionsX, spacing.bottom, optionsWidth, height,
				SWP_NOZORDER | SWP_NOACTIVATE);
		}
		const int width = std::max(0L, client.right - 2 * spacing.right);
		const int treeTop = spacing.bottom + spacing.top + height;
		SetWindowPos(tree, nullptr, spacing.right, treeTop, width,
			std::max(0L, client.bottom - treeTop - spacing.bottom), SWP_NOZORDER | SWP_NOACTIVATE);
		return TRUE;
	}
	case WM_TIMER:
		KillTimer(hwnd, 1);
		if (ctx->queryChanged) Refresh(hwnd, *ctx);
		return TRUE;
	case ExecuteSearchResult:
		if (ctx && ctx->pendingAction) {
			const auto result = *ctx->pendingAction;
			const auto handler = ctx->handler;
			void *const context = ctx->handlerContext;
			if (handler) handler(result, context);
			if (searchWindow == hwnd && searchContext == ctx) {
				ctx->pendingAction.reset();
				Refresh(hwnd, *ctx, &result);
			}
		}
		return TRUE;
	case WM_NOTIFY:
		if (ctx && reinterpret_cast<NMHDR *>(lParam)->idFrom == IDC_GLOBAL_TREE
			&& reinterpret_cast<NMHDR *>(lParam)->code == NM_CUSTOMDRAW) {
			auto *cd = reinterpret_cast<NMTVCUSTOMDRAW *>(lParam);
			if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
				SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, CDRF_NOTIFYITEMDRAW);
				return TRUE;
			}
			if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
				const bool dark = StyleTheme_IsDark(styleThemeActive);
				const auto colors = PersonalTheme_DialogColors();
				const bool selected = (cd->nmcd.uItemState & CDIS_SELECTED) != 0;
				const bool isGroup = cd->nmcd.lItemlParam == 0;
				if (selected) {
					cd->clrTextBk = dark ? RGB(54, 54, 54) : RGB(228, 236, 248);
					cd->clrText = dark ? RGB(255, 255, 255) : colors.text;
				} else if (isGroup) {
					cd->clrTextBk = colors.field;
					cd->clrText = Chrome_MixColor(colors.field, colors.text, 78);
				} else {
					cd->clrTextBk = colors.field;
					cd->clrText = colors.text;
				}
				SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, CDRF_NOTIFYPOSTPAINT);
				return TRUE;
			}
			if (cd->nmcd.dwDrawStage == CDDS_ITEMPOSTPAINT) {
				const bool dark = StyleTheme_IsDark(styleThemeActive);
				const auto colors = PersonalTheme_DialogColors();
				const bool selected = (cd->nmcd.uItemState & CDIS_SELECTED) != 0;
				const HTREEITEM hItem = reinterpret_cast<HTREEITEM>(cd->nmcd.dwItemSpec);
				if (selected && hItem) {
					RECT rowRect{};
					TreeView_GetItemRect(cd->nmcd.hdr.hwndFrom, hItem, &rowRect, FALSE);
					const int barW = std::max(2, MulDiv(2, GetWindowDPI(hwnd), USER_DEFAULT_SCREEN_DPI));
					const int vPad = MulDiv(2, GetWindowDPI(hwnd), USER_DEFAULT_SCREEN_DPI);
					RECT bar{rowRect.left, rowRect.top + vPad, rowRect.left + barW, rowRect.bottom - vPad};
					SetDCBrushColor(cd->nmcd.hdc, dark ? RGB(76, 154, 255) : GetSysColor(COLOR_HIGHLIGHT));
					FillRect(cd->nmcd.hdc, &bar, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
				}
				// 最近文件项：右侧目录使用次级弱化色叠加渲染，主次分明。
				if (hItem && cd->nmcd.lItemlParam > 0) {
					WCHAR text[MAX_PATH + 80]{};
					TVITEMW item{};
					item.mask = TVIF_TEXT;
					item.hItem = hItem;
					item.pszText = text;
					item.cchTextMax = COUNTOF(text);
					if (TreeView_GetItem(cd->nmcd.hdr.hwndFrom, &item)) {
						constexpr LPCWSTR kSep = L"    ·    ";
						if (LPCWSTR sep = wcsstr(text, kSep)) {
							RECT textRect{};
							if (TreeView_GetItemRect(cd->nmcd.hdr.hwndFrom, hItem, &textRect, TRUE)) {
								const int prefixLen = static_cast<int>(sep - text);
								SIZE prefixSize{};
								const HFONT font = reinterpret_cast<HFONT>(SendMessageW(cd->nmcd.hdr.hwndFrom, WM_GETFONT, 0, 0));
								const HGDIOBJ oldFont = font ? SelectObject(cd->nmcd.hdc, font) : nullptr;
								GetTextExtentPoint32W(cd->nmcd.hdc, text, prefixLen, &prefixSize);
								RECT tailRect{textRect.left + prefixSize.cx, textRect.top,
									std::max(textRect.right, cd->nmcd.rc.right) - 4, textRect.bottom};
								if (tailRect.left < tailRect.right) {
									const COLORREF bg = selected
										? (dark ? RGB(54, 54, 54) : RGB(228, 236, 248))
										: colors.field;
									SetDCBrushColor(cd->nmcd.hdc, bg);
									FillRect(cd->nmcd.hdc, &tailRect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
									SetBkMode(cd->nmcd.hdc, TRANSPARENT);
									SetTextColor(cd->nmcd.hdc, Chrome_MixColor(bg, colors.text, 55));
									DrawTextW(cd->nmcd.hdc, sep, -1, &tailRect,
										DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS | DT_NOPREFIX);
								}
								if (oldFont) SelectObject(cd->nmcd.hdc, oldFont);
							}
						}
					}
				}
				SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, CDRF_DODEFAULT);
				return TRUE;
			}
			return FALSE;
		}
		if (ctx && reinterpret_cast<NMHDR *>(lParam)->idFrom == IDC_GLOBAL_TREE
			&& reinterpret_cast<NMHDR *>(lParam)->code == TVN_GETINFOTIPW) {
			auto *tip = reinterpret_cast<NMTVGETINFOTIPW *>(lParam);
			if (tip->lParam > 0 && static_cast<size_t>(tip->lParam) <= ctx->entries.size()) {
				const auto &path = ctx->entries[static_cast<size_t>(tip->lParam - 1)].menuPath;
				if (!path.empty()) lstrcpynW(tip->pszText, path.c_str(), tip->cchTextMax);
			}
			return TRUE;
		}
		if (ctx && !ctx->updating && reinterpret_cast<NMHDR *>(lParam)->idFrom == IDC_GLOBAL_TREE
			&& reinterpret_cast<NMHDR *>(lParam)->code == TVN_ITEMEXPANDEDW) {
			const auto *change = reinterpret_cast<const NMTREEVIEWW *>(lParam);
			const auto group = ctx->menuGroups.find(change->itemNew.hItem);
			if (group != ctx->menuGroups.end()) {
				if (change->itemNew.state & TVIS_EXPANDED) ctx->collapsedMenuGroups.erase(group->second);
				else ctx->collapsedMenuGroups.insert(group->second);
			}
			ResizeSearchWindow(hwnd, true);
		}
		if (reinterpret_cast<NMHDR *>(lParam)->idFrom == IDC_GLOBAL_TREE
			&& reinterpret_cast<NMHDR *>(lParam)->code == NM_DBLCLK) {
			const HWND tree = reinterpret_cast<NMHDR *>(lParam)->hwndFrom;
			TVHITTESTINFO hit{};
			GetCursorPos(&hit.pt);
			ScreenToClient(tree, &hit.pt);
			const auto node = TreeView_HitTest(tree, &hit);
			if (node && !(hit.flags & TVHT_ONITEMBUTTON) && !TreeView_GetChild(tree, node)) {
				TreeView_SelectItem(tree, node);
				ActivateSelection(hwnd, *ctx);
				return TRUE;
			}
		}
		break;
	case WM_COMMAND:
		if (LOWORD(wParam) == IDC_GLOBAL_QUERY && HIWORD(wParam) == EN_CHANGE) {
			InvalidateRect(GetDlgItem(hwnd, IDC_GLOBAL_QUERY), nullptr, TRUE);
			KillTimer(hwnd, 1);
			ctx->queryChanged = true;
			if (!SetTimer(hwnd, 1, 140, nullptr)) Refresh(hwnd, *ctx);
			return TRUE;
		}
		if (LOWORD(wParam) == IDC_GLOBAL_OPTIONS) {
			RECT rect{};
			GetWindowRect(GetDlgItem(hwnd, IDC_GLOBAL_OPTIONS), &rect);
			ShowSearchOptions(hwnd, POINT{rect.left, rect.bottom});
			return TRUE;
		}
		if (LOWORD(wParam) == IDOK) {
			ActivateSelection(hwnd, *ctx);
			return TRUE;
		}
		if (LOWORD(wParam) == IDCANCEL) {
			DestroyWindow(hwnd);
			return TRUE;
		}
		break;
	case WM_CLOSE:
		DestroyWindow(hwnd);
		return TRUE;
	case WM_DESTROY:
		searchWindow = nullptr;
		searchContext = nullptr;
		delete ctx;
		return TRUE;
	}
	return FALSE;
}

} // namespace

void GlobalSearch_SetOptions(bool matchCase, bool wholeWord, bool useRegex) noexcept {
	g_searchMatchCase = matchCase;
	g_searchWholeWord = wholeWord;
	g_searchRegex = useRegex;
	if (searchContext) {
		searchContext->matchCase = matchCase;
		searchContext->wholeWord = wholeWord;
		searchContext->useRegex = useRegex;
	}
}

void GlobalSearch_GetOptions(bool &matchCase, bool &wholeWord, bool &useRegex) noexcept {
	matchCase = g_searchMatchCase;
	wholeWord = g_searchWholeWord;
	useRegex = g_searchRegex;
}

void GlobalSearch_SetHistory(LPCWSTR history) noexcept {
	g_searchHistory.clear();
	if (!history) return;
	std::wstring current;
	for (const wchar_t *p = history; *p; ++p) {
		if (*p == L'\\' && (p[1] == L'|' || p[1] == L'\\')) {
			current.push_back(p[1]);
			++p;
		} else if (*p == L'|') {
			if (!current.empty()) {
				g_searchHistory.push_back(current);
				current.clear();
				if (g_searchHistory.size() >= 10) return;
			}
		} else {
			current.push_back(*p);
		}
	}
	if (!current.empty() && g_searchHistory.size() < 10) g_searchHistory.push_back(std::move(current));
}

void GlobalSearch_SetScope(bool menu, bool tabs, bool text, bool recent) noexcept {
	g_scopeMenu = menu; g_scopeTabs = tabs; g_scopeText = text; g_scopeRecent = recent;
}

void GlobalSearch_GetScope(bool &menu, bool &tabs, bool &text, bool &recent) noexcept {
	menu = g_scopeMenu; tabs = g_scopeTabs; text = g_scopeText; recent = g_scopeRecent;
}

void GlobalSearch_GetHistory(LPWSTR history, int capacity) noexcept {
	if (!history || capacity <= 0) return;
	std::wstring serialized;
	for (size_t i = 0; i < g_searchHistory.size(); ++i) {
		if (i) serialized.push_back(L'|');
		AppendHistoryEntry(serialized, g_searchHistory[i]);
	}
	wcsncpy_s(history, static_cast<size_t>(capacity), serialized.c_str(), _TRUNCATE);
}

void GlobalSearch_Show(HINSTANCE resources, HWND owner, const HMENU &menu,
	const MRUList &recentFiles, GlobalSearchTabProvider tabProvider,
	GlobalSearchActionHandler handler, void *handlerContext) {
	if (searchWindow) {
		searchContext->tabProvider = tabProvider;
		Refresh(searchWindow, *searchContext);
		ApplyDialogTheme(searchWindow);
		ShowWindow(searchWindow, SW_SHOWNORMAL);
		SetForegroundWindow(searchWindow);
		SetFocus(GetDlgItem(searchWindow, IDC_GLOBAL_QUERY));
		return;
	}
	auto *context = new SearchContext{menu, &recentFiles, tabProvider, {}, {}, handler,
		handlerContext, false};
	context->chinese = Personal_IsChineseUI();
	context->matchCase = g_searchMatchCase;
	context->wholeWord = g_searchWholeWord;
	context->useRegex = g_searchRegex;
	searchWindow = CreateThemedDialogParam(resources, MAKEINTRESOURCE(IDD_GLOBAL_SEARCH), owner,
		SearchDialogProc, reinterpret_cast<LPARAM>(context));
	if (!searchWindow) {
		delete context;
		return;
	}
	context->scopeMenu = g_scopeMenu;
	context->scopeTabs = g_scopeTabs;
	context->scopeText = g_scopeText;
	context->scopeRecent = g_scopeRecent;
	searchContext = context;
	RECT ownerRect{}, searchRect{};
	GetWindowRect(owner, &ownerRect);
	GetWindowRect(searchWindow, &searchRect);
	const int dpi = GetWindowDPI(owner);
	int width = std::max(static_cast<int>(searchRect.right - searchRect.left), MulDiv(680, dpi, USER_DEFAULT_SCREEN_DPI));
	int height = searchRect.bottom - searchRect.top;
	int x = ownerRect.left + (ownerRect.right - ownerRect.left - width) / 2;
	int y = ownerRect.top + (ownerRect.bottom - ownerRect.top) * 14 / 100;
	MONITORINFO monitor{sizeof(monitor)};
	if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) {
		width = std::min(width, static_cast<int>(monitor.rcWork.right - monitor.rcWork.left));
		height = std::min(height, static_cast<int>(monitor.rcWork.bottom - monitor.rcWork.top));
		x = std::clamp(x, static_cast<int>(monitor.rcWork.left),
			std::max(static_cast<int>(monitor.rcWork.left), static_cast<int>(monitor.rcWork.right) - width));
		y = std::clamp(y, static_cast<int>(monitor.rcWork.top),
			std::max(static_cast<int>(monitor.rcWork.top), static_cast<int>(monitor.rcWork.bottom) - height));
	}
	SetWindowPos(searchWindow, nullptr,
		x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
	ShowWindow(searchWindow, SW_SHOWNORMAL);
	SetForegroundWindow(searchWindow);
	SetFocus(GetDlgItem(searchWindow, IDC_GLOBAL_QUERY));
}

bool GlobalSearch_HandleMessage(MSG *message) noexcept {
	return searchWindow && (message->hwnd == searchWindow || IsChild(searchWindow, message->hwnd))
		&& IsDialogMessageW(searchWindow, message);
}

void GlobalSearch_ApplyTheme() noexcept {
	if (searchWindow) ApplyDialogTheme(searchWindow);
}
