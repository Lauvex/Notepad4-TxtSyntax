#include "SyntaxConfig.h"

#include <array>
#include <algorithm>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <cwchar>
#include "config.h"
#include "SciCall.h"
#include "SciLexer.h"
#include "Helpers.h"
#include "Notepad4.h"
#include "Personal/Storage/PersonalStorage.h"

namespace {

constexpr size_t MaxRules = SCE_TXT_CUSTOM_COUNT;
constexpr size_t MaxPattern = 128;
constexpr size_t MaxRuleText = 65536;
constexpr int LastRole = SCE_TXT_SYMBOL;

bool IsPreset(std::wstring_view id) noexcept {
	return id == L"plain-text" || id == L"txt-syntax";
}

bool ValidId(std::wstring_view id) noexcept {
	return !id.empty() && id.size() <= 48 && std::all_of(id.begin(), id.end(), [](wchar_t ch) {
		return (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L'-';
	});
}

std::vector<std::wstring> Extensions(std::wstring_view text) {
	std::vector<std::wstring> result;
	while (!text.empty()) {
		const auto end = text.find_first_of(L";, \t");
		auto item = text.substr(0, end);
		if (!item.empty() && item.front() == L'.') item.remove_prefix(1);
		if (!item.empty()) result.emplace_back(item);
		if (end == std::wstring_view::npos) break;
		text.remove_prefix(end + 1);
	}
	return result;
}

bool HasExtension(std::wstring_view text, LPCWSTR ext) {
	const auto items = Extensions(text);
	return std::any_of(items.begin(), items.end(), [ext](const auto &item) { return StrCaseEqual(item.c_str(), ext); });
}

bool ValidExtension(std::wstring_view ext) noexcept {
	return !ext.empty() && std::all_of(ext.begin(), ext.end(), [](wchar_t ch) {
		return ch > L' ' && !wcschr(L".*/\\=?[]|:\"<>#", ch);
	});
}

bool BindingPath(LPWSTR path, bool create) noexcept {
	return Syntax_GetFolder(path, false, create) && PathAppendW(path, L"Bindings.ini");
}

SyntaxScheme Preset(std::wstring_view id) {
	const bool txt = id == L"txt-syntax";
	return {std::wstring(id), txt ? L"TXT Syntax" : L"Plain Text", {}, txt, {}};
}

std::string Utf8(std::wstring_view text) {
	if (text.empty()) return {};
	const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
	std::string output(length, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), output.data(), length, nullptr, nullptr);
	return output;
}

bool ReadColor(std::wstring_view text, COLORREF &color) noexcept {
	if (text.empty()) return true;
	if (text.size() != 7 || text[0] != L'#') return false;
	unsigned value = 0;
	for (const wchar_t ch : text.substr(1)) {
		const wchar_t lower = ch >= L'A' && ch <= L'F' ? ch + (L'a' - L'A') : ch;
		const int digit = lower >= L'0' && lower <= L'9' ? lower - L'0' : lower - L'a' + 10;
		if ((lower < L'0' || lower > L'9') && (lower < L'a' || lower > L'f')) return false;
		value = value * 16 + digit;
	}
	color = RGB(value >> 16, value >> 8, value);
	return true;
}

bool ReadRule(std::wstring_view line, SyntaxRule &rule) {
	std::array<std::wstring_view, 6> fields{};
	for (auto &field : fields) {
		const auto end = line.find(L'\t');
		field = line.substr(0, end);
		if (end == std::wstring_view::npos) { line = {}; break; }
		line.remove_prefix(end + 1);
	}
	if (!line.empty()) return false;
	if (fields[0] == L"keyword") rule.kind = SyntaxRuleKind::Keyword;
	else if (fields[0] == L"prefix") rule.kind = SyntaxRuleKind::LinePrefix;
	else if (fields[0] == L"pair") rule.kind = SyntaxRuleKind::Delimited;
	else return false;
	if (fields[1].size() != 1 || fields[1][0] < L'1' || fields[1][0] > L'0' + LastRole) return false;
	rule.role = fields[1][0] - L'0';
	if (fields[2].empty() || fields[2].size() > MaxPattern || fields[3].size() > MaxPattern) return false;
	if ((rule.kind == SyntaxRuleKind::Delimited) == fields[3].empty()) return false;
	rule.pattern = fields[2];
	rule.closing = fields[3];
	if (!ReadColor(fields[4], rule.foreground)) return false;
	if (!fields[5].empty() && fields[5] != L"bold") return false;
	rule.bold = fields[5] == L"bold";
	return true;
}

}

