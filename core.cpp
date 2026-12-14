// pyedit_core.dll —— 编辑器自带的核心动态库
// 只做一件事：报出自己的版本标签。主程序启动时会加载它、比对版本，
// 对不上 / 加载不了 / 文件被删，都算“文件校验未通过”，直接退出不启动。
#include <windows.h>
#include "version.h"

#define S2(x) #x
#define S1(x) S2(x)
#if VER_REV > 0
#define CORE_TAG S1(VER_MAJOR) "." S1(VER_MINOR) "." S1(VER_PATCH) "." S1(VER_REV)
#else
#define CORE_TAG S1(VER_MAJOR) "." S1(VER_MINOR) "." S1(VER_PATCH)
#endif

extern "C" __declspec(dllexport) const char* PyEditCoreTag(void) { return CORE_TAG; }
extern "C" __declspec(dllexport) int PyEditCoreAbi(void) { return 4; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    (void)h; (void)reason;
    return TRUE;
}