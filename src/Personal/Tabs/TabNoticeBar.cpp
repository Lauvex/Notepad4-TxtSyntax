#include "TabNoticeBar.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include "config.h"
#include "SciCall.h"
#include "Helpers.h"
#include "Personal/Theme/PersonalThemes.h"
#include "resource.h"

namespace {

constexpr int EndingPicker = 1;
constexpr int ApplyNotice = 2;
constexpr int DismissNotice = 3;

void SetLocalizedText(HWND control, UINT resource) noexcept {
	WCHAR text[256]{};
	GetString(resource, text, COUNTOF(text));
	SetWindowTextW(control, text);
}

}

bool TabNoticeBar::Create(HWND owner) noexcept {
	window = CreateWindowExW(0, WC_STATICW, nullptr, WS_CHILD | WS_CLIPCHILDREN,
		0, 0, 0, 0, owner, nullptr, g_hInstance, nullptr);
	if (!window) return false;
	SetWindowSubclass(window, WindowProc, 0, reinterpret_cast<DWORD_PTR>(this));
	auto create = [&](LPCWSTR type, DWORD style, UINT_PTR id) {
		const HWND control = CreateWindowExW(0, type, nullptr, WS_CHILD | style, 0, 0, 0, 0, window,
			reinterpret_cast<HMENU>(id), g_hInstance, nullptr);
		if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : GetStockObject(DEFAULT_GUI_FONT)), 0);
		return control;
	};
	text = create(WC_STATICW, SS_NOPREFIX | SS_CENTERIMAGE | SS_ENDELLIPSIS | WS_VISIBLE, 0);
	endings = create(WC_COMBOBOXW, CBS_DROPDOWNLIST | WS_TABSTOP, EndingPicker);
	action = create(WC_BUTTONW, BS_PUSHBUTTON | WS_TABSTOP, ApplyNotice);
	dismiss = create(WC_BUTTONW, BS_PUSHBUTTON | WS_VISIBLE | WS_TABSTOP, DismissNotice);
	if (!text || !endings || !action || !dismiss) {
		Destroy();
		return false;
	}
	for (LPCWSTR ending : {L"CRLF", L"CR", L"LF"}) {
		SendMessageW(endings, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ending));
	}
	return true;
}

void TabNoticeBar::Show(HWND owner, std::uintptr_t id, const TabDocumentNotices &notices, bool readOnly) noexcept {
	const TabNoticeKind next = notices.Next();
	if (next == TabNoticeKind::None) {
		kind = next;
		documentId = 0;
		if (window) ShowWindow(window, SW_HIDE);
		return;
	}
	if (!window && !Create(owner)) return;
	const bool newSelection = id != documentId || kind != next;
	documentId = id;
	kind = next;
	UINT label = IDS_TAB_NOTICE_EOL;
	UINT accept = IDS_TAB_NOTICE_CONVERT;
	UINT reject = IDS_TAB_NOTICE_KEEP;
	switch (kind) {
	case TabNoticeKind::MixedLineEndings:
		break;
	case TabNoticeKind::EncodingFallback:
		label = IDS_TAB_NOTICE_ENCODING;
		accept = 0;
		reject = IDS_TAB_NOTICE_DISMISS;
		break;
	case TabNoticeKind::ChangedOnDisk:
		label = IDS_TAB_NOTICE_CHANGED;
		accept = IDS_TAB_NOTICE_RELOAD;
		break;
	case TabNoticeKind::MissingOnDisk:
		label = IDS_TAB_NOTICE_MISSING;
		accept = IDS_TAB_NOTICE_RECREATE;
		break;
	case TabNoticeKind::SaveConflict:
		label = IDS_TAB_NOTICE_SAVE_CONFLICT;
		accept = IDS_TAB_NOTICE_OVERWRITE;
		break;
	case TabNoticeKind::EncodingLoss:
		label = IDS_TAB_NOTICE_ENCODING_LOSS;
		accept = IDS_TAB_NOTICE_SAVE_ANYWAY;
		break;
	default:
		return;
	}
	if (kind == TabNoticeKind::MixedLineEndings) {
		WCHAR format[96]{}, message[160]{}, crlf[24]{}, lf[24]{}, cr[24]{};
		GetString(label, format, COUNTOF(format));
		swprintf_s(crlf, L"%zu", notices.lineEndings[0]);
		swprintf_s(lf, L"%zu", notices.lineEndings[2]);
		swprintf_s(cr, L"%zu", notices.lineEndings[1]);
		wsprintfW(message, format, crlf, lf, cr);
		SetWindowTextW(text, message);
	} else {
		SetLocalizedText(text, label);
	}
	SetLocalizedText(dismiss, reject);
	if (accept) SetLocalizedText(action, accept);
	ShowWindow(action, accept ? SW_SHOWNA : SW_HIDE);
	ShowWindow(endings, kind == TabNoticeKind::MixedLineEndings ? SW_SHOWNA : SW_HIDE);
	if (newSelection && kind == TabNoticeKind::MixedLineEndings) {
		SendMessageW(endings, CB_SETCURSEL, notices.suggestedEnding, 0);
	}
	EnableWindow(action, kind != TabNoticeKind::MixedLineEndings || !readOnly);
	ShowWindow(window, SW_SHOWNA);
	InvalidateRect(window, nullptr, TRUE);
}

