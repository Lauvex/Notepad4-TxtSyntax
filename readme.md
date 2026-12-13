<p align="center"><img src="tools/images/icon/Notepad4/64.png" width="64" height="64" alt="Notepad4 TxtSyntax 图标" /></p>

<h1 align="center">Notepad4 TxtSyntax</h1>

<p align="center"><strong>面向 TXT 文档与日常笔记的轻量 Windows 编辑器</strong></p>

<p align="center"><img src="https://img.shields.io/badge/Platform-Windows-0078D4?style=flat-square" alt="Windows" /> <img src="https://img.shields.io/badge/Language-C%20%2F%20C%2B%2B-00599C?style=flat-square" alt="C 和 C++" /> <img src="https://img.shields.io/badge/UI-Win32-0078D4?style=flat-square" alt="Win32 原生界面" /> <img src="https://img.shields.io/badge/Editor-Scintilla-555555?style=flat-square" alt="Scintilla" /> <a href="License.txt"><img src="https://img.shields.io/badge/License-BSD%203--Clause-526A50?style=flat-square" alt="BSD 3-Clause" /></a></p>

<p align="center"><a href="https://github.com/Lauvex/Notepad4-TxtSyntax/releases">下载发行版</a> · <a href="#个人版功能">个人版功能</a> · <a href="#界面预览">界面预览</a> · <a href="#快速开始">快速开始</a> · <a href="#默认设置">默认设置</a> · <a href="#设置备份与恢复">备份与恢复</a> · <a href="#从源码构建">从源码构建</a></p>

---

