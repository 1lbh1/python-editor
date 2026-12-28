import io, re, sys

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


def drop_func(name, new_code, tag):
    global src
    pat = re.compile(r'static (?:bool|void|int) ' + name + r'\([^)]*\) \{.*?\n\}\n', re.S)
    m = pat.search(src)
    if not m:
        print('!! func not found ' + name)
        sys.exit(1)
    src = src[:m.start()] + new_code + src[m.end():]
    print('OK ' + tag)


old_load = """    g_filePath = path;
    SetEditText(conv);
    SendMessageW(g_hEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
    g_modified = false;
    Highlight();
    UpdateStatus();
    return true;
}"""
new_load = """    SyncCurrentTab();
    bool reuse = (g_curDoc >= 0 && g_curDoc < (int)g_docs.size() &&
                  g_docs[g_curDoc].path.empty() && !g_docs[g_curDoc].modified &&
                  g_docs[g_curDoc].text.empty());
    if (reuse) {
        g_docs[g_curDoc].path = path;
        g_docs[g_curDoc].name = PathFindFileNameW(path.c_str());
        g_docs[g_curDoc].text = conv;
        g_docs[g_curDoc].modified = false;
        g_docs[g_curDoc].selStart = 0;
        g_docs[g_curDoc].selEnd = 0;
        PushDocToEditor(g_curDoc);
    } else {
        AddDoc(path, conv, false);
    }
    TabInvalidate();
    return true;
}"""
rep(old_load, new_load, 'load')

new_saveto = """static bool SaveToPath(const std::wstring& path) {
    if (g_curDoc < 0) return false;
    SyncCurrentTab();
    g_docs[g_curDoc].path = path;
    g_docs[g_curDoc].name = PathFindFileNameW(path.c_str());
    return SaveDoc(g_curDoc, false);
}
"""
drop_func('SaveToPath', new_saveto, 'savepath')

new_savefile = """static bool SaveFile(bool saveAs) {
    if (g_curDoc < 0) return false;
    return SaveDoc(g_curDoc, saveAs);
}
"""
drop_func('SaveFile', new_savefile, 'savefile')

new_confirm = """static bool ConfirmDiscard() {
    SyncCurrentTab();
    for (int i = 0; i < (int)g_docs.size(); i++) {
        if (!g_docs[i].modified) continue;
        wchar_t msg[500];
        swprintf_s(msg, L"\\u201c%s\\u201d 还有没保存的修改，要保存吗？", g_docs[i].name.c_str());
        int r = MessageBoxW(g_hMain, msg, L"提示", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDCANCEL) return false;
        if (r == IDYES) {
            if (!SaveDoc(i, false)) return false;
        } else {
            g_docs[i].modified = false;
            if (i == g_curDoc) g_modified = false;
        }
    }
    return true;
}
"""
drop_func('ConfirmDiscard', new_confirm, 'confirm')

new_newfile = """static void NewFile() {
    AddDoc(std::wstring(), std::wstring(), false);
    SetFocus(g_hEdit);
}
"""
drop_func('NewFile', new_newfile, 'newfile')

old_open = """static void OpenFileDlg() {
    if (!ConfirmDiscard()) return;
"""
new_open = """static void OpenFileDlg() {
"""
rep(old_open, new_open, 'opendlg')

io.open(P, 'w', encoding='utf-8').write(src)
print('patch-2a done')
