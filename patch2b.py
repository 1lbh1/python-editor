import io, sys

P = 'editor.cpp'
src = io.open(P, encoding='utf-8').read()


def rep(old, new, tag):
    global src
    n = src.count(old)
    if n != 1:
        print('!! match=%d  %s' % (n, tag))
        sys.exit(1)
    src = src.replace(old, new)
    print('OK ' + tag)


old_run = r"""    if (g_filePath.empty() || g_modified) {
        if (!SaveFile(false)) {
            AppendOutput(L"\n[已取消：需要先保存文件才能运行]\n");
            return;
        }
    }
    if (g_filePath.empty()) return;"""

new_run = r"""    std::wstring runPath = g_filePath;
    if (g_modified || runPath.empty()) {
        SyncCurrentTab();
        if (!g_filePath.empty()) {
            // 有磁盘路径：静默存盘再跑，不打扰
            if (!SaveDoc(g_curDoc, false)) {
                AppendOutput(L"\n[已取消：保存失败，无法运行]\n");
                return;
            }
            runPath = g_filePath;
        } else {
            int r = MessageBoxW(g_hMain,
                L"这个文件还没保存到磁盘。\n\n"
                L"「是」：先另存为 .py 再运行\n"
                L"「否」：不保存，用临时文件运行（改动不会留在本地）",
                L"运行前保存", MB_YESNOCANCEL | MB_ICONQUESTION);
            if (r == IDCANCEL) { AppendOutput(L"\n[已取消运行]\n"); return; }
            if (r == IDYES) {
                if (!SaveDoc(g_curDoc, true)) { AppendOutput(L"\n[已取消：保存失败]\n"); return; }
                runPath = g_filePath;
            } else {
                wchar_t lad[MAX_PATH * 2] = L"";
                GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
                std::wstring dir = std::wstring(lad) + L"\\PyEditor\\temp";
                SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
                std::wstring nm = (g_curDoc >= 0 && g_curDoc < (int)g_docs.size())
                                ? g_docs[g_curDoc].name : std::wstring(L"未命名.py");
                if (nm.size() < 4 || _wcsicmp(nm.c_str() + nm.size() - 3, L".py") != 0) nm += L".py";
                runPath = dir + L"\\" + nm;
                std::string utf8 = WideToUtf8(GetEditText());
                if (!WriteWholeFile(runPath, utf8)) {
                    AppendOutput(L"\n[临时文件写入失败，无法运行]\n");
                    return;
                }
                AppendOutput(L"[内容没保存，已写到临时文件：\n" + runPath + L"\n]\n");
            }
        }
    }
    if (runPath.empty()) return;"""
rep(old_run, new_run, 'run-save')

rep(r"""    swprintf_s(head, L">>> 运行 %s\n", PathFindFileNameW(g_filePath.c_str()));""",
    r"""    swprintf_s(head, L">>> 运行 %s\n", PathFindFileNameW(runPath.c_str()));""",
    'run-head')

rep(r"""    std::wstring cmd = L"\"" + g_pythonPath + L"\" \"" + g_filePath + L"\"";
    std::wstring workDir = g_filePath;""",
    r"""    std::wstring cmd = L"\"" + g_pythonPath + L"\" \"" + runPath + L"\"";
    std::wstring workDir = runPath;""",
    'run-cmd')

old_enc = r"""            if (nh->code == EN_CHANGE && !g_loading) {
                if (!g_modified) {
                    g_modified = true;
                    UpdateStatus();
                }
                SetTimer(hWnd, IDT_HIGHLIGHT, 350, NULL);
            }"""

new_enc = r"""            if (nh->code == EN_CHANGE && !g_loading) {
                if (!g_modified) {
                    g_modified = true;
                    UpdateStatus();
                }
                if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size())
                    g_docs[g_curDoc].modified = true;
                TabInvalidate();
                // 边输入边高亮：能立刻刷就立刻刷，刷不动就交给 90ms 的定时器
                static DWORD lastHl = 0;
                DWORD nowTick = GetTickCount();
                if (nowTick - lastHl > 90) {
                    lastHl = nowTick;
                    Highlight();
                } else {
                    SetTimer(hWnd, IDT_HIGHLIGHT, 90, NULL);
                }
            }"""
rep(old_enc, new_enc, 'enchange')

old_hl = r"""    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollSave);
    SendMessageW(g_hEdit, WM_SETREDRAW, TRUE, 0);"""

new_hl = r"""    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollSave);
    // 把“接下来输入的字”的默认格式压回基础色，避免粘贴/键入继承上一处的颜色
    {
        CHARRANGE cur = selSave;
        cur.cpMin = cur.cpMax;
        SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cur);
        CHARFORMAT2W base;
        ZeroMemory(&base, sizeof(base));
        base.cbSize = sizeof(base);
        base.dwMask = CFM_COLOR;
        base.crTextColor = C_TEXT;
        SendMessageW(g_hEdit, EM_SETCHARFORMAT, SCF_SELECTION | SCF_DEFAULT, (LPARAM)&base);
        SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    }
    SendMessageW(g_hEdit, WM_SETREDRAW, TRUE, 0);"""
rep(old_hl, new_hl, 'hl-default')

io.open(P, 'w', encoding='utf-8').write(src)
print('patch-2b done')
