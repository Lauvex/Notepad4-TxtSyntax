<p align="center"><img src="tools/images/icon/Notepad4/64.png" width="64" height="64" alt="Notepad4 TxtSyntax 图标" /></p>

<h1 align="center">Notepad4 TxtSyntax</h1>

<p align="center"><strong>面向 TXT 文档与日常笔记的轻量 Windows 编辑器</strong></p>

<p align="center"><img src="https://img.shields.io/badge/Platform-Windows-0078D4?style=flat-square" alt="Windows" /> <img src="https://img.shields.io/badge/Language-C%20%2F%20C%2B%2B-00599C?style=flat-square" alt="C 和 C++" /> <img src="https://img.shields.io/badge/UI-Win32-0078D4?style=flat-square" alt="Win32 原生界面" /> <img src="https://img.shields.io/badge/Editor-Scintilla-555555?style=flat-square" alt="Scintilla" /> <a href="License.txt"><img src="https://img.shields.io/badge/License-BSD%203--Clause-526A50?style=flat-square" alt="BSD 3-Clause" /></a></p>

<p align="center"><a href="https://github.com/Lauvex/Notepad4-TxtSyntax/releases">下载发行版</a> · <a href="#核心特性">核心特性</a> · <a href="#界面预览">界面预览</a> · <a href="#新增快捷键">快捷键</a> · <a href="#数据目录">数据目录</a> · <a href="#技术栈">技术栈</a> · <a href="#源码改动">源码改动</a> · <a href="#个人版结构">个人版结构</a> · <a href="#从源码构建">从源码构建</a></p>

---

