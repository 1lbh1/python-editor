// 更新信息的两种存法：明文 JSON，或者「两段 base64 拼起来、顺序还不一样」的加密版。
// 目的只是让随手改云端 txt 的人改不动（改完客户端解析不出来就跳过），
// 真正的可信来源仍然是 HTTPS + 版本号比对 + 安装包本地校验。
#pragma once
#include <string>

namespace updjson {

inline int B64Val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

inline std::string B64Decode(const std::string& in) {
    std::string out;
    int buf = 0, bits = 0;
    for (size_t i = 0; i < in.size(); i++) {
        int v = B64Val(in[i]);
        if (v < 0) continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)((buf >> bits) & 0xFF);
        }
    }
    return out;
}

// 掩码：每个字节按位置做一次异或，密钥固定（只是混淆，不是密码学）
inline std::string Unmask(const std::string& s) {
    const unsigned char k = 0x5B;
    std::string o = s;
    for (size_t i = 0; i < o.size(); i++)
        o[i] = (char)((unsigned char)o[i] ^ (k + (unsigned char)(i * 31)));
    return o;
}

inline bool LooksJson(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\r' || s[i] == '\n' || s[i] == '\t')) i++;
    return i < s.size() && s[i] == '{';
}

// 把任意一份 update*.json 的正文还原成明文 JSON；认不出来就返回空串
inline std::string Normalize(const std::string& raw) {
    if (LooksJson(raw)) return raw;
    size_t p = raw.find('|');
    if (p == std::string::npos) return std::string();
    std::string a = B64Decode(raw.substr(0, p));
    std::string b = B64Decode(raw.substr(p + 1));
    if (LooksJson(a)) return a;
    if (LooksJson(b)) return b;
    std::string ua = Unmask(a), ub = Unmask(b);
    if (LooksJson(ua)) return ua;
    if (LooksJson(ub)) return ub;
    return std::string();
}

}  // namespace updjson