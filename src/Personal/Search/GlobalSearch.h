#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "Scintilla.h"

struct MRUList;

enum class GlobalSearchAction { None, Command, File, TextPosition, Tab, TabText };

struct GlobalSearchTab {
	std::wstring title;
	HANDLE document = nullptr;
};

struct GlobalSearchResult {
	GlobalSearchAction action = GlobalSearchAction::None;
	UINT command = 0;
	Sci_Position position = 0;
	Sci_Position length = 0;
	size_t tabIndex = 0;
	HANDLE document = nullptr;
	wchar_t path[MAX_PATH]{};
};

using GlobalSearchActionHandler = void (*)(const GlobalSearchResult &result, void *context);
using GlobalSearchTabProvider = std::vector<GlobalSearchTab> (*)(void *context);

void GlobalSearch_Show(HINSTANCE resources, HWND owner, const HMENU &menu,
	const MRUList &recentFiles, GlobalSearchTabProvider tabProvider,
	GlobalSearchActionHandler handler, void *context);
void GlobalSearch_SetOptions(bool matchCase, bool wholeWord, bool useRegex) noexcept;
void GlobalSearch_SetHistory(LPCWSTR history) noexcept;
void GlobalSearch_GetHistory(LPWSTR history, int capacity) noexcept;
void GlobalSearch_SetScope(bool menu, bool tabs, bool text, bool recent) noexcept;
void GlobalSearch_GetScope(bool &menu, bool &tabs, bool &text, bool &recent) noexcept;
void GlobalSearch_GetOptions(bool &matchCase, bool &wholeWord, bool &useRegex) noexcept;
bool GlobalSearch_HandleMessage(MSG *message) noexcept;
void GlobalSearch_ApplyTheme() noexcept;
