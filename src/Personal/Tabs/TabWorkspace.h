#pragma once

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "TabNoticeBar.h"
#include "TabEditorHost.h"

// A document keeps its identity when the strip changes order.
inline constexpr int TabAutosaveCount = 8;
struct WatchFileInformation {
	FILETIME	ftLastWriteTime;
	DWORD		nFileSizeHigh;
	DWORD		nFileSizeLow;
};

struct TabDiskStamp {
	FILETIME lastWrite{};
	DWORD sizeHigh = 0;
	DWORD sizeLow = 0;
	bool exists = false;

	static TabDiskStamp Read(LPCWSTR path) noexcept {
		WIN32_FILE_ATTRIBUTE_DATA data{};
		if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) return {};
		return {data.ftLastWriteTime, data.nFileSizeHigh, data.nFileSizeLow, true};
	}
	bool operator==(const TabDiskStamp &other) const noexcept {
		return exists == other.exists && sizeHigh == other.sizeHigh && sizeLow == other.sizeLow
			&& CompareFileTime(&lastWrite, &other.lastWrite) == 0;
	}
};

struct TabPendingSave {
	WCHAR target[MAX_PATH]{};
	int flags = 0;
	int encoding = 0;
	DWORD revision = 0;
	bool allowDataLoss = false;
	TabDiskStamp diskStamp{};
};

struct DocumentTab {
	std::uintptr_t id = 0;
	TabDocumentNotices notices{};
	TabEditorHost editor{};
	WCHAR path[MAX_PATH + 40]{};
	WCHAR excerpt[128]{};
	EditFileVars fileVars{};
	WatchFileInformation watchedFile{};
	TabDiskStamp openedFile{};
	TabDiskStamp noticedFile{};
	TabPendingSave pendingSave{};
	int watchingMode = 0;
	bool resetFileWatching = false;
	bool modified = false;
	bool readOnlyFile = false;
	bool readOnlyMode = false;
	bool pinned = false;
	bool largeFileMode = false;
	bool autoSaveTimer = false;
	int encoding = 0;
	int originalEncoding = 0;
	int eolMode = 0;
	int lexerID = NP2LEX_TEXTFILE;
	int lexerLanguage = 0;
	std::wstring syntaxScheme;
	DWORD revision = 0;
	DWORD savedRevision = 0;
	LPWSTR autoSavePaths[TabAutosaveCount]{};
	int autoSaveSize = 0;
};

class TabWorkspace {
public:
	std::vector<DocumentTab> documents;
	size_t active = 0;

	DocumentTab &Add() {
		auto &tab = documents.emplace_back();
		tab.id = nextId++;
		return tab;
	}

	DocumentTab &Current() noexcept { return documents[active]; }

	void Reorder(size_t from, size_t to) noexcept {
		const auto id = Current().id;
		auto begin = documents.begin();
		if (from < to) std::rotate(begin + from, begin + from + 1, begin + to + 1);
		else if (to < from) std::rotate(begin + to, begin + from, begin + from + 1);
		active = std::find_if(begin, documents.end(), [id](const auto &tab) { return tab.id == id; }) - begin;
	}
private:
	std::uintptr_t nextId = 1;
};
