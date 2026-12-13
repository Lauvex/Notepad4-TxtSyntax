#include "PersonalGuide.h"

#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "Helpers.h"
#include "resource.h"
#include "Personal/Resources/Personal_res.h"
#include "Personal/Theme/PersonalThemes.h"

extern LANGID uiLanguage;

namespace {

struct GuideText {
	std::wstring body;
	std::vector<std::pair<size_t, size_t>> headings;
};

void AddLine(GuideText &guide, LPCWSTR line, bool heading = false) noexcept {
	if (!guide.body.empty()) guide.body += L"\r\n";
	const size_t start = guide.body.size();
	guide.body += line;
	if (heading) guide.headings.emplace_back(start, guide.body.size());
}

bool IsChineseUI() noexcept {
	const LANGID language = uiLanguage == LANG_USER_DEFAULT ? GetUserDefaultUILanguage() : uiLanguage;
	return PRIMARYLANGID(language) == LANG_CHINESE && !IsChineseTraditionalSubLang(SUBLANGID(language));
}

GuideText BuildGuide(bool chinese) {
	GuideText guide;
	if (chinese) {
		AddLine(guide, L"个人功能（默认全部启用）", true);
		AddLine(guide, L"• 多标签页：在同一个窗口内打开多个文件。");
		AddLine(guide, L"• 全局搜索：搜索菜单命令、已打开的标签、当前文档和最近文件。");
		AddLine(guide, L"• 按功能分组的菜单：按用途整理菜单；可在设置中关闭。");
		AddLine(guide, L"• 退出时自动备份：退出时保存一份本地设置备份。");
		AddLine(guide, L"• WebDAV 同步：把设置备份同步到 WebDAV。");
		AddLine(guide, L"• 启动时恢复标签页：重新打开上次的标签页。");
		AddLine(guide, L"");
		AddLine(guide, L"界面与设置", true);
		AddLine(guide, L"• 设置 → 全部设置：按用途搜索和调整所有选项；窗口可调整大小。");
		AddLine(guide, L"• 设置 → 主题风格：切换内置主题；主题管理窗口为固定尺寸。");
		AddLine(guide, L"• 文档 → 语法高亮：选择语法和配色方案。");
		AddLine(guide, L"• 其他个人窗口默认固定尺寸，避免布局错位。");
		AddLine(guide, L"• 默认代码字体和默认文本字体是公共设置，所有主题共用。");
		AddLine(guide, L"");
		AddLine(guide, L"全局搜索", true);
		AddLine(guide, L"• Ctrl+Shift+Q 打开全局搜索。");
		AddLine(guide, L"• 输入多个关键词时用空格分隔，结果会同时匹配所有关键词。");
		AddLine(guide, L"• 右侧“...”可设置区分大小写、全词匹配、正则表达式和搜索范围。");
		AddLine(guide, L"• 方向键选择结果，Enter 执行，Esc 关闭。");
		AddLine(guide, L"");
		AddLine(guide, L"文件、备份与 matepath", true);
		AddLine(guide, L"• 标签页右键“打开所在文件夹”使用资源管理器；文件 → 浏览和编辑器文件夹跳转默认使用 matepath。");
		AddLine(guide, L"• 备份与恢复支持本地归档和 WebDAV，可勾选要恢复的范围。");
		AddLine(guide, L"• 备份窗口只管理版本，不提供差异预览。");
		AddLine(guide, L"");
		AddLine(guide, L"数据目录", true);
		AddLine(guide, L"文档\\Notepad4-TxtSyntax\\");
		AddLine(guide, L"  Config\\：Notepad4.ini、Personal.ini、matepath.ini、主题配置");
		AddLine(guide, L"  Backups\\Settings\\：.n4cfg 备份、Cloud.receipt");
		AddLine(guide, L"  Exports\\：手动导出的 .n4cfg");
		AddLine(guide, L"  Recovery\\：恢复和同步临时文件");
		AddLine(guide, L"");
		AddLine(guide, L"快捷键", true);
		AddLine(guide, L"• Ctrl+Alt+PageUp / PageDown：切换标签页");
		AddLine(guide, L"• Ctrl+Shift+F4：关闭当前标签页");
		AddLine(guide, L"• Ctrl+Shift+Q：全局搜索");
		AddLine(guide, L"• 帮助 → 快捷键汇总：查看全部快捷键");
	} else {
		AddLine(guide, L"Personal features (all enabled by default)", true);
		AddLine(guide, L"• Multiple tabs: open several files in one window.");
		AddLine(guide, L"• Global Search: search menu commands, open tabs, the current document and recent files.");
		AddLine(guide, L"• Menu grouped by function: organize menus by purpose; turn it off in Settings.");
		AddLine(guide, L"• Back up on exit: save a local settings backup when the app exits.");
		AddLine(guide, L"• WebDAV sync: upload settings backups to WebDAV.");
		AddLine(guide, L"• Restore tabs on startup: reopen the previous session.");
		AddLine(guide, L"");
		AddLine(guide, L"Interface and settings", true);
		AddLine(guide, L"• Settings > All Settings: search and change every preference; the window is resizable.");
		AddLine(guide, L"• Settings > Theme Style: switch built-in themes; Manage Themes is fixed-size.");
		AddLine(guide, L"• Document > Syntax Highlighting: choose syntax and color schemes.");
		AddLine(guide, L"• Other personal windows keep a fixed size to avoid layout problems.");
		AddLine(guide, L"• Default code/text fonts are shared by every theme.");
		AddLine(guide, L"");
		AddLine(guide, L"Global Search", true);
		AddLine(guide, L"• Ctrl+Shift+Q opens Global Search.");
		AddLine(guide, L"• Separate multiple keywords with spaces; every keyword must match.");
		AddLine(guide, L"• The ... button sets match case, whole word, regular expression and scope.");
		AddLine(guide, L"• Use the arrow keys to select, Enter to run, and Esc to close.");
		AddLine(guide, L"");
		AddLine(guide, L"Files, backup and matepath", true);
		AddLine(guide, L"• The tab context menu opens the containing folder in Explorer; File > Browse and editor folder jumps use matepath by default.");
		AddLine(guide, L"• Backup and Restore supports local archives and WebDAV with selectable restore ranges.");
		AddLine(guide, L"• The backup window manages versions only; it has no diff preview.");
		AddLine(guide, L"");
		AddLine(guide, L"Data folder", true);
		AddLine(guide, L"Documents\\Notepad4-TxtSyntax\\");
		AddLine(guide, L"  Config\\: Notepad4.ini, Personal.ini, matepath.ini, theme settings");
		AddLine(guide, L"  Backups\\Settings\\: .n4cfg backups and Cloud.receipt");
		AddLine(guide, L"  Exports\\: manually exported .n4cfg files");
		AddLine(guide, L"  Recovery\\: temporary restore and sync files");
		AddLine(guide, L"");
		AddLine(guide, L"Shortcuts", true);
		AddLine(guide, L"• Ctrl+Alt+PageUp / PageDown: switch tabs");
		AddLine(guide, L"• Ctrl+Shift+F4: close the current tab");
		AddLine(guide, L"• Ctrl+Shift+Q: Global Search");
		AddLine(guide, L"• Help > Keyboard Shortcuts: view every shortcut");
	}
	return guide;
}

void FormatGuide(HWND dialog, HWND edit, const GuideText &guide) {
	const auto colors = PersonalTheme_DialogColors();
	SendMessageW(edit, WM_SETFONT, SendMessageW(dialog, WM_GETFONT, 0, 0), FALSE);
	SendMessageW(edit, EM_SETBKGNDCOLOR, 0, colors.field);
	SetWindowTextW(edit, guide.body.c_str());

	CHARFORMAT2W base{sizeof(base)};
	base.dwMask = CFM_COLOR;
	base.dwEffects = 0;
	base.crTextColor = colors.text;
	SendMessageW(edit, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&base));
	SendMessageW(edit, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&base));
	for (const auto &[start, end] : guide.headings) {
		CHARFORMAT2W heading{sizeof(heading)};
		heading.dwMask = CFM_BOLD | CFM_COLOR;
		heading.dwEffects = CFE_BOLD;
		heading.crTextColor = colors.text;
		SendMessageW(edit, EM_SETSEL, static_cast<WPARAM>(start), static_cast<LPARAM>(end));
		SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&heading));
	}
	SendMessageW(edit, EM_SETSEL, 0, 0);
	SendMessageW(edit, EM_SCROLLCARET, 0, 0);
}

