// Personal theme style loading for official and classic preset themes.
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
	const bool dark = StyleTheme_IsDark(styleThemeActive);
	auto defaultStyle = [&](UINT index) noexcept -> LPCWSTR {
		if (LPCWSTR fallback = PersonalTheme_FallbackStyle(styleThemeActive, pLex->pszName, pLex->Styles[index].pszName)) {
			return fallback;
		}
		if (pLex == &lexTxtSyntax && !dark && index < COUNTOF(txtSyntaxLightDefaults) && txtSyntaxLightDefaults[index]) {
			return txtSyntaxLightDefaults[index];
		}
		return pLex->Styles[index].pszDefault;
	};

	if (!section.Parse(pIniSectionBuf)) {
		for (UINT i = 0; i < iStyleCount; szValue += MAX_EDITSTYLE_VALUE_SIZE, i++) {
			lstrcpy(szValue, defaultStyle(i));
		}
	} else {
		pLex->bUseDefaultCodeStyle = section.GetBool(L"UseDefaultCodeStyle", pLex->bUseDefaultCodeStyle);
		for (UINT i = 0; i < iStyleCount; szValue += MAX_EDITSTYLE_VALUE_SIZE, i++) {
			LPCWSTR value = section.GetValueImpl(pLex->Styles[i].pszName, pLex->Styles[i].iNameLen);
			if (value != nullptr) {
				lstrcpyn(szValue, value, MAX_EDITSTYLE_VALUE_SIZE);
			} else {
				lstrcpy(szValue, defaultStyle(i));
			}
		}
	}
}

static void Style_LoadOne(PEDITLEXER pLex) noexcept {
	IniSectionParser section;
	constexpr DWORD cchIniSection = MAX_INI_SECTION_SIZE_STYLES;
	WCHAR * const pIniSectionBuf = section.Init(128, cchIniSection);
	Style_LoadOneEx(pLex, section, pIniSectionBuf, cchIniSection);
	section.Free();
}
