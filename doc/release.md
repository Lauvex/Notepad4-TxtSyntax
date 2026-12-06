# Notepad4 TxtSyntax 发布说明

## Notepad4 TxtSyntax v26.10r6392（个人版）

> **可能存在 bug。** 个人版仍在持续维护，功能、布局和配置格式可能继续调整。升级前请保留
> `Documents\Notepad4-TxtSyntax\Config` 与 `Backups`，遇到问题请附版本号、复现步骤和截图。

### 本次变化

- 个人版功能默认全部启用；旧 `Personal.ini` 升级到 `Version=2` 时一次性启用标签页、全局搜索、
  分组菜单、退出备份、WebDAV 和标签页恢复。
- 重做 **帮助 → 个人版功能与设置**：独立窗口、更大字体、分区排版，补充空格分隔搜索、
  matepath 和完整数据目录说明。
- 恢复 **全部设置** 窗口缩放；其他个人窗口和主题管理保持固定尺寸。
- 备份窗口移除不可靠的差异预览，只保留版本管理。
- 恢复官方换行符不一致对话框；个人内联提示条只用于编码和文件变化提示。
- 英文界面补齐：语言菜单、帮助窗口、文件选择器和个人菜单文案。
- 标签页右键“打开所在文件夹”固定使用资源管理器；文件 → 浏览和编辑器文件夹跳转遵循 matepath 设置。
- 备份/主题文件选择器不再套用应用的深色对话框主题，优先使用系统文件对话框配色。

### 默认数据目录

```text
Documents\Notepad4-TxtSyntax\
├── Config\             Notepad4.ini、Personal.ini、matepath.ini、主题配置
├── Backups\Settings\   *.n4cfg 备份和 Cloud.receipt
├── Exports\            手动导出的 *.n4cfg
└── Recovery\           恢复和 WebDAV 同步临时文件
```

### 文件与要求

- Windows 10/11 x64。
- 便携包包含 `Notepad4.exe`、`matepath.exe`、简体中文资源、默认配置和许可证。
- 个人版功能仍在开发中，**可能存在 bug**；请先备份配置再升级。
- 英文和简体中文均可使用；用户自定义主题名称不会被自动翻译。
- 备份/主题的文件选择使用 Windows 文件选择器；matepath 用于文件夹/文件浏览入口。

### 验证

- Release x64 与 zh-Hans 资源构建通过。
- 六个个人窗口、帮助窗口和全部设置缩放 smoke test 通过。
- 备份窗口无差异预览控件；数据目录自动创建。
- 英文界面菜单和六个个人窗口未发现中文残留。
- GitHub Actions：Personal CI 和 TxtSyntax Windows x64。

### 已知限制

- 200% DPI 未在当前环境完整复核。
- 全局搜索的空格分隔关键词目前主要用于菜单命令；正文和最近文件按连续文本匹配。
- 备份与主题导出仍使用 Windows 文件选择器，不使用 matepath。