bool Syntax_GetFolder(LPWSTR path, bool custom, bool create) noexcept {
	lstrcpynW(path, szIniFile, MAX_PATH);
	if (!PathRemoveFileSpecW(path) || !PathAppendW(path, custom ? L"Syntax\\Custom" : L"Syntax\\Overrides")) return false;
	return !create || PathIsDirectoryW(path) || SHCreateDirectoryExW(nullptr, path, nullptr) == ERROR_SUCCESS;
}

bool Syntax_GetSchemePath(LPWSTR path, std::wstring_view id, bool createFolder) noexcept {
	if (!ValidId(id) || !Syntax_GetFolder(path, !IsPreset(id), createFolder)) return false;
	const std::wstring name = std::wstring(id) + L".ini";
	return PathAppendW(path, name.c_str()) != FALSE;
}

bool Syntax_GetStylePath(LPWSTR path, bool createFolder) noexcept {
	return Syntax_GetFolder(path, false, createFolder) && PathAppendW(path, SyntaxStyleFile);
}

bool Syntax_ValidateRules(std::wstring_view text, std::vector<SyntaxRule> &rules, size_t &invalidLine) {
	std::vector<SyntaxRule> parsed;
	invalidLine = 0;
	if (text.size() > MaxRuleText) return false;
	while (!text.empty()) {
		++invalidLine;
		const auto end = text.find(L'\n');
		auto line = text.substr(0, end);
		if (!line.empty() && line.back() == L'\r') line.remove_suffix(1);
		if (!line.empty()) {
			SyntaxRule rule;
			if (parsed.size() >= MaxRules || !ReadRule(line, rule)) return false;
			parsed.push_back(std::move(rule));
		}
		if (end == std::wstring_view::npos) break;
		text.remove_prefix(end + 1);
	}
	rules = std::move(parsed);
	return true;
}

bool Syntax_LoadScheme(std::wstring_view id, SyntaxScheme &out) {
	WCHAR path[MAX_PATH]{};
	if (!Syntax_GetSchemePath(path, id, false)) return false;
	if (!PathFileExistsW(path)) {
		if (!IsPreset(id)) return false;
		out = Preset(id);
		return true;
	}
	SyntaxScheme scheme = Preset(id);
	WCHAR name[96]{}, extensions[256]{};
	GetPrivateProfileStringW(L"Syntax", L"Name", IsPreset(id) ? scheme.name.c_str() : L"", name, COUNTOF(name), path);
	GetPrivateProfileStringW(L"Syntax", L"Extensions", L"", extensions, COUNTOF(extensions), path);
	if (!*name) return false;
	scheme.name = name;
	scheme.extensions = extensions;
	const auto parsedExtensions = Extensions(scheme.extensions);
	if (!std::all_of(parsedExtensions.begin(), parsedExtensions.end(), ValidExtension)) return false;
	if (!IsPreset(id)) {
		scheme.inheritTxt = GetPrivateProfileIntW(L"Syntax", L"InheritTxtSyntax", scheme.inheritTxt, path) != 0;
		scheme.baseLanguage = GetPrivateProfileIntW(L"Syntax", L"BaseLanguage", 0, path);
	}
	std::wstring rules;
	for (size_t i = 1; i <= MaxRules; ++i) {
		WCHAR key[8]{}, value[512]{};
		wsprintfW(key, L"%02d", static_cast<int>(i));
		const DWORD length = GetPrivateProfileStringW(L"Rules", key, L"", value, COUNTOF(value), path);
		if (!length) break;
		if (length >= COUNTOF(value) - 1) return false;
		rules.append(value).append(L"\n");
	}
	size_t invalidLine = 0;
	if (!Syntax_ValidateRules(rules, scheme.rules, invalidLine)) return false;
	if (scheme.baseLanguage) {
		if (!scheme.rules.empty()) return false;
		const UINT count = GetPrivateProfileIntW(L"Syntax", L"StyleCount", 0, path);
		if (count > 256) return false;
		for (UINT index = 0; index < count; ++index) {
			WCHAR key[8]{}, value[128]{};
			wsprintfW(key, L"%u", index);
			GetPrivateProfileStringW(L"Styles", key, L"", value, COUNTOF(value), path);
			scheme.styles.emplace_back(value);
		}
	}
	out = std::move(scheme);
	return true;
}

