// Personal theme style loading and inheritance.
// Included by Styles.cpp so it can reuse the upstream style parser/statics.

LPCWSTR Style_GetThemeFilePath() noexcept {
	return ThemePreset_GetPath(styleThemeActive, true);
}

void Style_LoadTabSettings(LPCEDITLEXER pLex) noexcept {
	LPCWSTR lpSection = pLex->pszName;
	const UINT lexerAttr = pLex->lexerAttr;
	int iValue = IniGetInt(lpSection, L"TabWidth", pLex->defaultTabWidth);
	tabSettings.schemeTabWidth = clamp(iValue, TAB_WIDTH_MIN, TAB_WIDTH_MAX);
	iValue = IniGetInt(lpSection, L"IndentWidth", pLex->defaultIndentWidth);
	tabSettings.schemeIndentWidth = clamp(iValue, INDENT_WIDTH_MIN, INDENT_WIDTH_MAX);
	tabSettings.schemeTabsAsSpaces = IniGetInt(lpSection, L"TabsAsSpaces", LexerAttr_GetTabAsSpaces(lexerAttr));
	tabSettings.schemeUseGlobalTabSettings = IniGetInt(lpSection, L"UseGlobalTabSettings", LexerAttr_GetGlobalTabSettings(lexerAttr));
}

void Style_SaveTabSettings(LPCEDITLEXER pLex) noexcept {
	LPCWSTR lpSection = pLex->pszName;
	const UINT lexerAttr = pLex->lexerAttr;
	IniSetIntEx(lpSection, L"TabWidth", tabSettings.schemeTabWidth, pLex->defaultTabWidth);
	IniSetIntEx(lpSection, L"IndentWidth", tabSettings.schemeIndentWidth, pLex->defaultIndentWidth);
	IniSetBoolEx(lpSection, L"TabsAsSpaces", tabSettings.schemeTabsAsSpaces, LexerAttr_GetTabAsSpaces(lexerAttr));
	IniSetBoolEx(lpSection, L"UseGlobalTabSettings", tabSettings.schemeUseGlobalTabSettings, LexerAttr_GetGlobalTabSettings(lexerAttr));
}

static inline void SaveLexTabSettings(IniSectionBuilder &section, LPCEDITLEXER pLex) noexcept {
	const UINT lexerAttr = pLex->lexerAttr;
	section.SetIntEx(L"TabWidth", tabSettings.schemeTabWidth, pLex->defaultTabWidth);
	section.SetIntEx(L"IndentWidth", tabSettings.schemeIndentWidth, pLex->defaultIndentWidth);
	section.SetBoolEx(L"TabsAsSpaces", tabSettings.schemeTabsAsSpaces, LexerAttr_GetTabAsSpaces(lexerAttr));
	section.SetBoolEx(L"UseGlobalTabSettings", tabSettings.schemeUseGlobalTabSettings, LexerAttr_GetGlobalTabSettings(lexerAttr));
}

