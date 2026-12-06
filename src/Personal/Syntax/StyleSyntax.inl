// Personal syntax scheme overrides and TXT Syntax selection.
// Included by Styles.cpp so it can reuse the upstream style loader.

static std::wstring currentSyntaxScheme;
static std::wstring activeSyntaxName;
static SyntaxScheme syntaxCurrentPalette;

static LPCWSTR Style_ReadSyntaxOverride(PEDITLEXER lexer, size_t index, LPWSTR buffer, int capacity) noexcept {
	if (lexer->rid == syntaxCurrentPalette.baseLanguage && index < syntaxCurrentPalette.styles.size()
		&& !syntaxCurrentPalette.styles[index].empty()) return syntaxCurrentPalette.styles[index].c_str();
	WCHAR path[MAX_PATH]{};
	if (Syntax_GetStylePath(path, false)
		&& GetPrivateProfileStringW(lexer->pszName, lexer->Styles[index].pszName, L"", buffer, capacity, path)) {
		return buffer;
	}
	return lexer->GetStyleValue(static_cast<unsigned>(index));
}

static PEDITLEXER Style_SyntaxLanguage(int language) noexcept {
	const auto lexer = pLexArray[Style_GetMatchLexerIndex(language)];
	return lexer->rid == language && lexer != &lexGlobal ? lexer : nullptr;
}

void Style_SyntaxRestoreScheme(std::wstring_view id) {
	currentSyntaxScheme = id;
}

const std::wstring &Style_SyntaxCurrentScheme() noexcept {
	return currentSyntaxScheme;
}

void Style_SyntaxSetScheme(std::wstring_view id) {
	SyntaxScheme scheme;
	if (!Syntax_LoadScheme(id, scheme)) return;
	Style_SyntaxRestoreScheme(scheme.id);
	if (scheme.baseLanguage) {
		if (const auto lexer = Style_SyntaxLanguage(scheme.baseLanguage)) Style_SetLexer(lexer, true);
	} else {
		Style_SetLexer(scheme.inheritTxt ? &lexTxtSyntax : &lexTextFile, true);
	}
}
