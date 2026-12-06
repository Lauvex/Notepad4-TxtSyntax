#pragma once
#include <windows.h>

using ThemeEditorSwitch = void (*)(HWND, int) noexcept;
using ThemeEditorRepaint = void (*)() noexcept;
using ThemeEditorIsFileOpen = bool (*)(LPCWSTR) noexcept;
INT_PTR ThemeEditor_Show(HWND owner, bool chinese, ThemeEditorSwitch switchTheme,
	ThemeEditorRepaint repaint, ThemeEditorIsFileOpen isFileOpen) noexcept;