INT_PTR CALLBACK PersonalGuideProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
	if (message == WM_INITDIALOG) {
		const HWND edit = GetDlgItem(dialog, IDC_PERSONAL_GUIDE_TEXT);
		if (!edit) {
			EndDialog(dialog, IDCANCEL);
			return TRUE;
		}
		const GuideText guide = BuildGuide(IsChineseUI());
		FormatGuide(dialog, edit, guide);
		PersonalTheme_ApplyFrame(dialog);
		CenterDlgInParent(dialog);
		SetFocus(edit);
		return TRUE;
	}
	if (message == WM_COMMAND && (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)) {
		EndDialog(dialog, LOWORD(wParam));
		return TRUE;
	}
	if (message == WM_CLOSE) {
		EndDialog(dialog, IDCANCEL);
		return TRUE;
	}
	if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT) {
		if (!Chrome_GetPalette().enabled) return FALSE;
		return static_cast<INT_PTR>(PersonalTheme_ControlColor(message, reinterpret_cast<HDC>(wParam)));
	}
	if (message == WM_NOTIFY) {
		const LRESULT draw = PersonalTheme_DrawButton(reinterpret_cast<const NMHDR *>(lParam));
		if (draw != -1) {
			SetWindowLongPtrW(dialog, DWLP_MSGRESULT, draw);
			return TRUE;
		}
	}
	return FALSE;
}

} // namespace

bool PersonalGuide_Show(HWND owner) noexcept {
	static bool loaded = false;
	if (!loaded) {
		if (!LoadLibraryW(L"Msftedit.dll")) return false;
		loaded = true;
	}
	return ThemedDialogBoxParam(g_hInstance, MAKEINTRESOURCEW(IDD_PERSONAL_GUIDE), owner,
		PersonalGuideProc, 0) == IDOK;
}
