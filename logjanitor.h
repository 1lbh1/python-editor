// logjanitor.h —— logs 目录的后台管家
// 规则（用户定的）：
//   1. 0 字节的日志文件：直接删掉，不问。
//   2. 有内容、而且当前没人占用的日志：压成 .gz 留档，原文件删掉。
//   3. 所有 .gz 加起来到 0.5GB 左右：一次性打成一个 .zip 归档，然后把 .gz 清掉。
// 全部在后台线程里慢慢做，主程序该怎么用还怎么用。
#pragma once
#ifndef PYEDIT_LOGJANITOR_H
#define PYEDIT_LOGJANITOR_H

#include <windows.h>
#include <string>
#include <vector>
#include "miniz.h"
#include "miniz_zip.h"

namespace logjanitor {

static const unsigned long long kGzArchiveLimit = 500ull * 1024ull * 1024ull;  // 0.5 GB

static inline std::string W2U8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (need <= 0) return std::string();
    std::string s;
    s.resize((size_t)need);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], need, NULL, NULL);
    return s;
}

static inline bool EndsWithNoCase(const std::wstring& s, const wchar_t* tail) {
    size_t n = wcslen(tail);
    if (s.size() < n) return false;
    return _wcsicmp(s.c_str() + (s.size() - n), tail) == 0;
}

// 独占方式打开：能打开说明没人占着它
static inline bool IsFreeFile(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, 0, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

static inline bool ReadWholeFile(const std::wstring& path, std::vector<unsigned char>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz; sz.QuadPart = 0;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (256ll << 20)) {
        CloseHandle(h);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    DWORD got = 0;
    BOOL ok = ReadFile(h, out.data(), (DWORD)out.size(), &got, NULL);
    CloseHandle(h);
    if (!ok) return false;
    out.resize(got);
    return got > 0;
}

static inline bool WriteAllTo(const std::wstring& path, const void* data, size_t len) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    const unsigned char* p = (const unsigned char*)data;
    size_t left = len;
    bool ok = true;
    while (left > 0) {
        DWORD chunk = (DWORD)((left > (1u << 24)) ? (1u << 24) : left);
        DWORD wrote = 0;
        if (!WriteFile(h, p, chunk, &wrote, NULL) || wrote != chunk) { ok = false; break; }
        p += chunk; left -= chunk;
    }
    CloseHandle(h);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

// 单个文件 → .gz（gzip 格式：10 字节头 + raw deflate + CRC32 + 原始大小）
static inline bool GzipOne(const std::wstring& src, const std::wstring& dst) {
    std::vector<unsigned char> raw;
    if (!ReadWholeFile(src, raw)) return false;

    size_t defLen = 0;
    void* def = tdefl_compress_mem_to_heap(raw.data(), raw.size(), &defLen, TDEFL_DEFAULT_MAX_PROBES);
    if (!def) return false;

    unsigned long crc = (unsigned long)mz_crc32(MZ_CRC32_INIT, raw.data(), raw.size());
    unsigned long isize = (unsigned long)(raw.size() & 0xffffffffu);

    bool ok = false;
    HANDLE h = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        unsigned char hdr[10] = { 0x1f, 0x8b, 0x08, 0x00, 0, 0, 0, 0, 0x02, 0xff };
        DWORD wrote = 0;
        unsigned char tail[8];
        tail[0] = (unsigned char)(crc & 0xff);        tail[1] = (unsigned char)((crc >> 8) & 0xff);
        tail[2] = (unsigned char)((crc >> 16) & 0xff); tail[3] = (unsigned char)((crc >> 24) & 0xff);
        tail[4] = (unsigned char)(isize & 0xff);      tail[5] = (unsigned char)((isize >> 8) & 0xff);
        tail[6] = (unsigned char)((isize >> 16) & 0xff); tail[7] = (unsigned char)((isize >> 24) & 0xff);
        ok = WriteFile(h, hdr, 10, &wrote, NULL) && wrote == 10;
        if (ok) {
            size_t left = defLen;
            const unsigned char* p = (const unsigned char*)def;
            while (ok && left > 0) {
                DWORD chunk = (DWORD)((left > (1u << 24)) ? (1u << 24) : left);
                if (!WriteFile(h, p, chunk, &wrote, NULL) || wrote != chunk) ok = false;
                p += chunk; left -= chunk;
            }
        }
        if (ok) ok = WriteFile(h, tail, 8, &wrote, NULL) && wrote == 8;
        CloseHandle(h);
    }
    mz_free(def);
    if (!ok) DeleteFileW(dst.c_str());
    return ok;
}

struct JanitorResult {
    int removedEmpty;
    int gzipped;
    int zipped;
    unsigned long long gzBytes;
};

