## 背景

说明为什么需要这次改动，关联的 issue/讨论。

## 改动

- [ ] 功能/修复内容
- [ ] 影响的共享文件与 `// Personal:` 钩子
- [ ] 资源/设置/Personal.ini 变化

## 验证

- [ ] `build\VisualStudio\build.bat Build x64 Release 1`
- [ ] `locale\build.bat Build x64 Release 1`
- [ ] 手动回归：标签页 / 设置 / WebDAV / 备份 / 主题 / 搜索
- [ ] 个人分支构建通过（Release x64 + 简体中文资源）
- [ ] 未修改上游 `main` / `upstream` 分支策略

## 风险

说明可能的回归点、需要重启的项、未覆盖的测试。
