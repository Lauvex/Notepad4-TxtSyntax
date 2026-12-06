// Personal theme editor palette read/preview/write helpers.
// Included by Styles.cpp so they can reuse the upstream style state.

static constexpr struct ThemeStyleColorTarget {
	PEDITLEXER lexer;
	UINT style;
	bool fore;
	ThemeEditorColor color;
} themeStyleColorTargets[] = {
	{&lexGlobal, GlobalStyleIndex_DefaultCode, true, ThemeColor_EditorText},
	{&lexGlobal, GlobalStyleIndex_DefaultCode, false, ThemeColor_EditorBackground},
	{&lexGlobal, GlobalStyleIndex_DefaultText, true, ThemeColor_EditorText},
	{&lexGlobal, GlobalStyleIndex_DefaultText, false, ThemeColor_EditorBackground},
	{&lexTxtSyntax, SCE_TXT_DEFAULT, true, ThemeColor_EditorText},
	{&lexTxtSyntax, SCE_TXT_DEFAULT, false, ThemeColor_EditorBackground},
	{&lexGlobal, GlobalStyleIndex_LineNumber, true, ThemeColor_LineNumberText},
	{&lexGlobal, GlobalStyleIndex_LineNumber, false, ThemeColor_LineNumberBackground},
	{&lexGlobal, GlobalStyleIndex_CurrentLine, false, ThemeColor_CurrentLine},
	{&lexGlobal, GlobalStyleIndex_Selection, false, ThemeColor_Selection},
	{&lexGlobal, GlobalStyleIndex_Caret, true, ThemeColor_Caret},
	{&lexGlobal, GlobalStyleIndex_LongLineMarker, true, ThemeColor_LongLine},
	{&lexTxtSyntax, SCE_TXT_HEADING, true, ThemeColor_TxtHeading},
	{&lexTxtSyntax, SCE_TXT_COMMENT, true, ThemeColor_TxtComment},
	{&lexTxtSyntax, SCE_TXT_LINK, true, ThemeColor_TxtLink},
	{&lexTxtSyntax, SCE_TXT_VARIABLE, true, ThemeColor_TxtVariable},
	{&lexTxtSyntax, SCE_TXT_NUMBER, true, ThemeColor_TxtNumber},
	{&lexTxtSyntax, SCE_TXT_BRACKET, true, ThemeColor_TxtOperator},
	{&lexTxtSyntax, SCE_TXT_STRING, true, ThemeColor_TxtString},
	{&lexTxtSyntax, SCE_TXT_SEPARATOR, true, ThemeColor_TxtSeparator},
	{&lexTxtSyntax, SCE_TXT_SYMBOL, true, ThemeColor_TxtSymbol},
};

ThemeEditorPalette Style_ReadThemeEditorPalette() noexcept {
	if (!IsStyleLoaded(&lexGlobal)) Style_LoadOne(&lexGlobal);
	if (!IsStyleLoaded(&lexTxtSyntax)) Style_LoadOne(&lexTxtSyntax);
	ThemeEditorPalette palette{};
	for (COLORREF &color : palette.colors) color = CLR_INVALID;
	for (const auto &target : themeStyleColorTargets) {
		Style_StrGetColor(target.fore, target.lexer->GetStyleValue(target.style), &palette.colors[target.color]);
	}
	auto &colors = palette.colors;
	if (colors[ThemeColor_EditorText] == CLR_INVALID) colors[ThemeColor_EditorText] = GetSysColor(COLOR_WINDOWTEXT);
	if (colors[ThemeColor_EditorBackground] == CLR_INVALID) colors[ThemeColor_EditorBackground] = GetSysColor(COLOR_WINDOW);
	if (colors[ThemeColor_LineNumberBackground] == CLR_INVALID) colors[ThemeColor_LineNumberBackground] = GetSysColor(COLOR_3DFACE);
	if (colors[ThemeColor_Selection] == CLR_INVALID) colors[ThemeColor_Selection] = GetSysColor(COLOR_HIGHLIGHT);
	if (colors[ThemeColor_CurrentLine] == CLR_INVALID) colors[ThemeColor_CurrentLine] = colors[ThemeColor_LineNumberBackground];
	for (COLORREF &color : colors) {
		if (color == CLR_INVALID) color = colors[ThemeColor_EditorText];
	}
	return palette;
}

// Replace just the color attribute, retaining fonts, sizes, alpha and any other tokens.
static bool Style_SetThemeColor(WCHAR (&style)[MAX_EDITSTYLE_VALUE_SIZE], bool fore, COLORREF color) noexcept {
	const LPCWSTR key = fore ? L"fore:" : L"back:";
	LPWSTR token = StrStrIW(style, key);
	WCHAR suffix[MAX_EDITSTYLE_VALUE_SIZE]{};
	LPCWSTR separator = L"";
	if (token) {
		LPCWSTR end = token + 5;
		while (*end && *end != L';' && *end != L' ' && *end != L'\t') ++end;
		lstrcpy(suffix, end);
	} else {
		token = style + lstrlen(style);
		if (token != style) separator = L"; ";
	}
	if (token - style + lstrlen(separator) + 12 + lstrlen(suffix) >= COUNTOF(style)) return false;
	wsprintf(token, L"%s%s#%06X%s", separator, key, ColorToRGBHex(color), suffix);
	return true;
}

static bool Style_UseThemeEditorPalette(LPCWSTR path, const ThemeEditorPalette &changes) noexcept {
	struct StyleUpdate {
		PEDITLEXER lexer;
		UINT index;
		WCHAR value[MAX_EDITSTYLE_VALUE_SIZE];
		WCHAR original[MAX_EDITSTYLE_VALUE_SIZE];
	};
	StyleUpdate updates[COUNTOF(themeStyleColorTargets)]{};
	size_t count = 0;
	for (const auto &target : themeStyleColorTargets) {
		const COLORREF color = changes.colors[target.color];
		if (color == CLR_INVALID) continue;
		size_t i = 0;
		while (i < count && (updates[i].lexer != target.lexer || updates[i].index != target.style)) ++i;
		auto &update = updates[i];
		if (i == count) {
			++count;
			update.lexer = target.lexer;
			update.index = target.style;
			const LPCWSTR value = target.lexer->GetStyleValue(target.style);
			lstrcpy(update.original, value);
			lstrcpy(update.value, value);
		}
		if (!Style_SetThemeColor(update.value, target.fore, color)) return false;
	}
	if (path) {
		for (size_t i = 0; i < count; ++i) {
			const auto &update = updates[i];
			if (!WritePrivateProfileStringW(update.lexer->pszName, update.lexer->Styles[update.index].pszName,
				update.value, path)) return false;
		}
	} else {
		for (size_t i = 0; i < count; ++i) {
			const auto &update = updates[i];
			lstrcpy(update.lexer->GetStyleValue(update.index), update.value);
		}
		Style_SetLexer(pLexCurrent, false);
		for (size_t i = 0; i < count; ++i) {
			const auto &update = updates[i];
			lstrcpy(update.lexer->GetStyleValue(update.index), update.original);
		}
	}
	return true;
}

bool Style_PreviewThemeEditorPalette(const ThemeEditorPalette &changes) noexcept {
	return Style_UseThemeEditorPalette(nullptr, changes);
}

bool Style_WriteThemeEditorPalette(LPCWSTR path, const ThemeEditorPalette &changes) noexcept {
	return Style_UseThemeEditorPalette(path, changes);
}
