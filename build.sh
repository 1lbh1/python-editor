#!/usr/bin/env bash
# 一键构建（在 Linux / WSL 上用 mingw-w64 交叉编译出 Windows 程序）
# 依赖：x86_64-w64-mingw32-g++、x86_64-w64-mingw32-windres
#   Ubuntu: sudo apt install mingw-w64
set -e
cd "$(dirname "$0")"

# 图标是二进制，GitHub 上放的是 base64 副本；没解出来就先解出来
for n in app pyfile gear trash; do
  if [ ! -f "assets/$n.ico" ] && [ -f "assets/$n.ico.b64" ]; then
    base64 -d "assets/$n.ico.b64" > "assets/$n.ico"
  fi
done

RC="x86_64-w64-mingw32-windres --codepage=65001 -I . -I src -I assets -I dist"
CXX="x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -municode -static -static-libgcc -static-libstdc++ -I src"
CC="x86_64-w64-mingw32-gcc -O2 -I src"

rm -rf dist && mkdir -p dist

echo "[1/6] 编译公共压缩库（miniz：日志归档 + 安装包解压）"
$CC -c src/miniz.c      -o dist/miniz.o
$CC -c src/miniz_tdef.c -o dist/miniz_tdef.o
$CC -c src/miniz_tinfl.c -o dist/miniz_tinfl.o
$CC -c src/miniz_zip.c  -o dist/miniz_zip.o

echo "[2/6] 编译自带核心 DLL"
x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -shared -static -static-libgcc -static-libstdc++ \
  -I src src/core.cpp -o dist/pyedit_core.dll -Wl,--out-implib,dist/libpyedit_core.a

echo "[3/6] 编译独立卸载程序（垃圾桶图标）"
$RC -i src/uninst.rc -o dist/uninst_res.o
$CXX -mwindows src/setup.cpp dist/uninst_res.o \
  dist/miniz.o dist/miniz_tdef.o dist/miniz_tinfl.o dist/miniz_zip.o \
  -o dist/Uninstall.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lole32 -luuid -lshell32 -ladvapi32 \
  -lgdi32 -luser32 -lurlmon -lversion

echo "[4/6] 编译主程序 / 组件 / 启动引导"
$RC -i src/editor.rc   -o dist/editor_res.o
$RC -i src/settings.rc -o dist/settings_res.o
$RC -i src/libmgr.rc   -o dist/libmgr_res.o
$RC -i src/launcher.rc -o dist/launcher_res.o

$CXX -mwindows src/editor.cpp dist/editor_res.o \
  dist/miniz.o dist/miniz_tdef.o dist/miniz_tinfl.o dist/miniz_zip.o \
  -o dist/PyEditor.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lole32 -luuid -lshell32 -ladvapi32 \
  -lgdi32 -luser32 -lurlmon -lversion -liphlpapi -lws2_32

$CXX -mwindows src/settings.cpp dist/settings_res.o -o dist/PySettings.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lshell32 -ladvapi32 -lgdi32 -luser32

$CXX -mwindows src/libmgr.cpp dist/libmgr_res.o -o dist/PyLibMgr.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lshell32 -ladvapi32 -lgdi32 -luser32 -lurlmon -lole32 -lwinhttp

$CXX -mwindows src/launcher.cpp dist/launcher_res.o -o dist/PyEditLaunch.exe \
  -lshlwapi -luser32 -lshell32 -ladvapi32

echo "[5/6] 编译安装包（需要 runtime.zip）"
if [ -f runtime.zip ]; then
  cp runtime.zip dist/runtime.zip
  ( cd dist && x86_64-w64-mingw32-windres --codepage=65001 -I ../src -I ../assets -I . \
      -i ../src/setup.rc -o setup_res.o )
  $CXX -mwindows src/setup.cpp dist/setup_res.o \
    dist/miniz.o dist/miniz_tdef.o dist/miniz_tinfl.o dist/miniz_zip.o \
    -o dist/Setup.exe \
    -lcomctl32 -lshlwapi -lcomdlg32 -lole32 -luuid -lshell32 -ladvapi32 \
    -lgdi32 -luser32 -lurlmon -lversion
  rm -f dist/runtime.zip dist/setup_res.o
else
  echo "  跳过：没有 runtime.zip（安装包需要把 Python 运行时一起打进去）"
fi

echo "[6/6] 完成"
ls -l dist