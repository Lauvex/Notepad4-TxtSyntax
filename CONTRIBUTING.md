# 提交与拉取请求规范

本项目是 Notepad4 的个人二开分支。默认分支是 `personal/rebuild-v26.10r6392`，`main` 只作为官方上游镜像，不要直接向 `main` 提交个人改动。

## 提交信息

后续提交统一使用中文，格式：

```text
类型(范围): 中文简述

背景：为什么要改
改动：具体改了什么
验证：构建、手动测试或截图
Refs #123
```

类型使用：`feat`、`fix`、`refactor`、`docs`、`test`、`build`、`chore`、`perf`、`style`。

示例：

```text
fix(设置): 修复高 DPI 下备份复选框文字拥挤

背景：144% 缩放下焦点框紧贴文字。
改动：按文本宽度计算控件宽度，增加内边距。
验证：125%/150%/200% 截图回归，Release x64 构建通过。
Refs #12
```

要求：

- 一个提交只做一件事，不混格式化、功能和重构。
- 不提交 `build/bin`、`*.n4cfg`、日志和临时截图。
- 提交前至少运行：

```powershell
build\VisualStudio\build.bat Build x64 Release 1
locale\build.bat Build x64 Release 1
```

## 分支与 PR

- 功能分支：`feat/...`；修复分支：`fix/...`。
- PR 标题用中文，描述包含“背景 / 改动 / 验证 / 风险”。
- 不直接 push `main`；`upstream` 保持 fetch-only。
- 合并前通过 `Personal CI`（Release x64 + 简体中文资源）。
- 已有英文历史不改写；只对后续提交执行中文规范。

## 发布

- 版本标签使用 `v26.10r6392-personal.N`。
- Release Notes 用中文，列出个人功能变化和回归结果。
