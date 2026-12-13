# 上游同步与分支约定

本项目是 Notepad4（`zufuliu/notepad4`）的个人二开。目标不是另起一个编辑器，而是**在官方骨架上做薄钩子**，让上游合并保持可操作。

## 分支模型

| 分支 / 引用 | 用途 | 规则 |
| --- | --- | --- |
| `main`（本地） | 官方基线镜像，当前对齐 `v26.12r6496`（`c86217e8`） | **只允许 fast-forward**；不提交个人改动，不从个人分支合并进来 |
| `personal/rebuild-v26.12r6496` | 个人开发与发布分支 | 所有个人功能在这里提交 |
| `upstream` remote | `https://github.com/zufuliu/notepad4.git` | 只 fetch，不 push |
| `personal` remote | `https://github.com/Lauvex/Notepad4-TxtSyntax.git` | 个人分支与标签的发布目标 |

`main` 与个人默认分支互不合并。上游更新只通过 `upstream` 的 tag 进入个人分支。

## 上游同步流程

```text
git fetch upstream --tags
git switch -c sync/v26.12rXXXX personal/rebuild-v26.12r6496
git merge upstream/v26.12rXXXX
# 解决共享文件中的 // Personal: 钩子冲突
# 构建 Release x64 + 跑个人回归清单
git tag personal-v26.12rXXXX-1
```

建议开启 `git config rerere.enabled true`，冲突解决会被记住。合并后用 `git range-diff` 对比个人补丁在新基线上的变化。

## 发布前检查

发布或合并前确认：当前不在 `main`、`main` 与 `personal/main` 一致、官方基线是当前分支的祖先、`Personal.props`/资源 include 仍在、`upstream` 保持 fetch-only。

## 代码边界

- 个人实现放在 `src/Personal/**`，官方文件只留入口级钩子，统一标记 `// Personal:`。
- 官方文件中的 `// Personal:` 钩子说明见 [个人模块说明](src/Personal/README.md)；新增钩子必须同步更新该文档。
- 新个人源文件通过 [Personal.props](build/Personal.props) 的通配符自动加入工程，不再逐文件修改 `Notepad4.vcxproj`。
- 个人对话框、字符串、控件/命令 ID 在 `src/Personal/Resources/`；官方 `.rc` 只保留一行 include，`resource.h` 只保留一行个人头文件 include。
- 个人设置写入 `Config/Personal.ini`（schema + `Version`），不混入官方 `[Settings]`/`[Settings2]`；构建会把 `doc/*.ini` 复制为输出目录的 `*-default`，供「重置全部」使用。
- 标签栏绘制/交互在 `src/Personal/Tabs/TabBarUi.*`，标签会话控制器在 `TabSession.inl`；后者暂时共享 `Notepad4.cpp` 的文件状态，后续再决定是否引入显式 host。
- rc 文件在 [.gitattributes](.gitattributes) 中按 `-text` 字节原样存储，避免 CRLF/LF 差异把 diff 放大。

## 共享文件偏离预算

以官方基线 `c86217e8`（`v26.12r6496`）为参照，发布前核查共享文件偏离：

- `src/Notepad4.cpp` 为主要集成文件，已移除双轨自绘菜单/弹窗逻辑，统一回归上游原生 `DarkMode`。
- `src/DarkMode.cpp` 保留上游原生深色模式用于全部二级对话框与编辑器滚动条，仅为主窗口叠加轻量化壳层染色层（`PersonalShellColors`：Win11 DWM 标题栏、菜单栏、Rebar/工具栏、状态栏）；`scintilla/` 无主题或滚动条侵入改动。
- 次要结构例外：`src/Styles.cpp` 的个人主题样式加载通过 `src/Personal/Theme/ThemeStyles.inl` 隔离，个人方案覆盖逻辑通过 `src/Personal/Syntax/StyleSyntax.inl` 隔离；快捷键汇总窗口位于 `src/Personal/Settings/KeyboardShortcuts.cpp`；`locale/Locale.sln` 仅保留简体中文项目，恢复上游多语言时再同步。
- 其他共享文件只允许钩子级改动；`resource.h` 当前只剩一行 include，`Notepad4.rc` 只剩个人菜单/快捷键钩子。
- 新增/删除官方文件必须记录在接入清单中。

## 回归清单

每次合并上游后至少验证：

1. 标签页：新建/打开/切换/拖动/固定/关闭/单标签。
2. 备份与恢复：本地、WebDAV（坚果云与通用服务器）、密码凭据。
3. 弹窗：固定深浅配色、主题切换。
4. 「全部设置」窗口、菜单布局、全局搜索。
5. TXT Syntax 与中文资源。

## 最近同步记录

| 日期 | 官方基线 | 个人默认分支 | 备注 |
| --- | --- | --- | --- |
| 2026-12-14 | `v26.12r6496`（`c86217e8`） | `personal/rebuild-v26.12r6496` | 新增 6 套一体化全窗口主题（日光浅/松雾浅/复古浅/One Dark/复古暗/松影暗）及高对比度主窗口壳层染色；修复冷启动/恢复配置标题栏染色、One Dark/松影暗完整 86 节语法与缺文件兜底、TXT Syntax 行号边距、说明窗口加粗偏移与 239 项快捷键汇总；滚动条保持上游原生，21/21 回归测试通过 |
| 2026-12-05 | `v26.10r6392`（`46405bb8`） | `personal/rebuild-v26.10r6392` | 当前基线；标签 UI/会话、个人资源、`Personal.ini` schema、设置窗口与默认配置产出已落地；`Notepad4.cpp` 仍有约 1086 行集成偏离；个人主题默认样式已迁入 `Personal/Theme/ThemeStyles.inl` |
