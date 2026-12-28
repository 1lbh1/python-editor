// 库缓存（主程序和库管理组件共用）：pip 列表 + PyPI 可下载索引
// 目的：第一次在后台把数据抓好缓存住，之后打开库管理就是秒开
#ifndef LIBCACHE_H
#define LIBCACHE_H
#include <windows.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <urlmon.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cctype>

namespace libcache {

inline std::wstring AppDataDir() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring d = std::wstring(lad) + L"\\PyEditor";
    SHCreateDirectoryExW(NULL, d.c_str(), NULL);
    return d;
}

inline std::wstring CacheDir() {
    std::wstring d = AppDataDir() + L"\\libcache";
    SHCreateDirectoryExW(NULL, d.c_str(), NULL);
    return d;
}

inline std::wstring CachePath(const wchar_t* name) { return CacheDir() + L"\\" + name; }

// 原子写：先写 .tmp 再替换，避免另一个进程读到半截文件
inline bool WriteAll(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    bool ok = data.empty() || WriteFile(h, data.data(), (DWORD)data.size(), &wrote, NULL);
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(path.c_str());
        MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    return true;
}

inline bool ReadAll(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(h, NULL);
    if (sz > 64u * 1024 * 1024) { CloseHandle(h); return false; }
    out.assign((size_t)sz, '\0');
    DWORD rd = 0;
    if (sz) ReadFile(h, out.data(), sz, &rd, NULL);
    out.resize((size_t)rd);
    CloseHandle(h);
    return true;
}

inline std::wstring BytesToWide(const char* p, int n) {
    if (n <= 0) return std::wstring();
    int need = MultiByteToWideChar(CP_UTF8, 0, p, n, NULL, 0);
    if (need <= 0) return std::wstring();
    std::wstring w((size_t)need, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, p, n, &w[0], need);
    return w;
}

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (need <= 0) return std::string();
    std::string s((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], need, NULL, NULL);
    return s;
}

inline std::wstring TrimW(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\r' || s[a] == L'\n' || s[a] == L'\t')) a++;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\r' || s[b - 1] == L'\n' || s[b - 1] == L'\t')) b--;
    return s.substr(a, b - a);
}

// 跑一条命令，最多等 timeoutMs（默认 90 秒），返回合并后的 UTF-8 输出
inline bool RunCapture(const std::wstring& cmd, const std::wstring& cwd, std::string& out, int timeoutMs = 90000) {
    out.clear();
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) return false;
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hW;
    si.hStdError = hW;
    si.hStdInput = NULL;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring mutableCmd = cmd;
    BOOL ok = CreateProcessW(NULL, &mutableCmd[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW, NULL, cwd.empty() ? NULL : cwd.c_str(), &si, &pi);
    CloseHandle(hW);
    if (!ok) { CloseHandle(hR); return false; }

    char buf[8192];
    DWORD got = 0;
    DWORD t0 = GetTickCount();
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(hR, NULL, 0, NULL, &avail, NULL) && avail) {
            if (ReadFile(hR, buf, sizeof(buf), &got, NULL) && got > 0) out.append(buf, got);
            continue;
        }
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
            while (ReadFile(hR, buf, sizeof(buf), &got, NULL) && got > 0) out.append(buf, got);
            break;
        }
        if ((int)(GetTickCount() - t0) > timeoutMs) { TerminateProcess(pi.hProcess, 0); break; }
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hR);
    return true;
}

// ---------------- 已安装的库 ----------------
struct Installed { std::wstring name; std::wstring ver; };

