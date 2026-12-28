# Python 编辑器 · 手机版

桌面版（C++/Win32）的 Android 版本：同一套深色配色，底部三个页签（首页 / 编辑 / 设置），**Python 3.11 解释器随安装包自带**，手机上不用另外装 Python。

## 功能

- 首页：新建项目、项目列表（行数、修改时间），点开进编辑页，长按删除
- 编辑页：写代码、保存、运行；运行时下方弹出输出面板，`print` 结果和报错（含行号）都在里面
- 设置页：深色 / 浅色主题、代码字号 11–26sp、分享当前项目、反馈、检查更新
- 项目存在应用私有目录 `files/projects`，不会随缓存清理掉；要拿出来用「分享」

## 构建

需要 JDK 17、Android SDK（platform 33、build-tools 33.0.2）、Gradle 8.4。

```bash
echo "sdk.dir=/path/to/android-sdk" > local.properties
gradle assembleRelease
# 产物：app/build/outputs/apk/release/app-release.apk
```

`app/build.gradle` 里指定了 `abiFilters 'arm64-v8a'`：现在手机基本都是 arm64，只打一种能让包小一半。要发 x86 模拟器就把这行删掉。

## 已知限制

- 手机上没有输入通道，`input()` 会直接报错并提示改成固定值
- 只带标准库，第三方包需要在 `app/build.gradle` 的 `chaquopy { defaultConfig { pip { ... } } }` 里声明后重新打包
- 代码高亮暂未做（输入时上色容易卡输入法）

## 目录

```
app/src/main/java/com/pyedit/mobile/   界面与文件管理（全部代码绘制，没有 XML 布局）
app/src/main/python/runner.py          执行用户代码、抓 stdout / 异常
```