**Notepad4 TxtSyntax** 基于 [Notepad4 v26.12r6496](https://github.com/zufuliu/notepad4/releases/tag/v26.12r6496)，补充了编辑纯文本、整理笔记和管理编辑器设置时需要的功能。界面提供简体中文和英文。

> **开发版提示**：个人版仍在持续修改，**可能存在 bug**。升级前请保留 `Documents\Notepad4-TxtSyntax\Config` 和 `Backups`；遇到问题请附上版本号、复现步骤和截图。

## 个人版功能

- **TXT Syntax 高亮**。打开 `.txt` 文件即可区分章节标题、列表、链接、日期和数字。按 `F12` 可选择其他语法。
- **多标签页**。在一个窗口打开多个文档，支持未保存圆点提示、悬停固定/关闭按钮、拖拽排序、单标签自动隐藏、标签栏末尾 `+` 按钮与双击空白区新建标签。右键支持复制路径、打开所在文件夹、固定/取消固定、关闭其他/右侧标签页及重新打开已关闭标签（`Ctrl+Shift+T`）。开关位于 **设置 → 个人功能 → 多标签页** / **单标签时自动隐藏标签栏**；从资源管理器打开的文件会进入已有窗口的标签页。
- **全局搜索**。按 `Ctrl+Shift+Q` 打开无标题栏、支持四边拖拽缩放的命令面板。默认展示已打开标签、最近文件与常用命令；支持子序列模糊匹配、空格分隔多关键词与长路径中间省略。焦点始终保留在输入框，按 `↑`/`↓`/`Page Up`/`Page Down` 即可在结果间切换，`Enter` 执行、`Esc` 关闭。
- **菜单与主题**。默认使用按功能分组的菜单，可在 **设置 → 按功能分组的菜单** 切换布局。全面回归上游 Win10/11 原生深色模式底座，提供官方 3 选项（跟随系统 / 浅色 / 暗色）与 4 套经典编辑器配色预设（Solarized Light / Tango Warm Dark / Gruvbox Dark / Gruvbox Light）；所有个人弹窗与滚动条统一暗色适配。
- **全部设置**。从 **设置 → 全部设置** 按分类或关键词查找设置，窗口可自由缩放并记住尺寸。支持的开关可按单项或分类即时重置，全部恢复默认会在下次启动时生效。
- **公共字体**。默认代码字体和默认文本字体保存在 `Config\Notepad4.ini` 的公共设置中，所有主题共用；切换主题不会要求重新设置字体。
- **快捷键汇总**。从 **帮助 → 快捷键汇总** 按键位、操作名称或菜单路径搜索，也可按窗口或使用场景筛选。默认按顶层菜单顺序排序，支持自由缩放与双击直接执行主窗口命令。
- **状态栏编码入口**。单击状态栏的编码名称，为当前文档选择编码。
- **设置备份与恢复**。从 **设置 → 备份与恢复** 管理本地和 WebDAV 历史，按版本和范围恢复设置。采用 `ConfigArchive` / `WebDavClient` / `PersonalStorage` 三层解耦架构，全部 WebDAV 网络操作在后台线程异步执行不阻塞界面；窗口支持自由拉伸缩放。
- **全部个人窗口自由缩放**。全部设置、快捷键汇总、备份与恢复、WebDAV 连接、个人版功能与设置及全局搜索均支持自由调整大小，默认尺寸针对中英文高 DPI 场景优化。
- **文件夹打开**。标签页右键 **打开所在文件夹** 使用资源管理器；编辑器中的文件夹跳转和 **文件 → 浏览** 默认使用 matepath，关闭 **设置 → 使用 matepath 打开文件夹** 后才回退到资源管理器。
- **个人版帮助**。从 **帮助 → 个人版功能与设置** 打开独立说明窗口，按功能、快捷键、matepath 和数据目录分段显示，支持滚动和复制。
- **个人版项目主页**。从 **帮助 → 个人版项目主页** 打开个人版仓库。

## 界面预览

<details open>
<summary><strong>TXT Syntax 高亮</strong></summary>

![松林浅色主题下的 TXT Syntax，展示章节标题、列表、日期及数字高亮](doc/screenshots/txt-syntax.png)

</details>

<details>
<summary><strong>英文界面</strong></summary>

![英文界面下的 TXT Syntax 文档](doc/screenshots/english-ui.png)

</details>

<details>
<summary><strong>个人版帮助</strong></summary>

![个人版功能与设置帮助窗口，按功能、全局搜索、matepath、数据目录和快捷键分段](doc/screenshots/personal-guide.png)

</details>

<details>
<summary><strong>全局搜索与全部设置</strong></summary>

![全局搜索按菜单路径归并字体相关命令](doc/screenshots/global-search.png)

![全部设置左侧为分类树，右侧为可操作的设置项](doc/screenshots/all-settings.png)

</details>

<details>
<summary><strong>快捷键汇总</strong></summary>

![快捷键汇总显示快捷键、操作或菜单路径和适用范围](doc/screenshots/keyboard-shortcuts.png)

</details>

<details>
<summary><strong>备份与恢复</strong></summary>

![备份与恢复窗口中的自动备份、版本列表与恢复范围](doc/screenshots/settings-backup.png)

</details>

## 快速开始

1. 从 [GitHub Releases](https://github.com/Lauvex/Notepad4-TxtSyntax/releases) 下载便携 ZIP，解压后运行 `Notepad4.exe`。
2. 需要切换语言时，从设置菜单打开「语言」，选择简体中文或英文后重启。官方菜单布局的语言入口位于「外观」下。
3. 打开 `.txt` 文档使用 TXT Syntax。在 **帮助 → 个人版功能与设置** 查看新增功能入口。

### 全局搜索

按 `Ctrl+Shift+Q` 打开无标题栏命令面板。空输入时默认展示已打开标签页、最近文件与常用命令。搜索菜单命令时支持空格分隔多关键词与子序列模糊匹配；悬停在命令上可查看完整路径。

焦点始终保留在输入框内：按 `↑`/`↓`/`Page Up`/`Page Down` 直接在可执行结果间移动，按 `Enter` 执行命令或跳转，按 `Esc` 关闭窗口。面板支持通过左右及底边自由拖拽调整大小。

### 新增快捷键

| 快捷键 | 操作 |
| --- | --- |
| `Ctrl+Shift+Q` | 打开全局搜索 |
| `Ctrl+Alt+Page Up` | 切换到上一个标签页 |
| `Ctrl+Alt+Page Down` | 切换到下一个标签页 |
| `Ctrl+Shift+F4` | 关闭当前标签页。已固定的标签页需先取消固定。 |

## 默认设置

个人版默认启用全部功能。旧版 `Personal.ini` 升级到 `Version=2` 时会一次性启用下列开关；之后用户手动关闭的项仍会保留。

| 设置 | 默认值 |
| --- | --- |
| `.txt` 的语法高亮 | TXT Syntax |
| 菜单布局和界面主题 | 按功能分组的菜单、跟随系统 |
| 多标签页、全局搜索、恢复标签页 | 开启（单标签自动隐藏默认关闭，可按需启用） |
| 退出时备份设置 | 开启，有变化时生成本地备份；同步到 WebDAV 采用短超时避免退出挂起 |
| WebDAV | 功能开启；未填写地址时不会上传；所有弹窗内操作均为后台异步执行 |
| 备份历史与恢复范围 | 默认查看本地历史，每个位置保留 10 份；恢复时默认勾选所有范围 |
| 窗口尺寸 | 全部 6 个个人窗口均支持自由拉伸缩放；「全部设置」记住窗口尺寸 |
| 界面语言 | 跟随系统，提供简体中文和英文 |

## 设置备份与恢复

- **自动备份**。启用「退出时备份更改」后，退出时如有设置变更，会创建本地版本。勾选「同步到 WebDAV」可同时上传。每处默认保留 10 份，可设置为 1 到 100 份。
- **手动备份**。在「备份版本」中选中本地或 WebDAV，列表自动刷新，备份按钮显示当前目的地。也可将设置导出为独立的 `.n4cfg` 文件。
- **版本恢复**。选择历史版本或本地归档，再勾选要恢复的范围。编辑器与界面、主题配色与样式、matepath 设置默认全部勾选。常用编辑器设置即时刷新，启动选项在相应程序下次打开时应用。
- **WebDAV 凭据**。密码存储在 Windows 凭据管理器中。再次打开连接设置时，可通过凭据状态判断密码是否已保存。

## 数据目录

所有个人数据默认位于 Windows「文档」下的 `Notepad4-TxtSyntax`，不会写入程序目录：

```text
Documents\Notepad4-TxtSyntax\
├── Config\             Notepad4.ini、Personal.ini、matepath.ini、主题配置
├── Backups\Settings\   *.n4cfg 备份和 Cloud.receipt
├── Exports\            手动导出的 *.n4cfg
└── Recovery\           恢复和 WebDAV 同步使用的临时文件
```

程序启动时会创建 `Config`、`Backups\Settings`、`Exports` 和 `Recovery`。下载新版后会自动读取这里已有的设置；`Personal.ini` 与官方 `Notepad4.ini` 分离。

## 技术栈

| 技术 | 用途 |
| --- | --- |
| **C17 / C++、Win32、Windows SDK** | 桌面应用、系统控件与资源 |
| **Scintilla** | 编辑组件与 TXT Syntax 词法分析 |
| **WinHTTP、Windows 凭据管理器** | WebDAV 通信与密码存储 |
| **Windows 资源编译器** | 英文资源和简体中文语言 DLL |
| **MSVC、MSBuild、PowerShell** | 本地构建、检查与便携归档 |

## 源码改动

| 模块 | 主要改动 |
| --- | --- |
| **TXT Syntax** | [LexTxtSyntax.cxx](scintilla/lexers/LexTxtSyntax.cxx) 实现词法规则，[stlTxtSyntax.cpp](src/EditLexers/stlTxtSyntax.cpp) 注册扩展名、关键字和样式。 |
| **菜单与主题** | [MenuLayout.cpp](src/Personal/Settings/MenuLayout.cpp) 组织菜单，[PersonalThemes.cpp](src/Personal/Theme/PersonalThemes.cpp) 管理预设与主题判定，[ThemeStyles.inl](src/Personal/Theme/ThemeStyles.inl) 与 [Styles.cpp](src/Styles.cpp) 应用编辑区及语法样式，整体回归上游 [DarkMode.cpp](src/DarkMode.cpp) 原生深色模式底座。 |
| **多标签页** | [TabStrip.cpp](src/Personal/Tabs/TabStrip.cpp) 负责标签栏布局与绘制（含 `+` 按钮、未保存圆点、画布融合与裁剪边界），[TabOpenRouter.cpp](src/Personal/Tabs/TabOpenRouter.cpp) 负责进程间文件转交，[TabBarUi.cpp](src/Personal/Tabs/TabBarUi.cpp) 负责标签交互、右键批量关闭/恢复与双击空白新建。 |
| **搜索与设置** | [GlobalSearch.cpp](src/Personal/Search/GlobalSearch.cpp) 负责无标题栏命令面板、模糊匹配、边缘拖拽与纯键盘流，[SettingsDialog.cpp](src/Personal/Settings/SettingsDialog.cpp) 管理全部设置的分类、表单和重置，[PersonalGuide.cpp](src/Personal/Settings/PersonalGuide.cpp) 提供可缩放帮助窗口。 |
| **帮助与提示** | [KeyboardShortcuts.cpp](src/Personal/Settings/KeyboardShortcuts.cpp) 负责可缩放快捷键汇总与双击执行，[PersonalGuide.cpp](src/Personal/Settings/PersonalGuide.cpp) 负责个人版说明，[DarkMode.cpp](src/DarkMode.cpp) 与 [Helpers.cpp](src/Helpers.cpp) 提供原生暗色滚动条适配、居中提示与空模板保护。 |
| **备份与配置** | [ConfigArchive.cpp](src/Personal/Storage/ConfigArchive.cpp) 负责纯归档编解码、原子写入与本地版本，[WebDavClient.cpp](src/Personal/Storage/WebDavClient.cpp) 负责无 UI 线程安全 WinHTTP 与凭据管理，[PersonalStorage.cpp](src/Personal/Storage/PersonalStorage.cpp) 负责纯 UI 弹窗与全异步任务通道，[matepath.cpp](matepath/src/matepath.cpp) 接入统一配置目录。 |
| **语言与构建** | 英文和简中分别使用 [Notepad4.rc](src/Notepad4.rc) 与 [简中资源](locale/zh-Hans/Notepad4.rc)。Visual Studio 构建入口在 [build/VisualStudio](build/VisualStudio)。 |

## 个人版结构

个人实现集中在 `src/Personal`，官方文件只保留入口级 `// Personal:` 钩子；结构约定和上游合并流程见 [UPSTREAM.md](UPSTREAM.md)。

| 位置 | 作用 |
| --- | --- |
| [src/Personal/Tabs](src/Personal/Tabs) | 标签工作区、标签栏布局/绘制/交互、进程间文件转交和标签会话控制器。 |
| [src/Personal/Settings](src/Personal/Settings) | 菜单布局、全部设置窗口、个人版帮助窗口、快捷键汇总、Personal.ini schema 与重置。 |
| [src/Personal/Search](src/Personal/Search) | 全局搜索窗口、结果收集、选项和历史。 |
| [src/Personal/Theme](src/Personal/Theme) | 精简主题预设元数据、主题暗色判定与 `ThemeStyles.inl` 默认样式钩子；窗口与控件暗色交由上游原生 `DarkMode` 处理。 |
| [src/Personal/Storage](src/Personal/Storage) | 三层解耦：`ConfigArchive.*`（纯归档与本地版本）、`WebDavClient.*`（无 UI 线程安全 WebDAV 与凭据）、`PersonalStorage.*`（纯 UI 对话框与异步通道）。 |
| [src/Personal/Syntax](src/Personal/Syntax) | 旧版语法配置兼容和 TXT Syntax 样式接入。 |
| [src/Personal/Resources](src/Personal/Resources) | 个人对话框、字符串和资源 ID；官方 rc 只留 include。 |
| [build/Personal.props](build/Personal.props) | 通配收录 `src/Personal` 源文件，并把默认配置复制到输出目录。 |
| `Config/Personal.ini` | 个人设置（含 `Version=2`），与官方 `Notepad4.ini` 分离。 |


## 从源码构建

在 Windows 上安装 Visual Studio 的 **使用 C++ 的桌面开发** 工作负载。在命令提示符中切换到仓库根目录，再运行以下命令。

```bat
build\VisualStudio\build.bat Build x64 Release 1
locale\build.bat Build x64 Release 1
```

输出目录为 `build\bin\Release\x64\`。英文资源内置在 `Notepad4.exe` 和 `matepath.exe` 中，简中资源位于输出目录的 `locale\zh-Hans\`。如果脚本找不到安装在自定义目录中的 Visual Studio，可先把 `VSINSTALLDIR` 设为对应安装目录。

### 本地打包

构建后可用 PowerShell 打包发布文件。发布 ZIP 至少包含：

```text
Notepad4.exe
matepath.exe
locale\zh-Hans\Notepad4.dll
locale\zh-Hans\matepath.dll
*.ini-default
License.txt / readme.md / version.txt
```

发布用 ZIP 命名为 `Notepad4-TxtSyntax-v26.12r6496-win64.zip`，附带 [TXT Syntax 的 MIT 许可](licenses/TXT-Syntax-MIT.txt) 和根目录的 `License.txt`。

## 已知限制

- 个人版为持续开发版本，**可能存在 bug**；发布说明会同步列出主要风险。
- 备份导出和主题导入导出使用 Windows 文件选择器，不使用 matepath；matepath 只负责文件夹/文件浏览窗口。
- 全局搜索的空格分隔关键词目前主要用于菜单命令；正文和最近文件按连续文本匹配。
- 主题名称为用户输入内容，切换英文界面后不会自动翻译。

## 上游与许可

- 上游项目和发行记录见 [Notepad4 官方仓库](https://github.com/zufuliu/notepad4)。
- 上游及第三方许可见 [License.txt](License.txt)。TXT Syntax 的 MIT 许可见 [TXT-Syntax-MIT.txt](licenses/TXT-Syntax-MIT.txt)。