inline bool ParsePipList(const std::string& raw, std::vector<Installed>& out) {
    out.clear();
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t nl = raw.find('\n', pos);
        std::wstring line = BytesToWide(raw.c_str() + pos, (int)((nl == std::string::npos ? raw.size() : nl) - pos));
        line = TrimW(line);
        if (!line.empty() && line[0] != L'-' && line.find(L"WARNING") == std::wstring::npos) {
            size_t eq = line.find(L"==");
            if (eq != std::wstring::npos) {
                Installed it;
                it.name = TrimW(line.substr(0, eq));
                it.ver  = TrimW(line.substr(eq + 2));
                if (!it.name.empty()) out.push_back(it);
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return !out.empty();
}

inline bool RefreshInstalled(const std::wstring& python, std::vector<Installed>& out) {
    if (python.empty()) return false;
    std::string raw;
    if (!RunCapture(L"\"" + python + L"\" -m pip list --format=freeze --disable-pip-version-check", L"", raw, 45000))
        return false;
    if (!ParsePipList(raw, out)) return false;
    std::string txt;
    for (size_t i = 0; i < out.size(); i++)
        txt += WideToUtf8(out[i].name) + "==" + WideToUtf8(out[i].ver) + "\n";
    WriteAll(CachePath(L"installed.txt"), txt);
    return true;
}

inline bool LoadInstalledCache(std::vector<Installed>& out) {
    out.clear();
    std::string raw;
    if (!ReadAll(CachePath(L"installed.txt"), raw)) return false;
    return ParsePipList(raw, out);
}

// ---------------- 可下载索引（PyPI simple） ----------------
inline const wchar_t* kDefaultIndex = L"https://pypi.org/simple/";

// 从 simple 页面的 HTML 里抽包名（href="/simple/<name>/"）
inline int ParseIndex(const std::string& html, std::vector<std::string>& out) {
    out.clear();
    size_t pos = 0;
    const std::string key = "/simple/";
    while ((pos = html.find(key, pos)) != std::string::npos) {
        pos += key.size();
        size_t end = html.find_first_of("\"'/", pos);
        if (end == std::string::npos || end <= pos) continue;
        size_t len = end - pos;
        if (len > 0 && len <= 100) {
            std::string name = html.substr(pos, len);
            bool ok = true;
            for (size_t i = 0; i < name.size(); i++) {
                char c = name[i];
                if (!(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.')) { ok = false; break; }
            }
            if (ok) out.push_back(name);
        }
        pos = end;
    }
    return (int)out.size();
}

inline bool SniffIndexStamp(std::wstring& stamp) {
    std::string raw;
    if (!ReadAll(CachePath(L"allpkgs.stamp"), raw)) return false;
    stamp = BytesToWide(raw.data(), (int)raw.size());
    return !stamp.empty();
}

// 下载索引并缓存；indexUrl 应带尾斜杠
inline bool RefreshIndex(const std::wstring& indexUrl, int& count, std::string& err) {
    count = 0;
    err.clear();
    std::wstring tmp = CachePath(L"index_dl.html");
    DeleteFileW(tmp.c_str());
    HRESULT hr = URLDownloadToFileW(NULL, indexUrl.c_str(), tmp.c_str(), 0, NULL);
    if (hr != S_OK) {
        err = std::string("下载失败（HRESULT=0x") + std::to_string((long)hr) + "）";
        DeleteFileW(tmp.c_str());
        return false;
    }
    std::string html;
    if (!ReadAll(tmp, html)) { err = "索引文件读不出来"; DeleteFileW(tmp.c_str()); return false; }
    std::vector<std::string> names;
    ParseIndex(html, names);
    DeleteFileW(tmp.c_str());
    if (names.empty()) { err = "索引里没解析出包名"; return false; }

    std::string txt;
    txt.reserve(names.size() * 24);
    for (size_t i = 0; i < names.size(); i++) { txt += names[i]; txt += "\n"; }
    WriteAll(CachePath(L"allpkgs.txt"), txt);

    SYSTEMTIME st;
    GetLocalTime(&st);
    char stamp[64];
    sprintf(stamp, "%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    WriteAll(CachePath(L"allpkgs.stamp"), std::string(stamp));
    count = (int)names.size();
    return true;
}

inline bool HasIndexCache() {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    return GetFileAttributesExW(CachePath(L"allpkgs.txt").c_str(), GetFileExInfoStandard, &fad) &&
           fad.nFileSizeLow > 1024;
}

// 只在需要时全量加载（约几十万个名字，用 string 存，省内存）
inline bool LoadIndex(std::vector<std::string>& out) {
    out.clear();
    std::string raw;
    if (!ReadAll(CachePath(L"allpkgs.txt"), raw)) return false;
    out.reserve(raw.size() / 20 + 16);
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t nl = raw.find('\n', pos);
        size_t end = (nl == std::string::npos) ? raw.size() : nl;
        if (end > pos) out.push_back(raw.substr(pos, end - pos));
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return !out.empty();
}

// 精选：索引还没下完时，先让用户能装到常用库
inline void Featured(std::vector<std::wstring>& out) {
    static const wchar_t* kList[] = {
        L"requests", L"urllib3", L"certifi", L"charset-normalizer", L"idna",
        L"numpy", L"pandas", L"scipy", L"matplotlib", L"seaborn", L"plotly",
        L"scikit-learn", L"statsmodels", L"sympy", L"networkx",
        L"flask", L"django", L"fastapi", L"uvicorn", L"starlette", L"pydantic",
        L"jinja2", L"werkzeug", L"gunicorn", L"tornado", L"aiohttp", L"httpx",
        L"beautifulsoup4", L"lxml", L"html5lib", L"selenium", L"playwright",
        L"scrapy", L"pyquery", L"parsel", L"fake-useragent",
        L"pillow", L"opencv-python", L"imageio", L"moviepy", L"pygame",
        L"pyqt5", L"pyqt6", L"pyside6", L"wxpython", L"kivy", L"tornado",
        L"openpyxl", L"xlrd", L"xlsxwriter", L"pandas-datareader",
        L"pyyaml", L"toml", L"configparser", L"python-dotenv", L"click", L"typer",
        L"rich", L"tqdm", L"colorama", L"tabulate", L"prettytable",
        L"pytest", L"nose2", L"mock", L"coverage", L"hypothesis", L"tox", L"black",
        L"flake8", L"pylint", L"mypy", L"ruff", L"isort", L"autopep8", L"pyinstaller",
        L"setuptools", L"wheel", L"pip", L"virtualenv", L"pipenv", L"poetry", L"twine",
        L"cryptography", L"pycryptodome", L"bcrypt", L"pyjwt", L"passlib", L"paramiko",
        L"sqlalchemy", L"pymysql", L"psycopg2-binary", L"redis", L"pymongo", L"peewee",
        L"alembic", L"mysql-connector-python", L"asyncpg", L"aiosqlite",
        L"torch", L"torchvision", L"tensorflow", L"keras", L"transformers",
        L"datasets", L"accelerate", L"onnxruntime", L"openai", L"anthropic",
        L"langchain", L"chromadb", L"faiss-cpu", L"sentence-transformers",
        L"gradio", L"streamlit", L"jupyter", L"notebook", L"ipython", L"nbformat",
        L"pygame-ce", L"arcade", L"pyglet", L"moderngl", L"panda3d",
        L"pyserial", L"pymodbus", L"paho-mqtt", L"python-can",
        L"pyperclip", L"keyboard", L"mouse", L"pyautogui", L"psutil", L"pywin32",
        L"comtypes", L"pyinstaller-hooks-contrib", L"wmi", L"watchdog",
        L"schedule", L"apscheduler", L"celery", L"redis-py-cluster",
        L"pytz", L"dateutil", L"python-dateutil", L"arrow", L"pendulum",
        L"regex", L"nltk", L"jieba", L"spacy", L"gensim", L"tiktoken",
        L"pyaudio", L"soundfile", L"librosa", L"pydub", L"mutagen",
        L"qrcode", L"reportlab", L"weasyprint", L"pdfplumber", L"pypdf", L"python-docx",
        L"python-pptx", L"markdown", L"docutils", L"pygments", L"mistune",
        L"websockets", L"socketio", L"python-socketio", L"grpcio", L"protobuf",
        L"loguru", L"structlog", L"colorlog", L"pydantic-settings",
        L"tenacity", L"retrying", L"backoff", L"ratelimit",
        L"cloudscraper", L"fake-useragent", L"user-agent", L"py-cpuinfo",
        L"tabulate", L"humanize", L"inflect", L"num2words",
        L"pyzbar", L"qrcode-terminal", L"zstandard", L"py7zr", L"rarfile",
        L"minio", L"boto3", L"google-api-python-client", L"azure-storage-blob",
        L"elasticsearch", L"kafka-python", L"pika", L"nats-py",
    };
    out.clear();
    int n = (int)(sizeof(kList) / sizeof(kList[0]));
    for (int i = 0; i < n; i++) {
        bool dup = false;
        for (size_t k = 0; k < out.size(); k++) if (out[k] == kList[i]) { dup = true; break; }
        if (!dup) out.push_back(kList[i]);
    }
}

// ---------------- 镜像地址（存在 libs.ini：默认一条 + 自定义若干） ----------------
struct IndexEntry { std::wstring url; bool isDefault; };

inline std::wstring LibsIniPath() { return AppDataDir() + L"\\libs.ini"; }

inline void LoadIndexes(std::vector<IndexEntry>& out) {
    out.clear();
    IndexEntry def;
    def.isDefault = true;
    def.url = kDefaultIndex;
    out.push_back(def);

    std::string raw;
    if (!ReadAll(LibsIniPath(), raw)) return;
    std::wstring w = BytesToWide(raw.data(), (int)raw.size());
    size_t pos = 0;
    while (pos < w.size()) {
        size_t nl = w.find(L'\n', pos);
        std::wstring line = TrimW(w.substr(pos, (nl == std::wstring::npos) ? std::wstring::npos : nl - pos));
        size_t eq = line.find(L'=');
        if (eq != std::wstring::npos) {
            std::wstring key = TrimW(line.substr(0, eq));
            std::wstring val = TrimW(line.substr(eq + 1));
            if (key == L"default" && !val.empty()) out[0].url = val;
            else if (key.size() > 7 && key.substr(0, 7) == L"custom." && !val.empty()) {
                IndexEntry e;
                e.isDefault = false;
                e.url = val;
                out.push_back(e);
            }
        }
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }
}

inline void SaveIndexes(const std::vector<IndexEntry>& list) {
    std::wstring s;
    if (!list.empty()) s = L"default=" + list[0].url + L"\r\n";
    int k = 1;
    for (size_t i = 1; i < list.size(); i++) {
        s += L"custom." + std::to_wstring(k++) + L"=" + list[i].url + L"\r\n";
    }
    WriteAll(LibsIniPath(), WideToUtf8(s));
}

inline std::wstring ActiveIndexUrl() {
    std::vector<IndexEntry> list;
    LoadIndexes(list);
    std::string raw;
    if (ReadAll(CachePath(L"active.txt"), raw)) {
        std::wstring w = TrimW(BytesToWide(raw.data(), (int)raw.size()));
        for (size_t i = 0; i < list.size(); i++)
            if (list[i].url == w && !w.empty()) return w;
    }
    return list.empty() ? std::wstring(kDefaultIndex) : list[0].url;
}

inline void SetActiveIndex(const std::wstring& url) {
    WriteAll(CachePath(L"active.txt"), WideToUtf8(url));
}

}  // namespace libcache
#endif
