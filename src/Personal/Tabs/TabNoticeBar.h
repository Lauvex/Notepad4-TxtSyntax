#pragma once

#include <windows.h>
#include <cstdint>

enum class TabNoticeKind {
	None, MixedLineEndings, EncodingFallback, ChangedOnDisk, MissingOnDisk, SaveConflict, EncodingLoss,
};

struct TabDocumentNotices {
	bool mixedLineEndings = false;
	bool encodingFallback = false;
	bool changedOnDisk = false;
	bool missingOnDisk = false;
	bool saveConflict = false;
	bool encodingLoss = false;
	int suggestedEnding = 0;
	size_t lineEndings[3]{};

	TabNoticeKind Next() const noexcept {
		if (encodingLoss) return TabNoticeKind::EncodingLoss;
		if (saveConflict) return TabNoticeKind::SaveConflict;
		if (missingOnDisk) return TabNoticeKind::MissingOnDisk;
		if (changedOnDisk) return TabNoticeKind::ChangedOnDisk;
		if (encodingFallback) return TabNoticeKind::EncodingFallback;
		return mixedLineEndings ? TabNoticeKind::MixedLineEndings : TabNoticeKind::None;
	}
};

inline constexpr UINT TabNoticeActionMessage = WM_APP + 10;
inline constexpr LPARAM TabNoticeDismiss = -1;

class TabNoticeBar {
public:
	void Show(HWND owner, std::uintptr_t documentId, const TabDocumentNotices &notices, bool readOnly) noexcept;
	void Destroy() noexcept;
	void SetFont(HFONT value) noexcept;
	int Layout(int x, int y, int width, UINT dpi) noexcept;
	bool Visible() const noexcept { return kind != TabNoticeKind::None && window; }

private:
	HWND window{}, text{}, endings{}, action{}, dismiss{};
	HFONT font{};
	std::uintptr_t documentId{};
	TabNoticeKind kind{};
	bool Create(HWND owner) noexcept;
	static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
		UINT_PTR id, DWORD_PTR data) noexcept;
};
