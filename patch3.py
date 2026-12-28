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


# 1) 抽出“编辑框内容变了”的统一处理
rep("""static void TabInvalidate() { if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE); }""",
    """static void TabInvalidate() { if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE); }

static void OnEditorChanged() {
    if (g_loading) return;
    if (!g_modified) {
        g_modified = true;
        UpdateStatus();
    }
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size())
        g_docs[g_curDoc].modified = true;
    TabInvalidate();
    // 边输入边高亮：能刷就立刻刷，刷太频繁就交给 90ms 定时器
    static DWORD lastHl = 0;
    DWORD nowTick = GetTickCount();
    if (nowTick - lastHl > 90) {
        lastHl = nowTick;
        Highlight();
    } else {
        SetTimer(g_hMain, IDT_HIGHLIGHT, 90, NULL);
    }
}""", 'on-changed')

# 2) WM_COMMAND 真正接住 EN_CHANGE（RichEdit 走 WM_COMMAND，不走 WM_NOTIFY）
rep("""    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (code == BN_CLICKED || code == 0) HandleCommand(id);
        return 0;
    }""",
    """    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (code == EN_CHANGE && (HWND)lParam == g_hEdit) {
            OnEditorChanged();
            return 0;
        }
        if (code == BN_CLICKED || code == 0) HandleCommand(id);
        return 0;
    }""", 'wm-command')

# 3) WM_NOTIFY 里的旧分支改成同一函数，避免逻辑分叉
old_notify = """            if (nh->code == EN_CHANGE && !g_loading) {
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
new_notify = """            if (nh->code == EN_CHANGE && !g_loading) {
                OnEditorChanged();
            }"""
rep(old_notify, new_notify, 'notify')

io.open(P, 'w', encoding='utf-8').write(src)
print('patch-3 done')