**Notepad4 TxtSyntax** 基于 [Notepad4 v26.12r6496](https://github.com/zufuliu/notepad4/releases/tag/v26.12r6496)，针对纯文本写作与日常笔记补充了少量高频能力，提供简体中文和英文界面。升级前建议保留 `Documents\Notepad4-TxtSyntax\`。

## 核心特性

- **TXT Syntax 高亮**：打开 `.txt` 自动区分章节标题、列表、链接、日期与数字。
- **多标签页**：单窗口管理多个文档，支持拖拽排序、固定、未保存圆点、单标签自动隐藏、`+` 新建及双击空白新建；右键支持在资源管理器中定位、复制文件名、关闭其他 / 右侧 / 全部标签页与恢复已关闭标签。
- **全局搜索（`Ctrl+Shift+Q`）**：无标题栏、可拖拽缩放的命令面板，支持模糊匹配菜单命令、已打开标签、当前文档与最近文件；方向键直接切换结果，焦点始终留在输入框。
- **分组菜单、全部设置与快捷键汇总**：菜单默认按功能分组（可切回官方布局）；「全部设置」支持分类与关键词检索并记住窗口尺寸；「快捷键汇总」完整收录主窗口快捷键（239 项），支持搜索筛选、`Ctrl+C` / 右键复制与双击执行命令。
- **一体化全窗口主题与公共字体**：在官方浅色 / 暗色 / 跟随系统之上提供 6 套一体化全窗口主题（Solarized Light、Pine Light、Gruvbox Light、One Dark、Gruvbox Dark、Pine Dark），标题栏、菜单栏、工具栏、标签栏、编辑区与状态栏全窗口统一染色，二级对话框保持原生浅/暗色模式；默认字体跨主题共用。
- **本地备份与 WebDAV 同步**：退出时按变更自动生成 `.n4cfg` 本地备份，可选同步至 WebDAV；弹窗内云端操作全部后台异步执行，支持按模块选择性恢复，凭据存入 Windows 凭据管理器。

## 界面预览

<details open>
<summary><strong>TXT Syntax 高亮（Solarized Light）</strong></summary>

![Solarized Light 主题下的 TXT Syntax 与融色多标签栏](doc/screenshots/txt-syntax.png)

</details>

<details>
<summary><strong>全局搜索与全部设置</strong></summary>

![无标题栏全局搜索命令面板](doc/screenshots/global-search.png)

![全部设置窗口](doc/screenshots/all-settings.png)

</details>

<details>
<summary><strong>快捷键汇总与备份恢复</strong></summary>

![快捷键汇总窗口](doc/screenshots/keyboard-shortcuts.png)

![备份与恢复窗口](doc/screenshots/settings-backup.png)

</details>

<details>
<summary><strong>英文界面</strong></summary>

![英文界面下的 TXT Syntax 文档](doc/screenshots/english-ui.png)

</details>

## 新增快捷键

| 快捷键 | 操作 |
| --- | --- |
| `Ctrl+Shift+Q` | 打开全局搜索 |
| `Ctrl+Alt+Page Up` | 切换到上一个标签页 |
| `Ctrl+Alt+Page Down` | 切换到下一个标签页 |
| `Ctrl+Shift+F4` | 关闭当前标签页 |
| `Ctrl+Shift+T` | 重新打开已关闭标签 |

## 数据目录

所有个人配置与备份均存放在「文档」目录下，与程序目录分离，升级覆盖不会丢失设置：

```text
Documents\Notepad4-TxtSyntax\
├── Config\             Notepad4.ini、Personal.ini、matepath.ini、主题配置
├── Backups\Settings\   *.n4cfg 自动/手动备份与 Cloud.receipt
├── Exports\            手动导出的 *.n4cfg
└── Recovery\           恢复与同步临时文件
```

## 技术栈

| 技术 | 用途 |
| --- | --- |
| **C17 / C++20** | 核心编辑逻辑、模块化个人功能与线程安全异步任务 |
| **Win32 API / Windows SDK** | 原生窗口与自绘控件、Per-Monitor DPI V2、Common Controls、RichEdit、UxTheme |
| **Scintilla 5.7.0 / Lexilla 5.6.0** | 文本编辑引擎与 TXT Syntax 词法高亮 |
| **WinHTTP / XmlLite / Windows 凭据管理器** | 异步 WebDAV 同步、PROPFIND XML 解析与密码安全存储 |
| **MSVC / MSBuild / 资源编译器** | Release x64 主程序（`Notepad4.exe`、`matepath.exe`）与简体中文语言包 DLL 构建 |

## 源码改动

个人实现集中在 `src/Personal/`，官方共享文件仅保留入口级 `// Personal:` 钩子，以便后续合并上游：

| 模块 | 主要文件与职责 |
| --- | --- |
| **TXT Syntax** | [LexTxtSyntax.cxx](scintilla/lexers/LexTxtSyntax.cxx) 实现词法分析规则；[stlTxtSyntax.cpp](src/EditLexers/stlTxtSyntax.cpp) 注册扩展名、关键字与配色样式；[SyntaxConfig.cpp](src/Personal/Syntax/SyntaxConfig.cpp) 与 [StyleSyntax.inl](src/Personal/Syntax/StyleSyntax.inl) 处理样式接入与旧配置兼容。 |
| **多标签页** | [TabWorkspace.h](src/Personal/Tabs/TabWorkspace.h) 定义标签工作区状态；[TabStrip.cpp](src/Personal/Tabs/TabStrip.cpp) 负责标签栏布局、画布融色、未保存圆点、`+` 按钮与裁剪边界；[TabBarUi.cpp](src/Personal/Tabs/TabBarUi.cpp) 负责拖拽排序、悬停按钮、右键批量关闭/恢复与双击空白新建；[TabSession.inl](src/Personal/Tabs/TabSession.inl) 管理会话恢复与关闭历史；[TabOpenRouter.cpp](src/Personal/Tabs/TabOpenRouter.cpp) 处理单实例 IPC 转交；[TabNoticeBar.cpp](src/Personal/Tabs/TabNoticeBar.cpp) 提供文件变更/编码提示条。 |
| **全局搜索** | [GlobalSearch.cpp](src/Personal/Search/GlobalSearch.cpp) 实现无标题栏可拖拽缩放的命令面板、默认推荐、子序列模糊匹配、路径中间省略与纯键盘流导航。 |
| **菜单、设置与帮助** | [MenuLayout.cpp](src/Personal/Settings/MenuLayout.cpp) 组织分组菜单；[PersonalSettings.cpp](src/Personal/Settings/PersonalSettings.cpp) 管理 `Personal.ini` schema 与默认/重置逻辑；[SettingsDialog.cpp](src/Personal/Settings/SettingsDialog.cpp) 实现可缩放且记住尺寸的「全部设置」；[KeyboardShortcuts.cpp](src/Personal/Settings/KeyboardShortcuts.cpp) 实现可缩放、按菜单排序且双击执行的「快捷键汇总」；[PersonalGuide.cpp](src/Personal/Settings/PersonalGuide.cpp) 提供个人版说明窗口。 |
| **主题与暗色模式** | [PersonalThemes.cpp](src/Personal/Theme/PersonalThemes.cpp) 与 [ThemeStyles.inl](src/Personal/Theme/ThemeStyles.inl) 维护官方 3 选项 + 6 套一体化全窗口主题（高对比度 `PersonalShellColors` 壳层配色）、暗色判定、配色预设与缺文件兜底（`PersonalTheme_FallbackStyle`）；上游 [DarkMode.cpp](src/DarkMode.cpp) 在原生深色模式底座上扩展主窗口轻量化壳层染色（标题栏、菜单栏、工具栏、状态栏），二级对话框与滚动条保持原生实现；[Styles.cpp](src/Styles.cpp) 与 [Helpers.cpp](src/Helpers.cpp) 保留样式及空模板保护钩子。 |
| **备份与 WebDAV** | [ConfigArchive.cpp](src/Personal/Storage/ConfigArchive.cpp) 负责 `.n4cfg` 归档编解码、校验和、原子写入与本地版本；[WebDavClient.cpp](src/Personal/Storage/WebDavClient.cpp) 提供无 UI、线程安全的 WinHTTP 客户端、退出短超时与凭据管理；[PersonalStorage.cpp](src/Personal/Storage/PersonalStorage.cpp) 负责纯 UI 对话框、自绘备份列表与 `shared_ptr` 托管异步队列；[matepath.cpp](matepath/src/matepath.cpp) 接入统一配置目录。 |
| **资源与构建** | 个人对话框模板、字符串与 ID 统一放在 [src/Personal/Resources](src/Personal/Resources)，由 [Notepad4.rc](src/Notepad4.rc) 与 [locale/zh-Hans/Notepad4.rc](locale/zh-Hans/Notepad4.rc) 直接 `include`；[build/Personal.props](build/Personal.props) 通配收录 `src/Personal` 源码并复制默认配置与主题预设。 |

## 个人版结构

```text
src/Personal/
├── Tabs/                   标签工作区、布局绘制、交互、IPC 转交、会话与提示条
├── Search/                 无标题栏命令面板风格全局搜索
├── Settings/               分组菜单、全部设置、快捷键汇总、说明窗口与 Personal.ini schema
├── Theme/                  6 套一体化主题壳层配色、暗色判定、内置兜底与 ThemeStyles.inl 样式钩子
├── Storage/                三层解耦：ConfigArchive / WebDavClient / PersonalStorage
├── Syntax/                 TXT Syntax 样式接入与旧版语法配置兼容
├── Resources/              中英文个人对话框模板、字符串与资源 ID
├── PersonalCommands.inl    由 MsgCommand 引入的薄命令分发入口
└── README.md               个人模块边界说明与 Personal.ini 键值表
```

| 配套位置 | 作用 |
| --- | --- |
| [build/Personal.props](build/Personal.props) | 自动收录 `src/Personal/**/*.cpp\|h`，构建时复制主题预设与 `*-default` 默认配置 |
| [UPSTREAM.md](UPSTREAM.md) | 分支模型、上游同步流程与共享文件偏离约束 |
| [doc/personal-regression.md](doc/personal-regression.md) | 个人版弹窗与功能回归检查清单 |
| `Config/Personal.ini` | 个人版独立配置文件（当前 `Version=2`），与官方 `Notepad4.ini` 分离 |

## 从源码构建

安装 Visual Studio **使用 C++ 的桌面开发** 工作负载后，在仓库根目录运行：

```bat
build\VisualStudio\build.bat Build x64 Release 1
locale\build.bat Build x64 Release 1
```

产物位于 `build\bin\Release\x64\`。模块结构与上游同步规范见 [src/Personal/README.md](src/Personal/README.md) 和 [UPSTREAM.md](UPSTREAM.md)。

## 上游与许可

- 上游项目：[zufuliu/notepad4](https://github.com/zufuliu/notepad4)
- 许可协议：[License.txt](License.txt) 与 [TXT-Syntax-MIT.txt](licenses/TXT-Syntax-MIT.txt)
