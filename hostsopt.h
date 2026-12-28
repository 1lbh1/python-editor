/* hostsopt.h —— hosts 加速
 *
 * 启动时对每个域名的一组候选 IP 逐个 ping，谁的延迟最低就写谁的 IP 到
 * C:\Windows\System32\drivers\etc\hosts。写之前先把 hosts 备份一份，
 * 自己写的那一段用标记包起来，下次重写只替换这一段，不动别人写的东西。
 *
 * 需要管理员权限（主程序 manifest 已经是 requireAdministrator）。
 */
#ifndef HOSTSOPT_H
#define HOSTSOPT_H

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <string>
#include <vector>

struct HostCandidate {
    const wchar_t* domain;
    const wchar_t* ips[6];
};

// 候选 IP：GitHub 常用的几段，ping 不通的直接跳过
static const HostCandidate kHostCands[] = {
    { L"github.com",                    { L"140.82.112.3", L"140.82.113.4", L"140.82.114.4",
                                          L"20.205.243.166", L"20.27.177.113", NULL } },
    { L"raw.githubusercontent.com",     { L"185.199.108.133", L"185.199.109.133",
                                          L"185.199.110.133", L"185.199.111.133", NULL } },
    { L"codeload.github.com",           { L"140.82.112.9", L"140.82.113.9", L"140.82.114.9", NULL } },
    { L"objects.githubusercontent.com", { L"185.199.108.133", L"185.199.109.133",
                                          L"185.199.110.133", L"185.199.111.133", NULL } },
    { L"gitee.com",                     { L"180.76.198.77", L"180.76.199.13", NULL } },
};

static const wchar_t* kHostsBegin = L"# >>> PyEdit hosts（自动生成，删掉这段就会被重写）>>>";
static const wchar_t* kHostsEnd   = L"# <<< PyEdit hosts <<<";

// ping 一个 IP，返回平均延迟（毫秒），失败返回 -1
static int PingOnce(const wchar_t* ip, int tries) {
    IPAddr addr = 0;
    if (InetPtonW(AF_INET, ip, &addr) != 1) return -1;
    HANDLE h = IcmpCreateFile();
    if (h == INVALID_HANDLE_VALUE) return -1;
    char send[32];
    memset(send, 'p', sizeof(send));
    char reply[sizeof(ICMP_ECHO_REPLY) + 64];
    int best = -1;
    for (int i = 0; i < tries; i++) {
        DWORD n = IcmpSendEcho(h, addr, send, sizeof(send), NULL, reply, sizeof(reply), 1000);
        if (n > 0) {
            ICMP_ECHO_REPLY* r = (ICMP_ECHO_REPLY*)reply;
            if (r->Status == 0) {
                int ms = (int)r->RoundTripTime;
                if (best < 0 || ms < best) best = ms;
            }
        }
        Sleep(60);
    }
    IcmpCloseHandle(h);
    return best;
}

static bool ReadAllBytes(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(h, NULL);
    out.clear();
    if (sz > 0 && sz < 4 * 1024 * 1024) {
        out.resize(sz);
        DWORD got = 0;
        ReadFile(h, &out[0], sz, &got, NULL);
        out.resize(got);
    }
    CloseHandle(h);
    return true;
}

static bool WriteAllBytes(const std::wstring& path, const std::string& data) {
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(h, data.data(), (DWORD)data.size(), &w, NULL) != 0;
    CloseHandle(h);
    return ok;
}

// 把 hosts 里自己那段去掉，返回剩下的内容
static std::string StripOwnBlock(const std::string& src) {
    std::string out;
    size_t pos = 0;
    while (pos < src.size()) {
        size_t b = src.find("# >>> PyEdit hosts", pos);
        if (b == std::string::npos) { out.append(src.substr(pos)); break; }
        out.append(src.substr(pos, b - pos));
        size_t e = src.find("# <<< PyEdit hosts", b);
        if (e == std::string::npos) break;
        e = src.find('\n', e);
        pos = (e == std::string::npos) ? src.size() : e + 1;
    }
    return out;
}

// 主流程：ping 选优 → 重写 hosts 自己那段。返回写进去了几条
static int HostsOptimize()
{
    std::wstring hostsPath = L"C:\\Windows\\System32\\drivers\\etc\\hosts";

    std::string block;
    int count = 0;
    for (size_t i = 0; i < sizeof(kHostCands) / sizeof(kHostCands[0]); i++) {
        const HostCandidate& c = kHostCands[i];
        int bestMs = -1;
        const wchar_t* bestIp = NULL;
        for (int k = 0; k < 6 && c.ips[k]; k++) {
            int ms = PingOnce(c.ips[k], 3);
            if (ms < 0) continue;
            if (bestMs < 0 || ms < bestMs) { bestMs = ms; bestIp = c.ips[k]; }
        }
        if (!bestIp) continue;   // 一个都不通就不写，别把能用的解析弄坏
        char line[256];
        char ipA[64];
        WideCharToMultiByte(CP_ACP, 0, bestIp, -1, ipA, sizeof(ipA), NULL, NULL);
        char domA[256];
        WideCharToMultiByte(CP_ACP, 0, c.domain, -1, domA, sizeof(domA), NULL, NULL);
        sprintf_s(line, "%-16s %s\r\n", ipA, domA);
        block += line;
        count++;
    }

    std::string old;
    if (!ReadAllBytes(hostsPath, old)) return -1;   // 没权限/没文件
    std::string rest = StripOwnBlock(old);
    std::string out = rest;
    if (!out.empty() && out.back() != '\n') out += "\r\n";
    if (count > 0) {
        char buf[512];
        WideCharToMultiByte(CP_ACP, 0, kHostsBegin, -1, buf, sizeof(buf), NULL, NULL);
        out += buf;
        out += "\r\n";
        out += block;
        WideCharToMultiByte(CP_ACP, 0, kHostsEnd, -1, buf, sizeof(buf), NULL, NULL);
        out += buf;
        out += "\r\n";
    }
    if (out == old) return count;   // 一个字节都没变就别去写文件，省得反复动系统文件
    // 第一次改之前留个备份，出问题能自己手动还原
    std::wstring bak = hostsPath + L".pyedit.bak";
    if (GetFileAttributesW(bak.c_str()) == INVALID_FILE_ATTRIBUTES) WriteAllBytes(bak, old);
    if (!WriteAllBytes(hostsPath, out)) return -2;
    return count;
}

static DWORD WINAPI HostsThreadProc(LPVOID) {
    HostsOptimize();
    return 0;
}

// 常驻线程：先跑一次，之后每隔 30~50 分钟（随机）重新 ping 一遍，
// 只有最低延迟那个 IP 变了才会去改 hosts，平时基本不碰系统文件。
static DWORD WINAPI HostsLoopProc(LPVOID) {
    HostsOptimize();
    unsigned seed = GetTickCount();
    for (;;) {
        seed = seed * 1103515245u + 12345u;
        // 30 分钟 + 0~20 分钟随机
        DWORD waitMs = (30u * 60u * 1000u) + ((seed >> 16) % (20u * 60u * 1000u));
        Sleep(waitMs);
        HostsOptimize();
    }
    return 0;
}

#endif