static void Style_LoadOneEx(PEDITLEXER pLex, IniSectionParser &section, WCHAR *pIniSectionBuf, int cchIniSection) noexcept {
	pLex->iStyleTheme = static_cast<uint8_t>(styleThemeActive);
	LPCWSTR themePath = Style_GetThemeFilePath();
	GetPrivateProfileSection(pLex->pszName, pIniSectionBuf, cchIniSection, themePath);

	const UINT iStyleCount = pLex->iStyleCount;
	LPWSTR szValue = pLex->szStyleBuf;
	if (szValue == nullptr) {
		szValue = static_cast<LPWSTR>(NP2HeapAlloc(EDITSTYLE_BufferSize(iStyleCount)));
		pLex->szStyleBuf = szValue;
	}
	constexpr LPCWSTR txtSyntaxLightDefaults[] = {
		nullptr,
		L"bold; fore:#003CE6", L"fore:#008000", L"fore:#008080",
		L"fore:#0060A0", L"fore:#B00050", L"fore:#A06000",
		L"fore:#A46000", L"fore:#800080", L"fore:#606060"
	};
	const int base = ThemePreset_GetBase(styleThemeActive);
	const PersonalTheme *theme = GetPersonalTheme(base);
	const bool dark = StyleTheme_IsDark(styleThemeActive);
	const unsigned muted = theme ? ColorToRGBHex(Chrome_MixColor(
		ColorFromRGBHex(theme->text), ColorFromRGBHex(theme->editorBack), 28)) : 0;
	WCHAR themeStyle[MAX_EDITSTYLE_VALUE_SIZE]{};
	IniSectionParser inherited{};
	if (StyleTheme_IsCustom(styleThemeActive)) {
		LPWSTR buffer = inherited.Init(128, cchIniSection);
		GetPrivateProfileSectionW(pLex->pszName, buffer, cchIniSection, ThemePreset_GetPath(base, true));
		if (!*buffer && theme && dark && pLex != &lexGlobal && pLex != &lexTxtSyntax) {
			GetPrivateProfileSectionW(pLex->pszName, buffer, cchIniSection, ThemePreset_GetPath(StyleTheme_Dark, true));
		}
		inherited.Parse(buffer);
	} else if (theme && !*pIniSectionBuf && pLex != &lexGlobal && pLex != &lexTxtSyntax && dark) {
		GetPrivateProfileSectionW(pLex->pszName, pIniSectionBuf, cchIniSection, ThemePreset_GetPath(StyleTheme_Dark, true));
	}
	auto defaultStyle = [&](UINT index) noexcept -> LPCWSTR {
		if (theme && pLex == &lexGlobal) {
			switch (index) {
			case GlobalStyleIndex_DefaultCode:
			case GlobalStyleIndex_DefaultText:
				wsprintf(themeStyle, L"font:$(%s); fore:#%06X; back:#%06X",
					index ? L"Text" : L"Code", theme->text, theme->editorBack);
				break;
			case GlobalStyleIndex_LineNumber:
				wsprintf(themeStyle, L"size:-2; fore:#%06X; back:#%06X", muted, theme->tabs);
				break;
			case GlobalStyleIndex_CurrentLine:
				wsprintf(themeStyle, L"back:#%06X; alpha:45", theme->tabs);
				break;
			case GlobalStyleIndex_Selection:
				wsprintf(themeStyle, L"eolfilled; fore:#%06X; back:#%06X; alpha:64; outline:40", theme->accent, theme->accent);
				break;
			case GlobalStyleIndex_MatchBrace:
				wsprintf(themeStyle, L"fore:#%06X; alpha:70", theme->accent);
				break;
			case GlobalStyleIndex_MatchBraceError:
				wsprintf(themeStyle, L"fore:#%06X; alpha:50; outline:200", dark ? 0xF58D8D : 0xAC3039);
				break;
			case GlobalStyleIndex_CodeFolding:
				// Use the editor background for the folding margin, as in the other themes.
				wsprintf(themeStyle, L"fore:#%06X", theme->accent);
				break;
			case GlobalStyleIndex_FoldingMarker:
			case GlobalStyleIndex_CallTip:
				wsprintf(themeStyle, L"fore:#%06X; back:#%06X", theme->text, theme->tabs);
				break;
			case GlobalStyleIndex_ControlCharacter:
				wsprintf(themeStyle, L"size:-1; fore:#%06X; back:#%06X", theme->accent, theme->tabs);
				break;
			case GlobalStyleIndex_Whitespace:
				wsprintf(themeStyle, L"size:2; fore:#%06X; alpha:128", muted);
				break;
			case GlobalStyleIndex_IndentationGuide:
			case GlobalStyleIndex_LongLineMarker:
				wsprintf(themeStyle, L"fore:#%06X", muted);
				break;
			case GlobalStyleIndex_FoldDispalyText:
				wsprintf(themeStyle, L"font:$(Code); size:-2; bold; fore:#%06X", muted);
				break;
			case GlobalStyleIndex_Caret:
				wsprintf(themeStyle, L"fore:#%06X; back:#%06X", theme->text, theme->text);
				break;
			case GlobalStyleIndex_IMEIndicator:
			case GlobalStyleIndex_Link:
				wsprintf(themeStyle, L"fore:#%06X", theme->accent);
				break;
			case GlobalStyleIndex_MarkOccurrences:
				wsprintf(themeStyle, L"fore:#%06X; alpha:25; outline:150", theme->accent);
				break;
			case GlobalStyleIndex_Bookmark:
				wsprintf(themeStyle, L"fore:#%06X; back:#%06X; alpha:40", theme->accent, theme->accent);
				break;
			case GlobalStyleIndex_ChangeHistoryMarker:
				wsprintf(themeStyle, L"fore:#%06X; back:#%06X", dark ? 0x87C7A4 : 0x36704A, theme->accent);
				break;
			default:
				return pLex->Styles[index].pszDefault;
			}
			return themeStyle;
		}
		if (pLex == &lexTxtSyntax) {
			if (theme && (index == SCE_TXT_HEADING || index == SCE_TXT_LINK || index == SCE_TXT_SYMBOL)) {
				// Heading, link and symbol use the same palette as the surrounding editor.
				wsprintf(themeStyle, index == SCE_TXT_HEADING ? L"bold; fore:#%06X" : L"fore:#%06X",
					index == SCE_TXT_SYMBOL ? muted : theme->accent);
				return themeStyle;
			}
			if ((base == StyleTheme_Default || (theme && !dark))
				&& index < COUNTOF(txtSyntaxLightDefaults) && txtSyntaxLightDefaults[index]) {
				return txtSyntaxLightDefaults[index];
			}
		}
		return pLex->Styles[index].pszDefault;
	};
	section.Parse(pIniSectionBuf);
	const bool defaultCodeStyle = pLex != &lexTextFile && pLex != &lexTxtSyntax;
	pLex->bUseDefaultCodeStyle = section.GetBool(L"UseDefaultCodeStyle",
		inherited.GetBool(L"UseDefaultCodeStyle", defaultCodeStyle));
	for (UINT i = 0; i < iStyleCount; szValue += MAX_EDITSTYLE_VALUE_SIZE, ++i) {
		const EDITSTYLE &style = pLex->Styles[i];
		LPCWSTR value = section.GetValueImpl(style.pszName, style.iNameLen);
		if (!value) value = inherited.GetValueImpl(style.pszName, style.iNameLen);
		lstrcpyn(szValue, value ? value : defaultStyle(i), MAX_EDITSTYLE_VALUE_SIZE);
	}
	if (inherited.nodeList) inherited.Free();
}

static void Style_LoadOne(PEDITLEXER pLex) noexcept {
	IniSectionParser section;
	constexpr DWORD cchIniSection = MAX_INI_SECTION_SIZE_STYLES;
	WCHAR * const pIniSectionBuf = section.Init(128, cchIniSection);
	Style_LoadOneEx(pLex, section, pIniSectionBuf, cchIniSection);
	section.Free();
}
