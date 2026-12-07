#!/usr/bin/env bash
# 一键构建（在 Linux / WSL 上用 mingw-w64 交叉编译出 Windows 程序）
# 依赖：x86_64-w64-mingw32-g++、x86_64-w64-mingw32-windres
#   Ubuntu: sudo apt install mingw-w64
set -e
cd "$(dirname "$0")"

# 图标是二进制，GitHub 上放的是 base64 副本；没解出来就先解出来
for n in app pyfile gear; do
  if [ ! -f "assets/$n.ico" ] && [ -f "assets/$n.ico.b64" ]; then
    base64 -d "assets/$n.ico.b64" > "assets/$n.ico"
  fi
done

RC="x86_64-w64-mingw32-windres --codepage=65001 -I . -I src -I assets"
CXX="x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -municode -static -static-libgcc -static-libstdc++ -I src"

rm -rf dist && mkdir -p dist

echo "[1/4] 编译资源"
$RC -i src/editor.rc   -o dist/editor_res.o
$RC -i src/settings.rc -o dist/settings_res.o
$RC -i src/libmgr.rc   -o dist/libmgr_res.o
$RC -i src/launcher.rc -o dist/launcher_res.o

echo "[2/4] 编译主程序"
$CXX -mwindows src/editor.cpp dist/editor_res.o -o dist/PyEditor.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lole32 -luuid -lshell32 -ladvapi32 \
  -lgdi32 -luser32 -lurlmon -lversion

echo "[3/4] 编译组件"
$CXX -mwindows src/settings.cpp dist/settings_res.o -o dist/PySettings.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lshell32 -ladvapi32 -lgdi32 -luser32

$CXX -mwindows src/libmgr.cpp dist/libmgr_res.o -o dist/PyLibMgr.exe \
  -lcomctl32 -lshlwapi -lcomdlg32 -lshell32 -ladvapi32 -lgdi32 -luser32 -lurlmon -lole32

$CXX -mwindows src/launcher.cpp dist/launcher_res.o -o dist/PyEditLaunch.exe \
  -lshlwapi -luser32 -lshell32

echo "[4/4] 编译安装包（需要 runtime.zip）"
if [ -f runtime.zip ]; then
  x86_64-w64-mingw32-gcc -O2 -c src/miniz.c      -o dist/miniz.o      -I src
  x86_64-w64-mingw32-gcc -O2 -c src/miniz_tdef.c -o dist/miniz_tdef.o -I src
  x86_64-w64-mingw32-gcc -O2 -c src/miniz_tinfl.c -o dist/miniz_tinfl.o -I src
  x86_64-w64-mingw32-gcc -O2 -c src/miniz_zip.c  -o dist/miniz_zip.o  -I src
  # 安装包会把 4 个 exe 和 Python 运行时一起塞进去，所以先放到 dist 再编资源
  cp runtime.zip dist/runtime.zip
  ( cd dist && x86_64-w64-mingw32-windres --codepage=65001 -I ../src -I ../assets \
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

ls -l dist/*.exe
