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


rep('#define IDM_CLOSETAB   3019',
    '#define IDM_CLOSETAB   3019\n#define IDM_NEXTAB     3020', 'idm-next')

# 布局
rep("""    int toolbarH = S(52);
    int statusH = S(28);""",
    """    int toolbarH = S(52);
    int tabsH = S(38);
    int statusH = S(28);""", 'layout-a')

rep("""    int editTop = toolbarH;""",
    """    if (g_hTabs) MoveWindow(g_hTabs, 0, toolbarH, W, tabsH, TRUE);
    int editTop = toolbarH + tabsH;""", 'layout-b')

# 创建标签栏
rep("""    g_hGutter = CreateWindowExW(0, L"PyGutter", L"", WS_CHILD | WS_VISIBLE,
                                0, 0, 10, 10, hWnd, (HMENU)ID_GUTTER, g_hInst, NULL);""",
    """    g_hTabs = CreateWindowExW(0, L"PyTabs", L"", WS_CHILD | WS_VISIBLE,
                              0, 0, 10, 10, hWnd, (HMENU)ID_TABS, g_hInst, NULL);

    g_hGutter = CreateWindowExW(0, L"PyGutter", L"", WS_CHILD | WS_VISIBLE,
                                0, 0, 10, 10, hWnd, (HMENU)ID_GUTTER, g_hInst, NULL);""", 'create-tabs')

# 标签消息
rep("""    case WM_APP_OUTPUT: {""",
    """    case WM_APP_TAB: {
        if (wParam == 1) SwitchToDoc((int)lParam);
        else if (wParam == 2) CloseDoc((int)lParam);
        return 0;
    }

    case WM_APP_OUTPUT: {""", 'wnd-tab')

# 拖放
rep("""        if (DragQueryFileW(drop, 0, path, MAX_PATH)) {
            if (ConfirmDiscard()) LoadFileFromPath(path);
        }""",
    """        if (DragQueryFileW(drop, 0, path, MAX_PATH)) {
            LoadFileFromPath(path);
        }""", 'drop')

# 命令
rep("""    case IDM_NEW: NewFile(); break;""",
    """    case IDM_NEW: NewFile(); break;
    case IDM_CLOSETAB: CloseDoc(g_curDoc); break;
    case IDM_NEXTAB:
        if (g_docs.size() > 1) SwitchToDoc((g_curDoc + 1) % (int)g_docs.size());
        break;""", 'cmd-tabs')

# 菜单
rep("""    AppendMenuW(hFile, MF_STRING, IDM_NEW, L"新建\\tCtrl+N");
    AppendMenuW(hFile, MF_STRING, IDM_OPEN, L"打开...\\tCtrl+O");
    AppendMenuW(hFile, MF_STRING, IDM_SAVE, L"保存\\tCtrl+S");""",
    """    AppendMenuW(hFile, MF_STRING, IDM_NEW, L"新建标签\\tCtrl+N");
    AppendMenuW(hFile, MF_STRING, IDM_OPEN, L"打开到新标签...\\tCtrl+O");
    AppendMenuW(hFile, MF_STRING, IDM_CLOSETAB, L"关闭当前标签\\tCtrl+W");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, IDM_SAVE, L"保存\\tCtrl+S");""", 'menu')

# 加速键
rep("""    ACCEL acc[12];""", """    ACCEL acc[14];""", 'acc-size')

rep("""    acc[n].fVirt = FVIRTKEY | FCONTROL | FSHIFT; acc[n].key = 'S'; acc[n].cmd = IDM_SAVEAS; n++;""",
    """    acc[n].fVirt = FVIRTKEY | FCONTROL | FSHIFT; acc[n].key = 'S'; acc[n].cmd = IDM_SAVEAS; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = 'W'; acc[n].cmd = IDM_CLOSETAB; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = VK_TAB; acc[n].cmd = IDM_NEXTAB; n++;""", 'acc-items')

# 标签小图标
rep("""    g_hIconSmall = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);""",
    """    g_hIconSmall = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    g_hTabIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   S(15), S(15), LR_DEFAULTCOLOR);""", 'tab-icon')

# 注册 PyTabs
rep("""    wc3.lpszClassName = L"PySplit";
    RegisterClassExW(&wc3);""",
    """    wc3.lpszClassName = L"PySplit";
    RegisterClassExW(&wc3);

    WNDCLASSEXW wc4;
    ZeroMemory(&wc4, sizeof(wc4));
    wc4.cbSize = sizeof(wc4);
    wc4.style = 0;
    wc4.lpfnWndProc = TabsProc;
    wc4.hInstance = hInstance;
    wc4.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc4.hbrBackground = NULL;
    wc4.lpszClassName = L"PyTabs";
    RegisterClassExW(&wc4);""", 'reg-tabs')

# 启动建第一个标签
rep("""    CreateControls(g_hMain);
    LayoutAll();""",
    """    CreateControls(g_hMain);
    AddDoc(std::wstring(), std::wstring(), false);
    LayoutAll();""", 'init-doc')

io.open(P, 'w', encoding='utf-8').write(src)
print('patch-2c done')
