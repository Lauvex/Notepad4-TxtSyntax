// Theme management dialog for Notepad4 TxtSyntax.
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include <cwctype>
#include "config.h"
#include "DarkMode.h"
#include "SciCall.h"
#include "Helpers.h"
#include "VectorISA.h"
#include "GraphicUtils.h"
#include "Dialogs.h"
#include "Notepad4.h"
#include "Styles.h"
#include "Personal/Theme/PersonalThemes.h"
#include "Personal/Theme/ThemeEditor.h"
#include "resource.h"

namespace {

struct ThemeEditorLabel {
	LPCWSTR english, chinese;
	constexpr LPCWSTR Get(bool localized) const noexcept { return localized ? chinese : english; }
};

constexpr ThemeEditorLabel presetNames[] = {
	{L"Official Light", L"官方浅色"}, {L"Official Dark", L"官方暗色"},
	{L"Solarized · Light", L"日光 · 浅色"}, {L"Tango Warm · Dark", L"暖棕 · 暗色"},
	{L"Gruvbox · Dark", L"复古 · 暗色"}, {L"Gruvbox · Light", L"复古 · 浅色"},
	{L"Graphite · Light", L"石墨 · 浅色"}, {L"Graphite · Dark", L"石墨 · 暗色"},
	{L"Mist Blue · Light", L"雾蓝 · 浅色"}, {L"Mist Blue · Dark", L"雾蓝 · 暗色"},
	{L"Pine · Light", L"松林 · 浅色"}, {L"Pine · Dark", L"松林 · 暗色"},
	{L"Plum · Light", L"烟紫 · 浅色"}, {L"Plum · Dark", L"烟紫 · 暗色"},
	{L"Sandstone · Light", L"砂岩 · 浅色"}, {L"Sandstone · Dark", L"砂岩 · 暗色"},
};
static_assert(COUNTOF(presetNames) == StyleTheme_PresetMax + 1);

constexpr ThemeEditorLabel interfaceColorNames[] = {
	{L"Title bar", L"标题栏"}, {L"Menu", L"菜单"}, {L"Toolbar", L"工具栏"},
	{L"Tabs", L"标签栏"}, {L"Status bar", L"状态栏"}, {L"Interface text", L"界面文字"},
	{L"Borders", L"界面边框"}, {L"Hover", L"悬停背景"}, {L"Menu selection", L"菜单选中项"},
};
constexpr ThemeEditorLabel editorColorNames[] = {
	{L"Editor text", L"编辑区文字"}, {L"Editor background", L"编辑区背景"},
	{L"Line number text", L"行号文字"}, {L"Line number background", L"行号栏背景"},
	{L"Current line background", L"当前行背景"}, {L"Selection", L"选区"},
	{L"Caret", L"光标"}, {L"Long line marker", L"长行标记"},
	{L"TXT heading", L"TXT 标题"}, {L"TXT comment", L"TXT 注释"}, {L"TXT link", L"TXT 链接"},
	{L"TXT variable", L"TXT 变量"}, {L"TXT number", L"TXT 数字"}, {L"TXT operator", L"TXT 运算符"},
	{L"TXT string", L"TXT 字符串"}, {L"TXT separator", L"TXT 分隔线"}, {L"TXT symbol", L"TXT 符号"},
};
static_assert(COUNTOF(interfaceColorNames) == COUNTOF(chromeColorSettings));
static_assert(COUNTOF(editorColorNames) == ThemeColor_Count);

constexpr int interfaceColorCount = COUNTOF(chromeColorSettings);
constexpr int themeColorCount = interfaceColorCount + ThemeColor_Count;

struct ThemeEditorContext {
	HWND owner;
	bool chinese;
	ThemeEditorSwitch switchTheme;
	ThemeEditorRepaint repaint;
	ThemeEditorIsFileOpen isFileOpen;
	ChromePalette originalChrome, chrome;
	ThemeEditorPalette originalEditor, editor;
	COLORREF customColors[16]{};
	WCHAR originalName[64]{}, name[64]{};
	bool updatingHex = false;
	bool applied = true;

