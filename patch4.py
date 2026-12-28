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


rep('#define WM_APP_TAB     (WM_APP + 12)',
    '#define WM_APP_TAB     (WM_APP + 12)\n#define WM_APP_HILITE  (WM_APP + 13)', 'def-hl')

rep("""static void TabInvalidate() { if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE); }""",
    """static void TabInvalidate() { if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE); }

static bool g_hlPending = false;""", 'pending-var')

old = """    // 边输入边高亮：能刷就立刻刷，刷太频繁就交给 90ms 定时器
    static DWORD lastHl = 0;
    DWORD nowTick = GetTickCount();
    if (nowTick - lastHl > 90) {
        lastHl = nowTick;
        Highlight();
    } else {
        SetTimer(g_hMain, IDT_HIGHLIGHT, 90, NULL);
    }
}"""
new = """    // 高亮必须等 RichEdit 把这次输入处理完再做，否则 EM_SETCHARFORMAT 会被吞掉
    Log(L"[hl] changed -> post");
    if (!g_hlPending) {
        g_hlPending = true;
        PostMessageW(g_hMain, WM_APP_HILITE, 0, 0);
    }
}"""
rep(old, new, 'onchange')

rep("""    case WM_APP_TAB: {""",
    """    case WM_APP_HILITE: {
        g_hlPending = false;
        Log(L"[hl] do hilite");
        Highlight();
        UpdateStatus();
        if (g_hGutter) InvalidateRect(g_hGutter, NULL, TRUE);
        return 0;
    }

    case WM_APP_TAB: {""", 'msg-hl')

io.open(P, 'w', encoding='utf-8').write(src)
print('patch-4 done')