// 扫一遍 logs 目录干三件事
static inline JanitorResult Run(const std::wstring& dir) {
    JanitorResult r; r.removedEmpty = 0; r.gzipped = 0; r.zipped = 0; r.gzBytes = 0;
    if (dir.empty()) return r;

    std::wstring pattern = dir + L"\\*";
    WIN32_FIND_DATAW fd;
    HANDLE fh = FindFirstFileW(pattern.c_str(), &fd);
    if (fh == INVALID_HANDLE_VALUE) return r;

    std::vector<std::wstring> gzFiles;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = fd.cFileName;
        std::wstring full = dir + L"\\" + name;
        if (EndsWithNoCase(name, L".zip")) continue;

        if (EndsWithNoCase(name, L".gz")) {
            gzFiles.push_back(full);
            r.gzBytes += ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
            continue;
        }
        if (fd.nFileSizeHigh == 0 && fd.nFileSizeLow == 0) {
            // 0 字节，先看是不是正被主程序开着（正开着就打不开，那就留着下次再说）
            if (IsFreeFile(full) && DeleteFileW(full.c_str())) r.removedEmpty++;
            continue;
        }
        if (!IsFreeFile(full)) continue;             // 正被占用，跳过
        std::wstring dst = full + L".gz";
        if (GzipOne(full, dst)) {
            DeleteFileW(full.c_str());
            gzFiles.push_back(dst);
            r.gzipped++;
        }
    } while (FindNextFileW(fh, &fd));
    FindClose(fh);

    if (gzFiles.empty()) return r;

    // 重新数一遍 .gz 真实大小
    unsigned long long total = 0;
    std::vector<std::wstring> live;
    for (size_t i = 0; i < gzFiles.size(); i++) {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (!GetFileAttributesExW(gzFiles[i].c_str(), GetFileExInfoStandard, &fa)) continue;
        total += ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        live.push_back(gzFiles[i]);
    }
    r.gzBytes = total;
    if (total < kGzArchiveLimit) return r;

    // 攒够 0.5GB，打成一个 zip 归档（就放在 logs 里，不另建子文件夹）
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t nm[128];
    swprintf_s(nm, L"PyEdit-logs-%04d%02d%02d-%02d%02d%02d.zip",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring zipPath = dir + L"\\" + nm;

    mz_zip_archive zip;
    ZeroMemory(&zip, sizeof(zip));
    std::string zipUtf8 = W2U8(zipPath);
    if (!mz_zip_writer_init_file(&zip, zipUtf8.c_str(), 0)) return r;

    std::vector<size_t> added;
    for (size_t i = 0; i < live.size(); i++) {
        std::vector<unsigned char> buf;
        if (!ReadWholeFile(live[i], buf)) continue;
        size_t k = live[i].find_last_of(L"\\/");
        std::wstring base = (k == std::wstring::npos) ? live[i] : live[i].substr(k + 1);
        std::string nmU8 = W2U8(base);
        if (mz_zip_writer_add_mem(&zip, nmU8.c_str(), buf.data(), buf.size(),
                                  MZ_NO_COMPRESSION) != MZ_TRUE)
            continue;
        added.push_back(i);
    }

    bool ok = mz_zip_writer_finalize_archive(&zip) == MZ_TRUE;
    mz_zip_writer_end(&zip);
    if (ok && !added.empty()) {
        for (size_t i = 0; i < added.size(); i++) DeleteFileW(live[added[i]].c_str());
        r.zipped = (int)added.size();
        r.gzBytes = 0;
    } else {
        DeleteFileW(zipPath.c_str());
    }
    return r;
}

// 把单个已关闭/没人占用的 .log 压成同名 .gz 并删除原文件（退出时同步调用）
static inline bool ArchiveOneLog(const std::wstring& path) {
    if (path.empty() || !EndsWithNoCase(path, L".log")) return false;
    DWORD attr = GetFileAttributesW(path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) return false;
    if (!IsFreeFile(path)) return false;
    std::wstring dst = path + L".gz";
    // 同名 .gz 已存在时换个带序号的名字，别互相覆盖
    int seq = 1;
    while (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) {
        dst = path + L"." + std::to_wstring(seq++) + L".gz";
        if (seq > 50) return false;
    }
    if (!GzipOne(path, dst)) return false;
    if (!DeleteFileW(path.c_str())) { DeleteFileW(dst.c_str()); return false; }
    return true;
}

// 后台线程：起手先让主程序跑一会儿（8 秒），然后做一次；之后每 10 分钟看一眼
static inline DWORD WINAPI ThreadProc(LPVOID param) {
    std::wstring dir;
    if (param) {
        dir = *(std::wstring*)param;
        delete (std::wstring*)param;
    }
    Sleep(8u * 1000u);
    for (;;) {
        Run(dir);
        Sleep(10u * 60u * 1000u);
    }
    return 0;
}

static inline void Start(const std::wstring& dir) {
    if (dir.empty()) return;
    std::wstring* p = new std::wstring(dir);
    HANDLE h = CreateThread(NULL, 0, ThreadProc, p, 0, NULL);
    if (h) CloseHandle(h); else delete p;
}

}  // namespace logjanitor

#endif