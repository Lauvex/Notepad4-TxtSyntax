# Personal module map

This directory is the fork's own implementation area. Upstream files should only
contain small integration hooks marked with `// Personal:`.

| Module | Responsibility |
| --- | --- |
| `Tabs/` | Tab workspace, strip layout/painting, owner-drawn UI, tooltip/notice bar, tab session controller, inter-process open routing. |
| `Settings/` | Menu layout, all-settings window, personal guide dialog, keyboard shortcut overview, Personal.ini schema, window size memory, reset logic. |
| `Theme/` | Official 3 options + 6 full-window cohesive theme presets, high-contrast `PersonalShellColors` shell palettes, dark-mode query, and built-in fallback styles (`PersonalTheme_FallbackStyle`); `ThemeStyles.inl` holds personal default-style logic included by `Styles.cpp`. |
| `Search/` | Borderless, resizable Global Search command palette with fuzzy matching, default recommendations, and keyboard-first navigation. |
| `Storage/` | Three-layer architecture: `ConfigArchive.*` (archive codec, atomic writes, local versions), `WebDavClient.*` (headless thread-safe WinHTTP & Credential Manager), and `PersonalStorage.*` (UI dialogs with async channels). |
| `Syntax/` | Legacy syntax override/binding compatibility; `StyleSyntax.inl` holds personal syntax-scheme integration included by `Styles.cpp`. |
| `Resources/` | Personal dialogs, strings, resource IDs; included by the official rc files. |
| `PersonalCommands.inl` | Thin command entry included by `MsgCommand`. |

## Integration hooks in upstream files

- `src/Notepad4.cpp` includes the personal modules and `TabSession.inl` /
  `PersonalCommands.inl`; remaining code is file/message/state integration.
- `src/Notepad4.rc` and `locale/zh-Hans/Notepad4.rc` include the personal
  resource scripts.
- `src/resource.h` includes `Personal/Resources/Personal_res.h`.
- `src/Styles.cpp` only includes the two Personal theme/syntax `.inl` modules
  (`ThemeStyles.inl` and `StyleSyntax.inl`) and keeps small font/color-picker
  hooks; the theme logic lives in `src/Personal/Theme/` and `src/Personal/Syntax/`.
- `src/DarkMode.cpp` keeps upstream native dark mode for all dialogs and
  scrollbars, and adds a lightweight main-window shell tinting layer
  (`PersonalShellColors`: Win11 DWM caption, menu bar, rebar/toolbar, status
  bar) for the 6 cohesive themes.
- `src/Dialogs.cpp` only keeps the personal help-link hook and the message-box
  parent helper; the keyboard-shortcut overview lives in
  `src/Personal/Settings/KeyboardShortcuts.cpp`.
- `src/Notepad4.cpp` is the largest remaining integration (~1086 changed
  lines): menu/chrome, tab routing and settings wiring. The line count is a
  health warning, not a rewrite target: keep personal blocks identifiable and
  move code only when the boundary improves. New personal logic belongs in
  `src/Personal/`.
- `build/Personal.props` owns personal source globs, theme copies and default
  config copies; `Notepad4.vcxproj` only imports it.

## Data layout

All personal runtime data defaults to the current user's Documents folder. The
application creates the folders on first use; `Config` is the only writable
configuration location and `Backups\Settings` is the local backup archive.

```text
Documents\Notepad4-TxtSyntax\
  Config\                    Notepad4.ini, Personal.ini, matepath.ini, theme INI files
  Backups\Settings\          *.n4cfg backups and Cloud.receipt
  Exports\                   manually exported *.n4cfg files
  Recovery\                  temporary restore and WebDAV sync files
```

`tree.txt` in the user's reference folder is documentation only and is not
created by the application.

## Rules

- New personal source files live under this directory and are picked up by
  `build/Personal.props`.
- Do not add per-file entries to the upstream Visual Studio project.
- Put user-visible strings and dialog templates in `Resources/`, not in the
  upstream rc files.
- Keep `Config/Personal.ini` as the single personal settings file; official
  `Notepad4.ini` must not contain personal keys.

## Personal.ini keys

The schema lives in `Settings/PersonalSettings.cpp`; defaults are applied by
`PersonalSettings_Reset`.

| Key | Type | Purpose |
| --- | --- | --- |
| `Version` | int | Schema version (currently `2`). |
| `PersonalTabs` | bool | Enable the tab workspace. |
| `HideSingleTab` | bool | Auto-hide the tab bar when only one document is open. |
| `PersonalSearch` | bool | Enable Global Search. |
| `PersonalMenuLayout` | bool | Group menus by function. |
| `BackupSettingsOnExit` | bool | Create a local backup on exit. |
| `PersonalWebDAV` | bool | Enable WebDAV backup. |
| `WebDAVURL` / `WebDAVUser` / `WebDAVProxy` | string | WebDAV endpoint, user and optional proxy. |
| `GlobalSearchMatchCase` / `GlobalSearchWholeWord` / `GlobalSearchRegex` | bool | Search option defaults. |
| `SearchScopeMenu` / `SearchScopeTabs` / `SearchScopeText` / `SearchScopeRecent` | bool | Search range defaults. |
| `SearchHistory` | string | Recent queries, `\|` separated; `\|` and `\\` are escaped. |
| `RestoreTabs` / `SessionTabs` | bool/string | Restore the previous tab session. |
| `SettingsWidth` / `SettingsHeight` | int | Saved settings-window size at logical DPI. |
| `PersonalGuideVersion` | int | First-run guide marker. |
