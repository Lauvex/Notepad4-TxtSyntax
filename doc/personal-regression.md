# Personal regression checklist

Run from the repository root after a Release x64 build:

```powershell
build\VisualStudio\build.bat Build x64 Release 1
locale\build.bat Build x64 Release 1
```

## Dialog smoke test

Launch the app from Explorer (not an elevated shell) and open each window:

| Command | Window | Key control |
| --- | --- | --- |
| `40818` | WebDAV | 203 URL |
| `40824` | All Settings | 229 query |
| `40822` | Backup and Restore | 234 version list |
| `40827` | Keyboard Shortcuts | 232 query |
| `40815` | Global Search | 201 query |
| `40814` | Personal Guide | 256 guide text |

Last result: all 6 personal windows open with the expected controls, keep
`WS_THICKFRAME` for resizing, and apply dark-mode scrollbars and themes
consistently (`21/21 PASSED, 0 FAILED`).

## Manual checks

- Settings: resize the window and verify the layout follows; inline tab width /
  autosave interval / long-line column / column-wrap values accept 1..limit and
  reject invalid values.
- WebDAV: URL presets, password show/hide, optional proxy field, inline test
  status.
- Backup: version size and archive file count.
- Tabs: middle-click close, `Ctrl+Shift+T`, `+` button and double-click blank
  area to create a new tab, single-tab auto-hide (`40830`), context menu
  (reveal in Explorer, copy file name, close others / close to the right / close
  all / reopen closed), restart restores tabs.
- Themes: official 3 options plus 6 cohesive full-window themes (Solarized
  Light, Pine Light, Gruvbox Light, One Dark, Gruvbox Dark, Pine Dark); verify
  cold-start title bar color applies without switching themes, shell/tab text
  contrast is crisp on all 6 palettes, One Dark / Pine Dark keep dark canvas
  colors even if user Config INIs are missing (`PersonalTheme_FallbackStyle`),
  and scrollbars remain native upstream.
- Keyboard Shortcuts: verify 239+ main-window shortcuts appear in top-menu
  order, double-click runs the command, and `Ctrl+C` / context menu copies the
  selected row.
- Global Search: borderless command palette, edge-drag resize, default
  recommendations, fuzzy matching, middle-ellipsized recent paths, and
  keyboard-only navigation (`Up`/`Down`/`Page Up`/`Page Down` keep focus in the
  query box).
- Menus: grouped-menu and tabs switches keep the dropdown open; the change is
  applied after the dropdown closes, and is not lost if the menu is dismissed.
- Search: scope, history, regex options and title result count. A query with
  `|` or `\` must survive a restart through the escaped `SearchHistory` value.
- WebDAV: a connection test against an unreachable URL must return an error
  (it may take the network timeout) instead of crashing the process.
- Data layout: after first launch, `Documents\Notepad4-TxtSyntax` contains
  `Config` (Notepad4.ini, Personal.ini, matepath.ini, theme INIs),
  `Backups\Settings`, `Exports` and `Recovery`; no personal settings are
  written to the program directory or `%LOCALAPPDATA%` in the normal case.
- Language: switch the UI to English and open the personal windows plus the
  guide; no Chinese remains except user-provided theme names. Switch back and
  verify the Chinese resources still load.
- Defaults: a missing or upgraded `Personal.ini` has all personal feature
  switches on; `Version=2` and `PersonalGuideVersion=3`.
- Help: the guide shows the data tree, matepath behavior, space-separated menu
  search and the "backup has no diff preview" note.
- CI: Personal CI and TxtSyntax Windows x64 must pass on the pushed commit.

## Known limits

- The harness cannot inject keyboard input into the elevated app process, so
  search snippet/regex visual typing still needs a manual pass.
- 200% display scaling is not available in this environment; 144% has been
  checked. Review `Settings_Layout` and dialog templates on a 200% machine.
- Backup and theme import/export use the Windows file picker, not matepath.
