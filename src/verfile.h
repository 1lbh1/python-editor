/* verfile.h —— 版本文件（version.json）
 *
 * 内容就是一段版本号，但不让外面一眼看懂、也不方便手改：
 * 明文 JSON → 异或打乱 → Base64，落盘成 version.json。
 * 主程序和安装程序共用这一份规则，谁写谁读都对得上。
 */
#ifndef VERFILE_H
#define VERFILE_H

#include <string>

static inline std::string VerXor(const std::string& s) {
    static const unsigned char k[9] = { 0x9B, 0x2E, 0x57, 0xC4, 0x11, 0xE8, 0x3D, 0x76, 0xA2 };
    std::string o = s;
    for (size_t i = 0; i < o.size(); i++)
        o[i] = (char)((unsigned char)o[i] ^ k[i % 9]);
    return o;
}

static inline std::string VerB64Enc(const std::string& in) {
    static const char* tab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, bits = -6;
    for (size_t i = 0; i < in.size(); i++) {
        val = (val << 8) + (unsigned char)in[i];
        bits += 8;
        while (bits >= 0) {
            out.push_back(tab[(val >> bits) & 0x3F]);
            bits -= 6;
        }
    }
    if (bits > -6) out.push_back(tab[((val << 8) >> (bits + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

static inline bool VerB64Dec(const std::string& in, std::string& out) {
    auto v = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    out.clear();
    int val = 0, bits = -8;
    for (size_t i = 0; i < in.size(); i++) {
        if (in[i] == '=' || in[i] == '\r' || in[i] == '\n' || in[i] == ' ') continue;
        int d = v(in[i]);
        if (d < 0) return false;
        val = (val << 6) + d;
        bits += 6;
        if (bits >= 0) {
            out.push_back((char)((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return !out.empty();
}

// 版本号 → 要落盘的内容（一行 Base64，末尾带换行）
static inline std::string VerMakeBlob(const std::string& ver) {
    std::string json = "{\"app\":\"PyEdit\",\"ver\":\"" + ver + "\"}";
    return VerB64Enc(VerXor(json)) + "\n";
}

// 落盘内容 → 版本号（解析失败返回空串）
static inline std::string VerParseBlob(const std::string& raw) {
    std::string bin;
    if (!VerB64Dec(raw, bin)) return std::string();
    std::string json = VerXor(bin);
    const std::string key = "\"ver\":\"";
    size_t p = json.find(key);
    if (p == std::string::npos) return std::string();
    p += key.size();
    size_t e = json.find('"', p);
    if (e == std::string::npos) return std::string();
    return json.substr(p, e - p);
}

#endif