void TabNoticeBar::Destroy() noexcept {
	if (window) DestroyWindow(window);
	window = nullptr;
	font = nullptr;
	documentId = 0;
	kind = TabNoticeKind::None;
}

void TabNoticeBar::SetFont(HFONT value) noexcept {
	font = value;
	if (!window) return;
	for (const HWND control : {text, endings, action, dismiss}) {
		SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
	}
}

int TabNoticeBar::Layout(int x, int y, int width, UINT dpi) noexcept {
	if (!Visible()) return 0;
	const auto scale = [dpi](int value) { return MulDiv(value, dpi, USER_DEFAULT_SCREEN_DPI); };
	const int padding = scale(8);
	const int controlHeight = scale(26);
	const int buttonWidth = scale(104);
	const int comboWidth = scale(78);
	const bool mixed = kind == TabNoticeKind::MixedLineEndings;
	const bool hasAction = kind != TabNoticeKind::EncodingFallback;
	const int controls = buttonWidth + (hasAction ? buttonWidth + padding : 0) + (mixed ? comboWidth + padding : 0);
	const bool stacked = width < controls + scale(300);
	const int height = controlHeight * (stacked ? 2 : 1) + 2 * padding;
	const int controlsY = padding + (stacked ? controlHeight : 0);
	const int labelWidth = stacked ? width - 2 * padding : width - controls - 3 * padding;
	int left = std::max(padding, width - controls - padding);
	constexpr UINT position = SWP_NOACTIVATE | SWP_NOZORDER;
	SetWindowPos(window, nullptr, x, y, width, height, position);
	SetWindowPos(text, nullptr, padding, padding, std::max(0, labelWidth), controlHeight, position);
	if (mixed) {
		SetWindowPos(endings, nullptr, left, controlsY, comboWidth, scale(130), position);
		left += comboWidth + padding;
	}
	if (hasAction) {
		SetWindowPos(action, nullptr, left, controlsY, buttonWidth, controlHeight, position);
		left += buttonWidth + padding;
	}
	SetWindowPos(dismiss, nullptr, left, controlsY, buttonWidth, controlHeight, position);
	return height;
}

LRESULT CALLBACK TabNoticeBar::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam,
	UINT_PTR id, DWORD_PTR data) noexcept {
	auto &bar = *reinterpret_cast<TabNoticeBar *>(data);
	switch (message) {
	case WM_COMMAND:
		if (lParam && HIWORD(wParam) == BN_CLICKED && (LOWORD(wParam) == ApplyNotice || LOWORD(wParam) == DismissNotice)) {
			const LPARAM choice = LOWORD(wParam) == DismissNotice ? TabNoticeDismiss
				: bar.kind == TabNoticeKind::MixedLineEndings ? SendMessageW(bar.endings, CB_GETCURSEL, 0, 0) : 0;
			SendMessageW(GetParent(hwnd), TabNoticeActionMessage, bar.documentId, choice);
			return 0;
		}
		break;
	case WM_CTLCOLORSTATIC: {
		const HDC dc = reinterpret_cast<HDC>(wParam);
		const auto colors = PersonalTheme_DialogColors();
		SetTextColor(dc, colors.text);
		SetBkColor(dc, colors.panel);
		SetDCBrushColor(dc, colors.panel);
		return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
	}
	case WM_ERASEBKGND: {
		const HDC dc = reinterpret_cast<HDC>(wParam);
		const auto colors = PersonalTheme_DialogColors();
		SetDCBrushColor(dc, colors.panel);
		RECT area{};
		GetClientRect(hwnd, &area);
		FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
		return 1;
	}
	case WM_NCDESTROY:
		RemoveWindowSubclass(hwnd, WindowProc, id);
		break;
	}
	return DefSubclassProc(hwnd, message, wParam, lParam);
}