	COLORREF &Color(int row) noexcept {
		return row < interfaceColorCount ? chrome.*(chromeColorSettings[row].color)
			: editor.colors[row - interfaceColorCount];
	}
	ThemeEditorPalette Changes() const noexcept {
		ThemeEditorPalette result{};
		for (int i = 0; i < ThemeColor_Count; ++i) {
			result.colors[i] = editor.colors[i] != originalEditor.colors[i] ? editor.colors[i] : CLR_INVALID;
		}
		return result;
	}
	bool IsEdited() const noexcept {
		if (lstrcmpW(name, originalName) != 0) return true;
		for (const auto &entry : chromeColorSettings) {
			if (chrome.*(entry.color) != originalChrome.*(entry.color)) return true;
		}
		return !std::equal(editor.colors, editor.colors + ThemeColor_Count, originalEditor.colors);
	}
	void Load() noexcept {
		originalChrome = chrome = Chrome_GetEditablePalette();
		if (!chrome.enabled) {
			chrome = {false, GetSysColor(COLOR_3DFACE), GetSysColor(COLOR_MENU), GetSysColor(COLOR_3DFACE),
				GetSysColor(COLOR_3DFACE), GetSysColor(COLOR_WINDOWTEXT), GetSysColor(COLOR_3DSHADOW),
				GetSysColor(COLOR_3DLIGHT), GetSysColor(COLOR_3DFACE)};
			originalChrome = chrome;
		}
		originalEditor = editor = Style_ReadThemeEditorPalette();
		originalName[0] = L'\0';
		if (StyleTheme_IsCustom(styleThemeActive)) {
			ThemePreset_GetName(styleThemeActive, chinese, originalName, COUNTOF(originalName));
		}
		lstrcpyW(name, originalName);
		applied = true;
	}
};

static void ThemeEditor_SetHex(HWND dialog, ThemeEditorContext &context, int row) noexcept {
	WCHAR hex[8]{};
	wsprintf(hex, L"#%06X", ColorToRGBHex(context.Color(row)));
	context.updatingHex = true;
	SetDlgItemTextW(dialog, IDC_THEME_HEX, hex);
	context.updatingHex = false;
	EnableWindow(GetDlgItem(dialog, IDOK), context.applied);
}

static void ThemeEditor_FitField(HWND dialog, int fieldId, int anchorId) noexcept {
	const HWND field = GetDlgItem(dialog, fieldId);
	RECT frame{}, anchor{};
	GetWindowRect(field, &frame);
	GetWindowRect(GetDlgItem(dialog, anchorId), &anchor);
	MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT *>(&frame), 2);
	MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT *>(&anchor), 2);
	const int height = GetSingleLineEditHeight(field);
	SetWindowPos(field, nullptr, frame.left, anchor.top + (anchor.bottom - anchor.top - height) / 2,
		frame.right - frame.left, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void ThemeEditor_UpdatePreview(HWND dialog, ThemeEditorContext &context) noexcept {
	context.applied = Style_PreviewThemeEditorPalette(context.Changes());
	if (context.applied) {
		Chrome_PreviewPalette(&context.chrome);
		context.repaint();
	}
	EnableWindow(GetDlgItem(dialog, IDOK), context.applied);
	InvalidateRect(GetDlgItem(dialog, IDC_THEME_COLORS), nullptr, FALSE);
	InvalidateRect(GetDlgItem(dialog, IDC_THEME_SAMPLE), nullptr, FALSE);
}

static void ThemeEditor_RefreshChoices(HWND dialog, ThemeEditorContext &context) noexcept {
	const HWND combo = GetDlgItem(dialog, IDC_THEME_PRESET);
	SendMessageW(combo, CB_RESETCONTENT, 0, 0);
	for (int theme = StyleTheme_Default; theme <= StyleTheme_Max; ++theme) {
		if (!ThemePreset_Exists(theme)) continue;
		WCHAR name[80]{};
		if (StyleTheme_IsCustom(theme)) ThemePreset_GetName(theme, context.chinese, name, COUNTOF(name));
		else lstrcpyW(name, presetNames[theme].Get(context.chinese));
		const LRESULT index = SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
		if (index >= 0) {
			SendMessageW(combo, CB_SETITEMDATA, index, theme);
			if (theme == styleThemeActive) SendMessageW(combo, CB_SETCURSEL, index, 0);
		}
	}
}

static void ThemeEditor_LoadSelection(HWND dialog, ThemeEditorContext &context) noexcept {
	context.Load();
	const bool editable = StyleTheme_IsCustom(styleThemeActive);
	for (int id : {IDC_THEME_HEX, IDC_THEME_PICK, IDC_THEME_OPEN_INI, IDC_THEME_DELETE, IDC_THEME_NAME, IDC_THEME_RESET}) {
		EnableWindow(GetDlgItem(dialog, id), editable);
	}
	EnableWindow(GetDlgItem(dialog, IDC_THEME_COPY), !editable);
	// Built-in presets that are generated in code have no INI to export.
	const LPCWSTR exportPath = ThemePreset_GetPath(styleThemeActive, !StyleTheme_IsCustom(styleThemeActive));
	EnableWindow(GetDlgItem(dialog, IDC_THEME_EXPORT),
		exportPath && *exportPath && PathFileExistsW(exportPath));
	SetDlgItemTextW(dialog, IDC_THEME_NAME, context.name);
	SetDlgItemTextW(dialog, IDOK, editable ? (context.chinese ? L"保存" : L"Save") : (context.chinese ? L"应用" : L"Apply"));
	const int row = static_cast<int>(SendDlgItemMessageW(dialog, IDC_THEME_COLORS, LB_GETCURSEL, 0, 0));
	if (row >= 0) ThemeEditor_SetHex(dialog, context, row);
	InvalidateRect(GetDlgItem(dialog, IDC_THEME_COLORS), nullptr, FALSE);
	InvalidateRect(GetDlgItem(dialog, IDC_THEME_SAMPLE), nullptr, FALSE);
}

static bool ThemeEditor_ConfirmDiscard(HWND dialog, const ThemeEditorContext &context) noexcept {
	return !context.IsEdited() || ShowCenteredMessageBox(dialog,
		context.chinese ? L"放弃当前预设中尚未保存的颜色更改？" : L"Discard unsaved color changes to this preset?",
		context.chinese ? L"编辑预设配色" : L"Edit Preset Colors", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES;
}

static void ThemeEditor_ShowWriteError(HWND dialog, const ThemeEditorContext &context) noexcept {
	WCHAR error[128]{};
	GetString(IDS_WRITEINI_FAIL, error, COUNTOF(error));
	ShowCenteredMessageBox(dialog, error, context.chinese ? L"管理主题" : L"Manage Themes", MB_OK | MB_ICONERROR);
}

static bool ThemeEditor_Save(HWND dialog, const ThemeEditorContext &context) noexcept {
	if (!StyleTheme_IsCustom(styleThemeActive) || !context.IsEdited()) return true;
	const LPCWSTR path = Style_GetThemeFilePath();
	if (context.isFileOpen(path)) {
		ShowCenteredMessageBox(dialog, context.chinese ? L"此预设的 INI 文件已打开。请关闭该文件后再保存窗口中的配色。"
			: L"This preset’s INI file is open. Close it before saving colors from this window.",
			context.chinese ? L"编辑预设配色" : L"Edit Preset Colors", MB_OK | MB_ICONINFORMATION);
		return false;
	}
	WCHAR directory[MAX_PATH]{}, temporary[MAX_PATH]{};
	lstrcpynW(directory, path, COUNTOF(directory));
	if (PathRemoveFileSpecW(directory) && GetTempFileNameW(directory, L"N4C", 0, temporary)) {
		const DWORD attributes = GetFileAttributesW(path);
		const bool copied = attributes != INVALID_FILE_ATTRIBUTES ? CopyFileW(path, temporary, FALSE) != FALSE
			: GetLastError() == ERROR_FILE_NOT_FOUND;
		if (copied && CreateIniFile(temporary)
			&& Chrome_WritePaletteChanges(temporary, context.originalChrome, context.chrome)
			&& Style_WriteThemeEditorPalette(temporary, context.Changes())
			&& (lstrcmpW(context.originalName, context.name) == 0
				|| WritePrivateProfileStringW(L"Theme Preset", L"Name", *context.name ? context.name : nullptr, temporary))) {
			WritePrivateProfileStringW(nullptr, nullptr, nullptr, temporary);
			if (MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
				return true;
			}
		}
		DeleteFileW(temporary);
	}
	ThemeEditor_ShowWriteError(dialog, context);
	return false;
}

static void ThemeEditor_CopyPreset(HWND dialog, ThemeEditorContext &context) noexcept {
	if (StyleTheme_IsCustom(styleThemeActive)) return;
	HMENU menu = CreatePopupMenu();
	if (!menu) return;
	for (int slot = StyleTheme_Custom1; slot <= StyleTheme_Custom3; ++slot) {
		WCHAR label[96]{};
		if (ThemePreset_Exists(slot)) ThemePreset_GetName(slot, context.chinese, label, COUNTOF(label));
		else wsprintf(label, context.chinese ? L"自定义 %d（空）" : L"Custom %d (empty)", slot - StyleTheme_Custom1 + 1);
		AppendMenuW(menu, MF_STRING, slot, label);
	}
	RECT button{};
	GetWindowRect(GetDlgItem(dialog, IDC_THEME_COPY), &button);
	const int slot = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, button.left, button.bottom, 0, dialog, nullptr);
	DestroyMenu(menu);
	if (!StyleTheme_IsCustom(slot)) return;
	if (context.isFileOpen(ThemePreset_GetPath(slot, false))) {
		ShowCenteredMessageBox(dialog, context.chinese ? L"请先关闭此自定义主题的 INI 文件。" : L"Close this custom theme's INI file first.",
			context.chinese ? L"管理主题" : L"Manage Themes", MB_OK | MB_ICONINFORMATION);
		return;
	}
	if (ThemePreset_Exists(slot) && ShowCenteredMessageBox(dialog,
		context.chinese ? L"用当前预设覆盖这个自定义主题？" : L"Replace this custom theme with the current preset?",
		context.chinese ? L"管理主题" : L"Manage Themes", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;
	if (!ThemePreset_Create(slot, styleThemeActive)) {
		ThemeEditor_ShowWriteError(dialog, context);
		return;
	}
	Chrome_PreviewPalette(nullptr);
	context.switchTheme(context.owner, slot);
	ThemeEditor_RefreshChoices(dialog, context);
	ThemeEditor_LoadSelection(dialog, context);
}

static void ThemeEditor_DeleteSlot(HWND dialog, ThemeEditorContext &context) noexcept {
	const int slot = styleThemeActive;
	if (!StyleTheme_IsCustom(slot)) return;
	const LPCWSTR path = ThemePreset_GetPath(slot, false);
	if (context.isFileOpen(path)) {
		ShowCenteredMessageBox(dialog, context.chinese ? L"请先关闭此自定义主题的 INI 文件。" : L"Close this custom theme's INI file first.",
			context.chinese ? L"管理主题" : L"Manage Themes", MB_OK | MB_ICONINFORMATION);
		return;
	}
	if (ShowCenteredMessageBox(dialog, context.chinese ? L"删除这个自定义主题？" : L"Delete this custom theme?",
		context.chinese ? L"管理主题" : L"Manage Themes", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;
	const int base = ThemePreset_GetBase(slot);
	if (!DeleteFileW(path)) {
		ThemeEditor_ShowWriteError(dialog, context);
		return;
	}
	ThemePreset_RefreshSlots();
	Chrome_PreviewPalette(nullptr);
	context.switchTheme(context.owner, base);
	ThemeEditor_RefreshChoices(dialog, context);
	ThemeEditor_LoadSelection(dialog, context);
}

static bool PickThemeFile(HWND owner, bool save, bool chinese, WCHAR *path, DWORD capacity) noexcept {
	OPENFILENAMEW picker{sizeof(picker)};
	picker.hwndOwner = owner;
	picker.lpstrFilter = chinese
		? L"主题 INI (*.ini)\0*.ini\0所有文件 (*.*)\0*.*\0"
		: L"Theme INI (*.ini)\0*.ini\0All files (*.*)\0*.*\0";
	picker.lpstrFile = path;
	picker.nMaxFile = capacity;
	picker.lpstrDefExt = L"ini";
	picker.Flags = OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
	return (save ? GetSaveFileNameW(&picker) : GetOpenFileNameW(&picker)) != FALSE;
}

static void ThemeEditor_ImportTheme(HWND dialog, ThemeEditorContext &context) noexcept {
	WCHAR source[MAX_PATH]{};
	if (!PickThemeFile(dialog, false, context.chinese, source, COUNTOF(source))) return;
	HMENU menu = CreatePopupMenu();
	if (!menu) return;
	for (int slot = StyleTheme_Custom1; slot <= StyleTheme_Custom3; ++slot) {
		WCHAR label[96]{};
		if (ThemePreset_Exists(slot)) ThemePreset_GetName(slot, context.chinese, label, COUNTOF(label));
		else wsprintf(label, context.chinese ? L"自定义 %d（空）" : L"Custom %d (empty)", slot - StyleTheme_Custom1 + 1);
		AppendMenuW(menu, MF_STRING, slot, label);
	}
	RECT button{};
	GetWindowRect(GetDlgItem(dialog, IDC_THEME_IMPORT), &button);
	const int slot = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, button.left, button.bottom, 0, dialog, nullptr);
	DestroyMenu(menu);
	if (!StyleTheme_IsCustom(slot)) return;
	const LPCWSTR target = ThemePreset_GetPath(slot, false);
	if (!*target) return;
	if (context.isFileOpen(target)) {
		ShowCenteredMessageBox(dialog, context.chinese ? L"请先关闭此自定义主题的 INI 文件。" : L"Close this custom theme's INI file first.",
			context.chinese ? L"管理主题" : L"Manage Themes", MB_OK | MB_ICONINFORMATION);
		return;
	}
	if (ThemePreset_Exists(slot) && ShowCenteredMessageBox(dialog,
		context.chinese ? L"用导入的主题覆盖这个自定义主题？" : L"Replace this custom theme with the imported file?",
		context.chinese ? L"管理主题" : L"Manage Themes", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;
	WCHAR directory[MAX_PATH]{};
	lstrcpynW(directory, target, COUNTOF(directory));
	if (PathRemoveFileSpecW(directory)) CreateDirectoryW(directory, nullptr);
	if (!CopyFileW(source, target, FALSE)) {
		ThemeEditor_ShowWriteError(dialog, context);
		return;
	}
	WCHAR base[32]{};
	GetPrivateProfileStringW(L"Theme Preset", L"Base", L"", base, COUNTOF(base), target);
	if (!*base) {
		WCHAR value[16]{};
		wsprintf(value, L"%d", ThemePreset_GetBase(styleThemeActive));
		WritePrivateProfileStringW(L"Theme Preset", L"Base", value, target);
	}
	WritePrivateProfileStringW(nullptr, nullptr, nullptr, target);
	ThemePreset_RefreshSlots();
	Chrome_PreviewPalette(nullptr);
	context.switchTheme(context.owner, slot);
	ThemeEditor_RefreshChoices(dialog, context);
	ThemeEditor_LoadSelection(dialog, context);
}

static void ThemeEditor_ExportTheme(HWND dialog, ThemeEditorContext &context) noexcept {
	const int theme = styleThemeActive;
	const LPCWSTR source = ThemePreset_GetPath(theme, !StyleTheme_IsCustom(theme));
	if (!source || !*source || !PathFileExistsW(source)) {
		ShowCenteredMessageBox(dialog, context.chinese ? L"找不到当前主题的 INI 文件。" : L"Could not locate the current theme INI file.",
			context.chinese ? L"管理主题" : L"Manage Themes", MB_OK | MB_ICONERROR);
		return;
	}
	WCHAR target[MAX_PATH]{};
	lstrcpynW(target, source, COUNTOF(target));
	if (!PickThemeFile(dialog, true, context.chinese, target, COUNTOF(target))) return;
	if (lstrcmpiW(source, target) == 0) return;
	if (!CopyFileW(source, target, FALSE)) {
		ShowCenteredMessageBox(dialog, context.chinese ? L"导出主题失败。" : L"Could not export the theme.",
			context.chinese ? L"管理主题" : L"Manage Themes", MB_OK | MB_ICONERROR);
	}
}

static void ThemeEditor_Fill(HDC dc, const RECT &rect, COLORREF color) noexcept {
	SetDCBrushColor(dc, color);
	FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

static void ThemeEditor_DrawSample(HWND dialog, const DRAWITEMSTRUCT &item, const ThemeEditorContext &context) noexcept {
	const auto &ui = context.chrome;
	const auto &color = context.editor.colors;
	const HDC dc = item.hDC;
	const int saved = SaveDC(dc);
	SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)));
	SetBkMode(dc, TRANSPARENT);
	RECT area = item.rcItem;
	SetDCBrushColor(dc, ui.border);
	FrameRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
	InflateRect(&area, -1, -1);
	ThemeEditor_Fill(dc, area, color[ThemeColor_EditorBackground]);
	TEXTMETRICW metrics{};
	GetTextMetricsW(dc, &metrics);
	const int row = metrics.tmHeight * 3 / 2;
	int y = area.top;
	auto line = [&](int x, int top, int right, LPCWSTR text, COLORREF fore, COLORREF back) {
		RECT band{x, top, right, top + row};
		ThemeEditor_Fill(dc, band, back);
		band.left += 6;
		band.right -= 4;
		SetTextColor(dc, fore);
		DrawTextW(dc, text, -1, &band, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	};
	auto band = [&](LPCWSTR text, COLORREF background) {
		line(area.left, y, area.right, text, ui.text, background);
		y += row;
	};
	band(context.chinese ? L"示例.txt - Notepad4" : L"Sample.txt - Notepad4", ui.title);
	band(context.chinese ? L"文件    编辑    搜索    查看" : L"File    Edit    Search    View", ui.menu);
	band(context.chinese ? L"新建    打开    保存" : L"New    Open    Save", ui.toolbar);
	band(context.chinese ? L"示例.txt" : L"Sample.txt", ui.tabs);
	const int textX = area.left + row + 3;
	const int statusY = area.bottom - row;
	ThemeEditor_Fill(dc, {area.left, y, textX, statusY}, color[ThemeColor_LineNumberBackground]);
	const COLORREF editorBack = color[ThemeColor_EditorBackground];
	const COLORREF selected = Chrome_MixColor(editorBack, color[ThemeColor_Selection], 35);
	const LPCWSTR lines[] = {context.chinese ? L"# 示例项目" : L"# Sample project",
		context.chinese ? L"// 注释文字" : L"// A comment", L"https://example.test", L"items = 42",
		context.chinese ? L"选中的文本" : L"Selected text", L"\"sample.txt\""};
	const COLORREF fore[] = {color[ThemeColor_TxtHeading], color[ThemeColor_TxtComment], color[ThemeColor_TxtLink],
		color[ThemeColor_TxtNumber], color[ThemeColor_EditorText], color[ThemeColor_TxtString]};
	for (int i = 0; i < COUNTOF(lines) && y + row <= statusY; ++i, y += row) {
		WCHAR number[4]{};
		wsprintf(number, L"%d", i + 1);
		line(area.left, y, textX, number, color[ThemeColor_LineNumberText], color[ThemeColor_LineNumberBackground]);
		line(textX, y, area.right, lines[i], fore[i], i == 0 ? color[ThemeColor_CurrentLine] : editorBack);
		if (i == 4) {
			SIZE width{};
			GetTextExtentPoint32W(dc, lines[i], lstrlen(lines[i]), &width);
			const int right = min(area.right, textX + width.cx + 15);
			line(textX, y, right, lines[i], fore[i], selected);
			ThemeEditor_Fill(dc, {right - 4, y + 3, right - 2, y + row - 3}, color[ThemeColor_Caret]);
		}
	}
	const int edge = area.right - row;
	ThemeEditor_Fill(dc, {edge, area.top + 4 * row, edge + 1, statusY}, color[ThemeColor_LongLine]);
	line(area.left, statusY, area.right, L"TXT Syntax     UTF-8     100%", ui.text, ui.status);
	RestoreDC(dc, saved);
}

static UINT_PTR CALLBACK ThemeEditor_ColorPickerHook(HWND dialog, UINT message, WPARAM, LPARAM lParam) noexcept {
	if (message == WM_INITDIALOG) {
		const auto *picker = reinterpret_cast<const CHOOSECOLORW *>(lParam);
		CenterDlgInParentEx(dialog, picker->hwndOwner);
		DarkMode_ApplyDialogTheme(dialog);
	}
	return 0;
}

static INT_PTR CALLBACK ThemeEditor_DialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) noexcept {
	constexpr UINT fitHexField = WM_APP + 1;
	auto *context = reinterpret_cast<ThemeEditorContext *>(GetWindowLongPtrW(dialog, DWLP_USER));
	if (message == WM_INITDIALOG) {
		context = reinterpret_cast<ThemeEditorContext *>(lParam);
		SetWindowLongPtrW(dialog, DWLP_USER, lParam);
		ThemeEditor_RefreshChoices(dialog, *context);
		for (int i = 0; i < themeColorCount; ++i) {
			const auto &label = i < interfaceColorCount ? interfaceColorNames[i] : editorColorNames[i - interfaceColorCount];
			SendDlgItemMessageW(dialog, IDC_THEME_COLORS, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.Get(context->chinese)));
		}
		RECT height{0, 0, 0, 13};
		MapDialogRect(dialog, &height);
		SendDlgItemMessageW(dialog, IDC_THEME_COLORS, LB_SETITEMHEIGHT, 0, height.bottom);
		SendDlgItemMessageW(dialog, IDC_THEME_COLORS, LB_SETCURSEL, interfaceColorCount + ThemeColor_EditorBackground, 0);
		SendDlgItemMessageW(dialog, IDC_THEME_HEX, EM_SETLIMITTEXT, 7, 0);
		SendDlgItemMessageW(dialog, IDC_THEME_NAME, EM_SETLIMITTEXT, COUNTOF(context->name) - 1, 0);
		ThemeEditor_LoadSelection(dialog, *context);
		ThemeEditor_FitField(dialog, IDC_THEME_HEX, IDC_THEME_PICK);
		ThemeEditor_FitField(dialog, IDC_THEME_NAME, IDC_THEME_PRESET);
		CenterDlgInParentEx(dialog, context->owner);
		return TRUE;
	}
	if (!context) return FALSE;
	if (message == WM_DPICHANGED) PostMessageW(dialog, fitHexField, 0, 0);
	if (message == fitHexField) {
		ThemeEditor_FitField(dialog, IDC_THEME_HEX, IDC_THEME_PICK);
		ThemeEditor_FitField(dialog, IDC_THEME_NAME, IDC_THEME_PRESET);
		return TRUE;
	}
	if (message == WM_DRAWITEM) {
		const auto &item = *reinterpret_cast<const DRAWITEMSTRUCT *>(lParam);
		if (item.CtlID == IDC_THEME_SAMPLE) {
			ThemeEditor_DrawSample(dialog, item, *context);
			return TRUE;
		}
		if (item.CtlID == IDC_THEME_COLORS && item.itemID < themeColorCount) {
			const auto colors = PersonalTheme_DialogColors();
			const bool dark = PersonalTheme_IsDark();
			const bool selected = (item.itemState & ODS_SELECTED) != 0;
			const COLORREF selection = dark ? RGB(65, 65, 65) : GetSysColor(COLOR_HIGHLIGHT);
			const COLORREF textColor = selected && !dark ? GetSysColor(COLOR_HIGHLIGHTTEXT) : colors.text;
			ThemeEditor_Fill(item.hDC, item.rcItem, selected ? selection : colors.field);
			RECT swatch = item.rcItem;
			swatch.left += 5;
			swatch.right = swatch.left + (swatch.bottom - swatch.top);
			InflateRect(&swatch, -2, -3);
			ThemeEditor_Fill(item.hDC, swatch, context->Color(item.itemID));
			SetDCBrushColor(item.hDC, colors.border);
			FrameRect(item.hDC, &swatch, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
			WCHAR label[128]{};
			SendMessageW(item.hwndItem, LB_GETTEXT, item.itemID, reinterpret_cast<LPARAM>(label));
			RECT text = item.rcItem;
			text.left = swatch.right + 7;
			SetBkMode(item.hDC, TRANSPARENT);
			SetTextColor(item.hDC, textColor);
			DrawTextW(item.hDC, label, -1, &text, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
			if (item.itemState & ODS_FOCUS) DrawFocusRect(item.hDC, &item.rcItem);
			return TRUE;
		}
	}
	if (message != WM_COMMAND) return FALSE;
	const UINT command = LOWORD(wParam);
	const UINT notify = HIWORD(wParam);
	const int row = static_cast<int>(SendDlgItemMessageW(dialog, IDC_THEME_COLORS, LB_GETCURSEL, 0, 0));
	switch (command) {
	case IDC_THEME_PRESET:
		if (notify == CBN_SELCHANGE) {
			const int index = static_cast<int>(SendDlgItemMessageW(dialog, IDC_THEME_PRESET, CB_GETCURSEL, 0, 0));
			const int theme = static_cast<int>(SendDlgItemMessageW(dialog, IDC_THEME_PRESET, CB_GETITEMDATA, index, 0));
			if (index >= 0 && theme != styleThemeActive && ThemeEditor_ConfirmDiscard(dialog, *context)) {
				Chrome_PreviewPalette(nullptr);
				context->switchTheme(context->owner, theme);
				ThemeEditor_LoadSelection(dialog, *context);
			} else {
				ThemeEditor_RefreshChoices(dialog, *context);
			}
		}
		return TRUE;
	case IDC_THEME_COLORS:
		if (row >= 0 && notify == LBN_SELCHANGE) ThemeEditor_SetHex(dialog, *context, row);
		if (notify != LBN_DBLCLK) return TRUE;
		[[fallthrough]];
	case IDC_THEME_PICK:
		if (row >= 0 && StyleTheme_IsCustom(styleThemeActive)) {
			CHOOSECOLORW picker{sizeof(picker)};
			picker.hwndOwner = dialog;
			picker.rgbResult = context->Color(row);
			picker.lpCustColors = context->customColors;
			picker.Flags = CC_RGBINIT | CC_FULLOPEN | CC_SOLIDCOLOR | CC_ENABLEHOOK;
			picker.lpfnHook = ThemeEditor_ColorPickerHook;
			if (ChooseColorW(&picker)) {
				context->Color(row) = picker.rgbResult;
				ThemeEditor_UpdatePreview(dialog, *context);
			}
			ThemeEditor_SetHex(dialog, *context, row);
		}
		return TRUE;
	case IDC_THEME_RESET:
		if (row >= 0 && StyleTheme_IsCustom(styleThemeActive)) {
			if (row < interfaceColorCount) {
				context->Color(row) = context->originalChrome.*(chromeColorSettings[row].color);
			} else {
				context->Color(row) = context->originalEditor.colors[row - interfaceColorCount];
			}
			ThemeEditor_UpdatePreview(dialog, *context);
			ThemeEditor_SetHex(dialog, *context, row);
		}
		return TRUE;
	case IDC_THEME_HEX:
		if (notify == EN_CHANGE && !context->updatingHex && row >= 0 && StyleTheme_IsCustom(styleThemeActive)) {
			WCHAR hex[8]{};
			const bool valid = GetDlgItemTextW(dialog, IDC_THEME_HEX, hex, COUNTOF(hex)) == 7 && hex[0] == L'#'
				&& std::all_of(hex + 1, hex + 7, [](wchar_t ch) { return iswxdigit(ch) != 0; });
			if (valid) {
				context->Color(row) = ColorFromRGBHex(wcstoul(hex + 1, nullptr, 16));
				ThemeEditor_UpdatePreview(dialog, *context);
			} else EnableWindow(GetDlgItem(dialog, IDOK), FALSE);
		}
		return TRUE;
	case IDOK:
		if (IsWindowEnabled(GetDlgItem(dialog, IDOK)) && ThemeEditor_Save(dialog, *context)) EndDialog(dialog, IDOK);
		return TRUE;
	case IDCANCEL:
		EndDialog(dialog, IDCANCEL);
		return TRUE;
	case IDC_THEME_IMPORT:
		ThemeEditor_ImportTheme(dialog, *context);
		return TRUE;
	case IDC_THEME_EXPORT:
		ThemeEditor_ExportTheme(dialog, *context);
		return TRUE;
	case IDC_THEME_OPEN_INI:
		if (StyleTheme_IsCustom(styleThemeActive) && ThemeEditor_ConfirmDiscard(dialog, *context)) EndDialog(dialog, IDC_THEME_OPEN_INI);
		return TRUE;
	case IDC_THEME_COPY:
		ThemeEditor_CopyPreset(dialog, *context);
		return TRUE;
	case IDC_THEME_DELETE:
		ThemeEditor_DeleteSlot(dialog, *context);
		return TRUE;
	case IDC_THEME_NAME:
		if (notify == EN_CHANGE && StyleTheme_IsCustom(styleThemeActive)) {
			GetDlgItemTextW(dialog, IDC_THEME_NAME, context->name, COUNTOF(context->name));
		}
		return TRUE;
	}
	return FALSE;
}

} // namespace

INT_PTR ThemeEditor_Show(HWND owner, bool chinese, ThemeEditorSwitch switchTheme,
	ThemeEditorRepaint repaint, ThemeEditorIsFileOpen isFileOpen) noexcept {
	const int originalTheme = styleThemeActive;
	const int originalBase = ThemePreset_GetBase(originalTheme);
	ThemeEditorContext context{owner, chinese, switchTheme, repaint, isFileOpen};
	const INT_PTR result = ThemedDialogBoxParam(g_hInstance, MAKEINTRESOURCEW(IDD_THEME_EDITOR), owner,
		ThemeEditor_DialogProc, reinterpret_cast<LPARAM>(&context));
	Chrome_PreviewPalette(nullptr);
	if (result == IDOK) {
		Style_LoadAll(static_cast<StyleLoadFlag>(StyleLoadFlag_Reload | StyleLoadFlag_Apply));
	} else if (result != IDC_THEME_OPEN_INI && originalTheme != styleThemeActive) {
		switchTheme(owner, ThemePreset_Exists(originalTheme) ? originalTheme : originalBase);
	} else {
		Style_SetLexer(pLexCurrent, false);
	}
	repaint();
	return result;
}

