# Python 编辑器（PyEdit）

一个用 **C++17 + Win32 API 手写**的 Windows 轻量级 Python 编辑器。没有 Qt、没有 Electron、没有 WebView——界面全部自己画，单个 exe 几百 KB，双击就能用。

> 当前版本：**1.6.4**

## 功能

- 多标签编辑，标签栏末尾一个「＋」随手新建，关掉窗口再打开能接着上次的进度继续
- Python 语法高亮，括号/缩进自动处理，代码补全
- 直接运行脚本：内置解释器优先，跑系统的 Python 也行，输出实时显示
- 一键打包成 exe（PyInstaller），打包日志自动跟随
- 文件加密保存（密码用 Windows CryptoAPI 派生密钥，AES 加密）
- 深色/浅色主题、字体大小、强调色可调
- 库管理组件：看已装包、从 PyPI 装包
- 自带安装包，装完自动注册 `.py` 打开方式


## 关于公开范围

这个仓库放的是完整可编译的源码，但**有两样东西不在仓库里**：

1. 反馈上传用的写权限凭据
2. 反馈内容的加密密钥

这两样在构建时通过编译宏 `PYEDIT_FB_TOKEN_A` / `PYEDIT_FB_TOKEN_B` / `PYEDIT_FB_KEY_A` / `PYEDIT_FB_KEY_B` 注入，源码里对应位置是空字符串。所以：

- 从本仓库自行编译出来的程序，反馈功能会退回「写内容 → 打开 GitHub 提交页」的老流程，不会带着任何人的凭据往外写
- 官方发布的版本才带这两样，作用只是「把加密后的反馈文本追加到本仓库 `feedback` 分支的 `反馈.txt`」

除这两项之外，其余代码全部公开，没有任何隐藏逻辑。

## 目录结构

```
src/        C++ 源码
  editor.cpp      主程序（编辑器主体、自绘 UI、运行/打包、会话保存）
  setup.cpp       安装包（内嵌所有组件和 Python 运行时）
  settings.cpp    设置组件
  libmgr.cpp      库管理组件
  launcher.cpp    .py 打开方式的引导程序（按设置决定"编辑"还是"直接运行"）
  theme.h         配色与主题
  libcache.h      PyPI 索引缓存
  *.rc            资源脚本（图标、manifest、版本信息）
  miniz.*         压缩库（安装包解压用，公有领域/MIT）
assets/     图标
build.sh    构建脚本
```

## 构建

在 Linux / WSL 上用 mingw-w64 交叉编译：

```bash
sudo apt install mingw-w64     # 或者任意带 x86_64-w64-mingw32-g++ 的环境
chmod +x build.sh
./build.sh
```

产物在 `dist/`：`PyEditor.exe`、`PySettings.exe`、`PyLibMgr.exe`、`PyEditLaunch.exe`、`Setup.exe`。

编译安装包还需要仓库根目录放一个 `runtime.zip`（Python 3.11 embeddable 运行时，解压后约 21MB）。做法：

1. 下载 `python-3.11.x-embed-amd64.zip` 解压，把里面的文件整理成 `runtime/`；
2. `cd runtime && zip -r ../runtime.zip .`

没有 `runtime.zip` 时 `build.sh` 会跳过安装包，其它四个程序照常编译。

## 版本号

只改 `src/version.h` 里的三个数字，主程序、各组件、安装包、资源里的版本信息全部自动同步。

## 更新公告

公告内容不再写死在代码里：程序启动时去 Gitee 上拉一个 Markdown 文件直接显示，
以后加内容只要改那个文件，不用重新编译。

- 地址在 `src/editor.cpp` 顶部：`kAnnounceUrl`（填 Gitee 文件的 raw 地址）
- 也可以在 `%LOCALAPPDATA%\PyEditor\prefs.ini` 里加一行 `announceurl=...` 临时覆盖，改完不用编译
- 拉不到就用上次的缓存（`announce.md`），再没有就显示内置的一小段
- 仓库根目录的 `公告.md` 就是那份内容的模板，改完粘到 Gitee 上即可

## 已知限制

- 内置运行时是 Python 3.11 embeddable，没有 tkinter 和 pip（要用的话装个官方 Python，编辑器会自动找到它）
- 只支持 Windows，界面依赖 Win32 GDI 自绘

## 许可证

MIT，见 [LICENSE](LICENSE)。