std::vector<SyntaxScheme> Syntax_ListSchemes() {
	std::vector<SyntaxScheme> result;
	for (const auto id : {L"plain-text", L"txt-syntax"}) {
		SyntaxScheme scheme;
		if (!Syntax_LoadScheme(id, scheme)) scheme = Preset(id);
		result.push_back(std::move(scheme));
	}
	WCHAR glob[MAX_PATH]{};
	if (!Syntax_GetFolder(glob, true, false) || !PathAppendW(glob, L"*.ini")) return result;
	WIN32_FIND_DATAW data{};
	const HANDLE search = FindFirstFileW(glob, &data);
	if (search != INVALID_HANDLE_VALUE) {
		do {
			if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			std::wstring id(data.cFileName);
			id.resize(id.size() - 4);
			SyntaxScheme scheme;
			if (Syntax_LoadScheme(id, scheme)) result.push_back(std::move(scheme));
		} while (FindNextFileW(search, &data));
		FindClose(search);
	}
	return result;
}

std::wstring Syntax_SchemeForExtension(LPCWSTR path) {
	LPCWSTR ext = PathFindExtensionW(path);
	if (*ext != L'.' || !ext[1]) return {};
	WCHAR bindingPath[MAX_PATH]{}, binding[64]{};
	if (BindingPath(bindingPath, false)
		&& GetPrivateProfileStringW(L"Extensions", ext + 1, L"", binding, COUNTOF(binding), bindingPath)) {
		SyntaxScheme scheme;
		if (Syntax_LoadScheme(binding, scheme) && HasExtension(scheme.extensions, ext + 1)) return scheme.id;
		return {};
	}
	for (const auto &scheme : Syntax_ListSchemes()) {
		if (HasExtension(scheme.extensions, ext + 1)) return scheme.id;
	}
	return {};
}

bool Syntax_CanApplySavedPath(LPCWSTR path) {
	const LPCWSTR file = PathFindFileNameW(path);
	const LPCWSTR extension = PathFindExtensionW(file);
	if (!StrCaseEqual(extension, L".ini")) return false;
	const std::wstring_view id(file, extension - file);
	WCHAR canonical[MAX_PATH]{};
	SyntaxScheme validated;
	return Syntax_GetSchemePath(canonical, id, false) && PathEqual(path, canonical) && Syntax_LoadScheme(id, validated);
}

std::string Syntax_EncodeLexerRules(const SyntaxScheme &scheme) {
	std::string result;
	constexpr char kinds[] = {'k', 'p', 'd'};
	for (const auto &rule : scheme.rules) {
		result.push_back(kinds[static_cast<int>(rule.kind)]);
		result.push_back('\t');
		result += Utf8(rule.pattern);
		result.push_back('\t');
		result += Utf8(rule.closing);
		result.push_back('\n');
	}
	return result;
}
