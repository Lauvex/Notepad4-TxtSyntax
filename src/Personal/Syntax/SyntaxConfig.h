#pragma once

#include <windows.h>
#include <string>
#include <string_view>
#include <vector>

enum class SyntaxRuleKind { Keyword, LinePrefix, Delimited };

struct SyntaxRule {
	SyntaxRuleKind kind{};
	int role{};
	std::wstring pattern;
	std::wstring closing;
	COLORREF foreground = CLR_INVALID;
	bool bold = false;
};

struct SyntaxScheme {
	std::wstring id;
	std::wstring name;
	std::wstring extensions;
	bool inheritTxt = true;
	std::vector<SyntaxRule> rules;
	int baseLanguage = 0;
	std::vector<std::wstring> styles;
};

inline constexpr LPCWSTR SyntaxStyleFile = L"Styles.ini";

bool Syntax_GetFolder(LPWSTR path, bool custom, bool create) noexcept;
bool Syntax_GetStylePath(LPWSTR path, bool createFolder) noexcept;
bool Syntax_GetSchemePath(LPWSTR path, std::wstring_view id, bool createFolder) noexcept;
bool Syntax_ValidateRules(std::wstring_view text, std::vector<SyntaxRule> &rules, size_t &invalidLine);
std::vector<SyntaxScheme> Syntax_ListSchemes();
std::wstring Syntax_SchemeForExtension(LPCWSTR path);
bool Syntax_LoadScheme(std::wstring_view id, SyntaxScheme &scheme);
bool Syntax_CanApplySavedPath(LPCWSTR path);
std::string Syntax_EncodeLexerRules(const SyntaxScheme &scheme);

void Style_SyntaxSetScheme(std::wstring_view id);
void Style_SyntaxRestoreScheme(std::wstring_view id);
const std::wstring &Style_SyntaxCurrentScheme() noexcept;
