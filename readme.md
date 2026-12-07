<p align="center"><img src="tools/images/icon/Notepad4/64.png" width="64" height="64" alt="Notepad4 TxtSyntax 图标" /></p>

<h1 align="center">Notepad4 TxtSyntax</h1>

<p align="center"><strong>面向 TXT 文档与日常笔记的轻量 Windows 编辑器</strong></p>

<p align="center"><img src="https://img.shields.io/badge/Platform-Windows-0078D4?style=flat-square" alt="Windows" /> <img src="https://img.shields.io/badge/Language-C%20%2F%20C%2B%2B-00599C?style=flat-square" alt="C 和 C++" /> <img src="https://img.shields.io/badge/UI-Win32-0078D4?style=flat-square" alt="Win32 原生界面" /> <img src="https://img.shields.io/badge/Editor-Scintilla-555555?style=flat-square" alt="Scintilla" /> <a href="License.txt"><img src="https://img.shields.io/badge/License-BSD%203--Clause-526A50?style=flat-square" alt="BSD 3-Clause" /></a></p>

<p align="center"><a href="https://github.com/Lauvex/Notepad4-TxtSyntax/releases">下载发行版</a> · <a href="#个人版功能">个人版功能</a> · <a href="#界面预览">界面预览</a> · <a href="#快速开始">快速开始</a> · <a href="#默认设置">默认设置</a> · <a href="#设置备份与恢复">备份与恢复</a> · <a href="#从源码构建">从源码构建</a></p>

---

