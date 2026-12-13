// integrity.h —— 文件完整性校验的「一个比特」
// 约定：校验不是主程序自己做的，交给 PyEditCheck.exe；它跑完只在共享内存里写 1 个字节：
//   1 = 全部文件对得上，可以启动
//   0 = 有文件不对（或者还没跑）
// 主程序启动只读这一个字节，读不到（程序被人为拿掉）就当 0 处理。
// 这样启动阶段不用自己算哈希，速度最快；校验逻辑坏了也只影响那一个程序。
#pragma once
#ifndef PYEDIT_INTEGRITY_H
#define PYEDIT_INTEGRITY_H

#include <windows.h>

namespace integrity {

// 会话级命名：同一台机器多用户不互相干扰
static const wchar_t* kMapName = L"Local\\PyEditIntegrityBit_v1";

// 主程序：建一份共享内存并清零，等 Check 来写
inline HANDLE CreateBit() {
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 16, kMapName);
    if (!h) return NULL;
    void* p = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, 16);
    if (p) {
        *(char*)p = 0;
        // 后面几字节留给「校验到第几个文件」，方便界面显示进度（可选）
        memset((char*)p + 1, 0, 15);
        UnmapViewOfFile(p);
    }
    return h;
}

// 只读：-1 表示这个比特压根不存在
inline int ReadBit() {
    HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, kMapName);
    if (!h) return -1;
    int v = -1;
    void* p = MapViewOfFile(h, FILE_MAP_READ, 0, 0, 16);
    if (p) { v = (*(char*)p == 1) ? 1 : 0; UnmapViewOfFile(p); }
    CloseHandle(h);
    return v;
}

// Check 用：写结果
inline void WriteBit(char v, int totalFiles = 0, int checked = 0) {
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 16, kMapName);
    if (!h) return;
    void* p = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, 16);
    if (p) {
        char* b = (char*)p;
        *b = v;
        *(short*)(b + 2) = (short)totalFiles;
        *(short*)(b + 4) = (short)checked;
        UnmapViewOfFile(p);
    }
    CloseHandle(h);
}

// 主程序：等 Check 写 1，最多等 ms 毫秒
inline bool WaitBit(int ms) {
    int waited = 0;
    while (waited < ms) {
        if (ReadBit() == 1) return true;
        Sleep(120);
        waited += 120;
    }
    return ReadBit() == 1;
}

}  // namespace integrity

#endif