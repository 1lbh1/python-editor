# 库

放的是给 Python 编辑器「库管理」用的第三方 wheel，省得每次都从 PyPI 慢慢下。

- `index.json`：清单（也是仓库根目录 `libs.json` 的原文），程序按它判断本机缺什么
- `wheels/`：体积不大、跟架构无关的 wheel（`py3-none-any`），32 位和 64 位 Python 都能装
- 大数据量/带二进制扩展的库（numpy、opencv 之类）不在这里存，清单里只写名字，程序会用 pip 装

加库的办法：把 `.whl` 丢进 `wheels/`，然后在 `index.json` 里加一条：

```json
{"name":"包名","ver":"版本","file":"库/wheels/文件名.whl","size":字节数,"sha256":"...","kind":"any"}
```