**Notepad4 TxtSyntax** 基于 [Notepad4 v26.10r6392](https://github.com/zufuliu/notepad4/releases/tag/v26.10r6392)，补充了编辑纯文本、整理笔记和管理编辑器设置时需要的功能。界面提供简体中文和英文。

> **开发版提示**：个人版仍在持续修改，**可能存在 bug**。升级前请保留 `Documents\Notepad4-TxtSyntax\Config` 和 `Backups`；遇到问题请附上版本号、复现步骤和截图。

## 个人版功能

- **TXT Syntax 高亮**。打开 `.txt` 文件即可区分章节标题、列表、链接、日期和数字。按 `F12` 可选择其他语法。
- **多标签页**。在一个窗口打开多个文档，支持固定、拖拽排序和切回已打开的文件。开关位于 **设置 → 个人功能 → 多标签页**；从资源管理器打开的文件会进入已有窗口的标签页。
- **全局搜索**。按 `Ctrl+Shift+Q` 搜索菜单命令、已打开的标签及其正文、当前文档和最近文件。菜单命令支持用空格分隔多个关键词，顺序不限；文件名、路径和正文按连续文本匹配。
- **菜单与主题**。默认使用按功能分组的菜单，可在 **设置 → 按功能分组的菜单** 切换布局。主题入口位于分组布局的 **设置 → 主题风格**，或官方布局的 **语法高亮 → 主题风格**。
- **自定义主题**。内置主题可直接应用。在 **主题风格 → 管理主题** 中选中内置主题，点 **复制到自定义** 并选择 3 个槽位之一，再调颜色、名称或打开 INI。更改会实时预览到示例和主窗口，保存后写入该槽位。
- **全部设置**。从 **设置 → 全部设置** 按分类或关键词查找设置；窗口可调整大小。支持的开关可按单项或分类即时重置，全部恢复默认会在下次启动时生效。其他个人窗口（包括主题管理）保持固定尺寸，避免布局错位。
- **公共字体**。默认代码字体和默认文本字体保存在 `Config\Notepad4.ini` 的公共设置中，所有主题共用；切换主题不会要求重新设置字体。
- **快捷键汇总**。从 **帮助 → 快捷键汇总** 按键位、操作名称或菜单路径搜索，也可按窗口或使用场景筛选。
- **状态栏编码入口**。单击状态栏的编码名称，为当前文档选择编码。
- **设置备份与恢复**。从 **设置 → 备份与恢复** 管理本地和 WebDAV 历史，按版本和范围恢复设置。备份窗口只管理版本，不提供差异预览。
- **文件夹打开**。标签页右键 **打开所在文件夹** 使用资源管理器；编辑器中的文件夹跳转和 **文件 → 浏览** 默认使用 matepath，关闭 **设置 → 使用 matepath 打开文件夹** 后才回退到资源管理器。
- **个人版帮助**。从 **帮助 → 个人版功能与设置** 打开独立说明窗口，按功能、快捷键、matepath 和数据目录分段显示，支持滚动和复制。
- **个人版项目主页**。从 **帮助 → 个人版项目主页** 打开个人版仓库。

## 界面预览

<details open>
<summary><strong>TXT Syntax 高亮</strong></summary>

![松林浅色主题下的 TXT Syntax，展示章节标题、列表、日期及数字高亮](doc/screenshots/txt-syntax.png)

</details>

<details>
<summary><strong>主题管理与英文界面</strong></summary>

![松林浅色主题下的管理主题窗口，左侧为配色项目，右侧为实时预览](doc/screenshots/theme-editor.png)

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

按 `Ctrl+Shift+Q` 打开浮动搜索。搜索菜单命令时，可以用空格分隔关键词，顺序不限。例如「字体 代码」可找到「默认代码字体」。文件名、路径与正文按连续文本匹配。

同一菜单路径的结果默认展开，悬停在命令上可查看完整路径。按方向键浏览结果，按 `Enter` 执行命令或跳转。执行后可继续搜索，按 `Esc` 关闭窗口。搜索面板可调整大小，每次重新打开时恢复默认大小。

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
| 菜单布局和界面主题 | 按功能分组的菜单、官方浅色主题 |
| 多标签页、全局搜索、恢复标签页 | 开启 |
| 退出时备份设置 | 开启，有变化时生成本地备份 |
| WebDAV | 功能开启；未填写地址时不会上传 |
| 备份历史与恢复范围 | 默认查看本地历史，每个位置保留 10 份；恢复时默认勾选所有范围 |
| 窗口尺寸 | 全部设置可调整；其他个人窗口和主题管理固定尺寸 |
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
| **菜单与主题** | [MenuLayout.cpp](src/Personal/Settings/MenuLayout.cpp) 组织菜单，[PersonalThemes.cpp](src/Personal/Theme/PersonalThemes.cpp) 管理预设与窗口配色，[ThemeEditor.cpp](src/Personal/Theme/ThemeEditor.cpp) 实现管理窗口，[Styles.cpp](src/Styles.cpp) 应用编辑区及语法样式。 |
| **多标签页** | [TabStrip.cpp](src/Personal/Tabs/TabStrip.cpp) 负责标签栏布局与绘制，[TabOpenRouter.cpp](src/Personal/Tabs/TabOpenRouter.cpp) 负责进程间文件转交，[TabBarUi.cpp](src/Personal/Tabs/TabBarUi.cpp) 负责标签交互和资源管理器文件夹跳转。 |
| **搜索与设置** | [GlobalSearch.cpp](src/Personal/Search/GlobalSearch.cpp) 负责全局搜索，[SettingsDialog.cpp](src/Personal/Settings/SettingsDialog.cpp) 管理全部设置的分类、表单和重置，[PersonalGuide.cpp](src/Personal/Settings/PersonalGuide.cpp) 提供独立帮助窗口。 |
| **帮助与提示** | [Dialogs.cpp](src/Dialogs.cpp) 负责快捷键汇总和主页链接，[PersonalGuide.cpp](src/Personal/Settings/PersonalGuide.cpp) 负责个人版说明，[DarkMode.cpp](src/DarkMode.cpp) 与 [Helpers.cpp](src/Helpers.cpp) 让确认框和状态提示相对触发窗口居中。 |
| **备份与配置** | [PersonalStorage.cpp](src/Personal/Storage/PersonalStorage.cpp) 管理本地与 WebDAV 版本、恢复归档和凭据，[matepath.cpp](matepath/src/matepath.cpp) 接入统一配置目录。 |
| **语言与构建** | 英文和简中分别使用 [Notepad4.rc](src/Notepad4.rc) 与 [简中资源](locale/zh-Hans/Notepad4.rc)。Visual Studio 构建入口在 [build/VisualStudio](build/VisualStudio)。 |

## 个人版结构

个人实现集中在 `src/Personal`，官方文件只保留入口级 `// Personal:` 钩子；结构约定和上游合并流程见 [UPSTREAM.md](UPSTREAM.md)。

| 位置 | 作用 |
| --- | --- |
| [src/Personal/Tabs](src/Personal/Tabs) | 标签工作区、标签栏布局/绘制/交互、进程间文件转交和标签会话控制器。 |
| [src/Personal/Settings](src/Personal/Settings) | 菜单布局、全部设置窗口、个人版帮助窗口、快捷键汇总、Personal.ini schema 与重置。 |
| [src/Personal/Search](src/Personal/Search) | 全局搜索窗口、结果收集、选项和历史。 |
| [src/Personal/Theme](src/Personal/Theme) | 主题预设、配色加载、主题编辑器和窗口配色。 |
| [src/Personal/Storage](src/Personal/Storage) | 本地/WebDAV 备份、恢复归档、凭据和配置目录。 |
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

发布用 ZIP 命名为 `Notepad4-TxtSyntax-v26.10r6392-win64.zip`，附带 [TXT Syntax 的 MIT 许可](licenses/TXT-Syntax-MIT.txt) 和根目录的 `License.txt`。

## 已知限制

- 个人版为持续开发版本，**可能存在 bug**；发布说明会同步列出主要风险。
- 备份导出和主题导入导出使用 Windows 文件选择器，不使用 matepath；matepath 只负责文件夹/文件浏览窗口。
- 全局搜索的空格分隔关键词目前主要用于菜单命令；正文和最近文件按连续文本匹配。
- 主题名称为用户输入内容，切换英文界面后不会自动翻译。

## 上游与许可

- 上游项目和发行记录见 [Notepad4 官方仓库](https://github.com/zufuliu/notepad4)。
- 上游及第三方许可见 [License.txt](License.txt)。TXT Syntax 的 MIT 许可见 [TXT-Syntax-MIT.txt](licenses/TXT-Syntax-MIT.txt)。
