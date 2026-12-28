package com.pyedit.mobile;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import com.chaquo.python.PyObject;
import com.chaquo.python.Python;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * 手机版主界面：底部三个页签（首页 / 编辑 / 设置），跟桌面版一套配色，
 * Python 解释器随包带进来，写代码、存文件、跑起来看日志都在手机上完成。
 */
public class MainActivity extends Activity {

    // 桌面版那套颜色，直接搬过来
    static final int C_BG = 0xFF18191E;
    static final int C_PANEL = 0xFF202229;
    static final int C_CARD = 0xFF2A2D38;
    static final int C_BORDER = 0xFF363A46;
    static final int C_TEXT = 0xFFD6DBE5;
    static final int C_DIM = 0xFF7C8496;
    static final int C_ACCENT = 0xFF3B82F6;
    static final int C_OK = 0xFF4ADE80;
    static final int C_ERR = 0xFFFF6E64;

    static final int L_BG = 0xFFF4F6F9;
    static final int L_PANEL = 0xFFFFFFFF;
    static final int L_CARD = 0xFFFFFFFF;
    static final int L_BORDER = 0xFFE2E6ED;
    static final int L_TEXT = 0xFF23262E;
    static final int L_DIM = 0xFF6B7280;

    static final String APP_VER = "1.2.0-beta0.02";
    static final String BUILD_TAG = "内测版";
    static final String DEFAULT_CHANNEL = "beta_internal";
    static final String FEEDBACK_URL = "https://github.com/1lbh1/python-editor/issues/new?title=feedback";
    // 手机版有自己的更新清单（带 versionCode、apk 直链、大小）
    static final String[] UPDATE_SRC = {
            "https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update-android.json",
            "https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update-android.json",
    };
    static final String[] UPDATE_SRC_BETA = {
            "https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update-android-beta.json",
            "https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update-android-beta.json",
            "https://raw.githubusercontent.com/1lbh1/python-editor/main/update-android-beta.json",
    };
    static final String[] UPDATE_SRC_INTERNAL = {
            "https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update-android-beta-internal.json",
            "https://raw.githubusercontent.com/1lbh1/python-editor/main/update-android-beta-internal.json",
    };
    // 密钥明文的 SHA-256（小写 hex），包里不存明文口令
    static final String KEY_PUBLIC_SHA256 = "48c49c4090deb780a3c276aa2f7b4426f0d3bab27d2ba0f86fc211f5a5dd9b0c";
    static final String KEY_INTERNAL_SHA256 = "80e7adfa8361a3a4997b26bfd3b6095131502394fdef33e2b58f5d48ff38ed57";
    static final long CHECK_GAP = 24L * 3600 * 1000;   // 启动自动查，24 小时最多一次

    SharedPreferences prefs;
    boolean dark = true;
    int codeSize = 15;

    FrameLayout content;
    LinearLayout navBar;
    View pageHome, pageEdit, pageSettings;
    int page = 0;

    LinearLayout projectsBox;
    EditText editor;
    TextView fileNameView, statusView, outputView;
    LinearLayout outputPanel;
    File projectDir;
    File currentFile;
    boolean dirty = false;
    // 切主题 / 改字号会把整套 View 重建，重建前先把代码和输出存这里，回来再填进去
    String pendingText = null;
    String pendingOut = null;
    boolean pendingOutShow = false;
    int pendingSel = 0;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        prefs = getSharedPreferences("pyedit", MODE_PRIVATE);
        dark = prefs.getBoolean("dark", true);
        codeSize = prefs.getInt("codesize", 15);
        projectDir = new File(getFilesDir(), "projects");
        if (!projectDir.exists()) projectDir.mkdirs();
        setContentView(buildRoot());
        autoCheckUpdate();
    }

    // ---------------- 颜色 / 尺寸小工具 ----------------
    int bg() { return dark ? C_BG : L_BG; }
    int panel() { return dark ? C_PANEL : L_PANEL; }
    int card() { return dark ? C_CARD : L_CARD; }
    int border() { return dark ? C_BORDER : L_BORDER; }
    int text() { return dark ? C_TEXT : L_TEXT; }
    int dim() { return dark ? C_DIM : L_DIM; }

    int dp(float v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    GradientDrawable round(int color, float radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(dp(radiusDp));
        return g;
    }

    GradientDrawable roundStroke(int fill, int stroke, float radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(dp(radiusDp));
        g.setStroke(dp(1), stroke);
        return g;
    }

    TextView tv(String s, float sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        t.setIncludeFontPadding(false);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    LinearLayout.LayoutParams lp(int w, int h) {
        return new LinearLayout.LayoutParams(w, h);
    }

    // ---------------- 根布局 ----------------
    View buildRoot() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(bg());

        content = new FrameLayout(this);
        root.addView(content, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        pageHome = buildHome();
        pageEdit = buildEditor();
        pageSettings = buildSettings();
        content.addView(pageHome);
        content.addView(pageEdit);
        content.addView(pageSettings);

        navBar = buildNav();
        root.addView(navBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(58)));

        showPage(page);
        return root;
    }

    LinearLayout buildNav() {
        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setBackgroundColor(panel());
        bar.setPadding(dp(6), 0, dp(6), 0);

        String[] names = {"首页", "编辑", "设置"};
        for (int i = 0; i < 3; i++) {
            final int idx = i;
            LinearLayout item = new LinearLayout(this);
            item.setOrientation(LinearLayout.VERTICAL);
            item.setGravity(Gravity.CENTER);
            item.setClickable(true);
            item.setBackgroundColor(Color.TRANSPARENT);

            View bar2 = new View(this);
            bar2.setBackgroundColor(idx == page ? C_ACCENT : Color.TRANSPARENT);
            LinearLayout.LayoutParams blp = lp(dp(28), dp(3));
            blp.bottomMargin = dp(6);
            item.addView(bar2, blp);

            TextView label = tv(names[i], 13, idx == page ? C_ACCENT : dim(), idx == page);
            label.setTag("nav" + i);
            item.addView(label);
            item.addView(new View(this), lp(1, dp(8)));

            item.setOnClickListener(v -> showPage(idx));
            bar.addView(item, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f));
        }
        return bar;
    }

    void showPage(int idx) {
        page = idx;
        pageHome.setVisibility(idx == 0 ? View.VISIBLE : View.GONE);
        pageEdit.setVisibility(idx == 1 ? View.VISIBLE : View.GONE);
        pageSettings.setVisibility(idx == 2 ? View.VISIBLE : View.GONE);
        // 重刷底部三颗的选中态
        if (navBar != null) {
            for (int i = 0; i < navBar.getChildCount(); i++) {
                LinearLayout item = (LinearLayout) navBar.getChildAt(i);
                View bar2 = item.getChildAt(0);
                TextView label = (TextView) item.getChildAt(1);
                boolean on = (i == idx);
                bar2.setBackgroundColor(on ? C_ACCENT : Color.TRANSPARENT);
                label.setTextColor(on ? C_ACCENT : dim());
                label.setTypeface(on ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
            }
        }
        if (idx == 0) refreshProjects();
    }

    // ---------------- 首页 ----------------
    View buildHome() {
        ScrollView sc = new ScrollView(this);
        sc.setFillViewport(true);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(18), dp(22), dp(18), dp(28));
        sc.addView(box);

        box.addView(tv("Python 编辑器", 26, text(), true));
        TextView sub = tv("手机版 " + APP_VER + buildTagSuffix() + " · 自带 Python，装完就能跑", 13, dim(), false);
        sub.setPadding(0, dp(6), 0, 0);
        box.addView(sub);

        // 新建项目卡
        LinearLayout newCard = new LinearLayout(this);
        newCard.setOrientation(LinearLayout.HORIZONTAL);
        newCard.setGravity(Gravity.CENTER_VERTICAL);
        newCard.setBackground(round(C_ACCENT, 14));
        newCard.setPadding(dp(18), dp(16), dp(18), dp(16));
        newCard.setClickable(true);
        TextView plus = tv("＋", 22, Color.WHITE, true);
        newCard.addView(plus);
        TextView nt = tv("新建 Python 项目", 16, Color.WHITE, true);
        nt.setPadding(dp(10), 0, 0, 0);
        newCard.addView(nt, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        newCard.setOnClickListener(v -> askNewProject());
        LinearLayout.LayoutParams nclp = lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        nclp.topMargin = dp(20);
        box.addView(newCard, nclp);

        TextView title = tv("我的项目", 13, dim(), true);
        title.setPadding(0, dp(24), 0, dp(10));
        box.addView(title);

        projectsBox = new LinearLayout(this);
        projectsBox.setOrientation(LinearLayout.VERTICAL);
        box.addView(projectsBox);

        TextView tip = tv("文件存在应用私有目录（files/projects），不会丢；想拿出来用编辑页右上角的「分享」。", 12, dim(), false);
        tip.setPadding(0, dp(20), 0, 0);
        tip.setLineSpacing(dp(4), 1f);
        box.addView(tip);
        return sc;
    }

    void refreshProjects() {
        if (projectsBox == null) return;
        projectsBox.removeAllViews();
        File[] files = projectDir.listFiles((d, n) -> n.endsWith(".py"));
        if (files == null || files.length == 0) {
            TextView empty = tv("还没有项目，点上面那张卡建一个。", 13, dim(), false);
            empty.setPadding(0, dp(4), 0, 0);
            projectsBox.addView(empty);
            return;
        }
        List<File> list = new ArrayList<>(Arrays.asList(files));
        list.sort((a, b) -> Long.compare(b.lastModified(), a.lastModified()));
        SimpleDateFormat fmt = new SimpleDateFormat("MM-dd HH:mm", Locale.getDefault());
        for (File f : list) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.VERTICAL);
            row.setBackground(roundStroke(card(), border(), 12));
            row.setPadding(dp(16), dp(13), dp(16), dp(13));
            row.setClickable(true);

            TextView name = tv(f.getName(), 15, text(), true);
            row.addView(name);

            int lines = countLines(f);
            TextView meta = tv(lines + " 行 · " + fmt.format(new Date(f.lastModified())), 12, dim(), false);
            meta.setPadding(0, dp(5), 0, 0);
            row.addView(meta);

            row.setOnClickListener(v -> openProject(f));
            row.setOnLongClickListener(v -> { confirmDelete(f); return true; });
            LinearLayout.LayoutParams rlp = lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rlp.bottomMargin = dp(10);
            projectsBox.addView(row, rlp);
        }
    }

    int countLines(File f) {
        try {
            String s = readFile(f);
            int n = 1;
            for (int i = 0; i < s.length(); i++) if (s.charAt(i) == '\n') n++;
            return n;
        } catch (Exception e) {
            return 0;
        }
    }

    void askNewProject() {
        EditText input = new EditText(this);
        input.setHint("例如 hello.py");
        input.setTextColor(text());
        input.setHintTextColor(dim());
        input.setTextSize(16);
        input.setSingleLine(true);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        LinearLayout wrap = new LinearLayout(this);
        wrap.setPadding(dp(18), dp(6), dp(18), 0);
        wrap.addView(input, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        new AlertDialog.Builder(this)
                .setTitle("新建项目")
                .setView(wrap)
                .setPositiveButton("创建", (d, w) -> {
                    String n = input.getText().toString().trim();
                    if (n.isEmpty()) n = "未命名";
                    if (!n.endsWith(".py")) n = n + ".py";
                    File f = new File(projectDir, n);
                    if (f.exists()) {
                        Toast.makeText(this, "这个名字已经有了", Toast.LENGTH_SHORT).show();
                        return;
                    }
                    try {
                        writeFile(f, "# " + n + "\nprint(\"你好，Python 手机版\")\n");
                        openProject(f);
                    } catch (Exception e) {
                        Toast.makeText(this, "创建失败：" + e.getMessage(), Toast.LENGTH_LONG).show();
                    }
                })
                .setNegativeButton("取消", null)
                .show();
    }

    void confirmDelete(File f) {
        new AlertDialog.Builder(this)
                .setTitle("删除项目")
                .setMessage("把「" + f.getName() + "」删掉？这一步不能撤回。")
                .setPositiveButton("删除", (d, w) -> {
                    f.delete();
                    if (currentFile != null && currentFile.equals(f)) {
                        currentFile = null;
                        if (editor != null) editor.setText("");
                        if (fileNameView != null) fileNameView.setText("未命名.py");
                    }
                    refreshProjects();
                })
                .setNegativeButton("算了", null)
                .show();
    }

    void openProject(File f) {
        try {
            currentFile = f;
            editor.setText(readFile(f));
            dirty = false;
            if (fileNameView != null) fileNameView.setText(f.getName() + (dirty ? " *" : ""));
            showPage(1);
            if (outputPanel != null) {
                outputPanel.setVisibility(View.GONE);
            }
            updateStatus();
        } catch (Exception e) {
            Toast.makeText(this, "打开失败：" + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    // ---------------- 编辑页 ----------------
    View buildEditor() {
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setBackgroundColor(bg());

        // 顶部：文件名 + 保存 + 运行
        LinearLayout top = new LinearLayout(this);
        top.setOrientation(LinearLayout.HORIZONTAL);
        top.setGravity(Gravity.CENTER_VERTICAL);
        top.setPadding(dp(14), dp(10), dp(14), dp(10));
        top.setBackgroundColor(panel());

        fileNameView = tv("未命名.py", 15, text(), true);
        fileNameView.setSingleLine(true);
        fileNameView.setClickable(true);
        fileNameView.setOnClickListener(v -> renameCurrent());
        top.addView(fileNameView, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView save = tv("保存", 14, text(), true);
        save.setBackground(roundStroke(card(), border(), 10));
        save.setPadding(dp(14), dp(8), dp(14), dp(8));
        save.setClickable(true);
        save.setOnClickListener(v -> saveCurrent(true));
        top.addView(save);

        TextView run = tv("运行", 14, Color.WHITE, true);
        run.setBackground(round(C_ACCENT, 10));
        run.setPadding(dp(16), dp(8), dp(16), dp(8));
        run.setClickable(true);
        run.setOnClickListener(v -> runCode());
        LinearLayout.LayoutParams rlp = lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rlp.leftMargin = dp(8);
        top.addView(run, rlp);
        page.addView(top);

        View line = new View(this);
        line.setBackgroundColor(border());
        page.addView(line, lp(ViewGroup.LayoutParams.MATCH_PARENT, dp(1)));

        // 代码区
        FrameLayout codeWrap = new FrameLayout(this);
        editor = new EditText(this);
        editor.setBackgroundColor(Color.TRANSPARENT);
        editor.setTextColor(text());
        editor.setHintTextColor(dim());
        editor.setTextSize(TypedValue.COMPLEX_UNIT_SP, codeSize);
        editor.setTypeface(Typeface.MONOSPACE);
        editor.setGravity(Gravity.TOP | Gravity.START);
        editor.setPadding(dp(14), dp(12), dp(14), dp(12));
        editor.setLineSpacing(dp(3), 1f);
        editor.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        editor.setHorizontallyScrolling(false);
        editor.setHint("在这里写 Python 代码…");
        codeWrap.addView(editor, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        page.addView(codeWrap, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // 底部状态条
        statusView = tv("", 11, dim(), false);
        statusView.setBackgroundColor(panel());
        statusView.setPadding(dp(14), dp(6), dp(14), dp(6));
        page.addView(statusView);

        // 输出面板
        outputPanel = new LinearLayout(this);
        outputPanel.setOrientation(LinearLayout.VERTICAL);
        outputPanel.setBackgroundColor(dark ? 0xFF111216 : 0xFFF0F2F6);
        outputPanel.setVisibility(View.GONE);

        LinearLayout oh = new LinearLayout(this);
        oh.setOrientation(LinearLayout.HORIZONTAL);
        oh.setGravity(Gravity.CENTER_VERTICAL);
        oh.setPadding(dp(14), dp(8), dp(14), dp(6));
        TextView otitle = tv("输出", 13, dim(), true);
        oh.addView(otitle, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView clear = tv("清空", 12, C_ACCENT, true);
        clear.setPadding(dp(8), dp(4), dp(8), dp(4));
        clear.setClickable(true);
        clear.setOnClickListener(v -> outputView.setText(""));
        oh.addView(clear);
        TextView hide = tv("收起", 12, dim(), true);
        hide.setPadding(dp(8), dp(4), dp(4), dp(4));
        hide.setClickable(true);
        hide.setOnClickListener(v -> outputPanel.setVisibility(View.GONE));
        oh.addView(hide);
        outputPanel.addView(oh);

        ScrollView osc = new ScrollView(this);
        outputView = tv("", 12, C_OK, false);
        outputView.setTypeface(Typeface.MONOSPACE);
        outputView.setTextIsSelectable(true);
        outputView.setPadding(dp(14), 0, dp(14), dp(10));
        outputView.setLineSpacing(dp(3), 1f);
        osc.addView(outputView);
        outputPanel.addView(osc, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        page.addView(outputPanel, lp(ViewGroup.LayoutParams.MATCH_PARENT, dp(180)));

        editor.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) { }
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) {
                dirty = true;
                if (fileNameView != null) {
                    String n = currentFile == null ? "未命名.py" : currentFile.getName();
                    fileNameView.setText(n + " *");
                }
                updateStatus();
            }
            @Override public void afterTextChanged(Editable s) { }
        });

        if (pendingText != null) {
            boolean d = dirty;
            editor.setText(pendingText);
            dirty = d;
            editor.setSelection(Math.min(editor.getText().length(), pendingSel));
        }
        if (currentFile != null) fileNameView.setText(currentFile.getName() + (dirty ? " *" : ""));
        if (pendingOutShow && pendingOut != null) {
            outputPanel.setVisibility(View.VISIBLE);
            outputView.setText(pendingOut);
        }
        updateStatus();
        return page;
    }

    void updateStatus() {
        if (statusView == null || editor == null) return;
        int pos = editor.getSelectionEnd();
        if (pos < 0) pos = 0;
        String t = editor.getText().toString();
        int line = 1;
        int lim = Math.min(pos, t.length());
        for (int i = 0; i < lim; i++) if (t.charAt(i) == '\n') line++;
        statusView.setText("第 " + line + " 行 · " + t.length() + " 字符 · Python 3.11");
    }

    void renameCurrent() {
        if (currentFile == null) return;
        EditText input = new EditText(this);
        input.setText(currentFile.getName());
        input.setTextColor(text());
        input.setSingleLine(true);
        LinearLayout wrap = new LinearLayout(this);
        wrap.setPadding(dp(18), dp(6), dp(18), 0);
        wrap.addView(input);
        new AlertDialog.Builder(this)
                .setTitle("重命名")
                .setView(wrap)
                .setPositiveButton("确定", (d, w) -> {
                    String n = input.getText().toString().trim();
                    if (n.isEmpty()) return;
                    if (!n.endsWith(".py")) n += ".py";
                    File nf = new File(projectDir, n);
                    if (nf.exists() && !nf.equals(currentFile)) {
                        Toast.makeText(this, "已经有同名文件", Toast.LENGTH_SHORT).show();
                        return;
                    }
                    if (currentFile.renameTo(nf)) {
                        currentFile = nf;
                        fileNameView.setText(nf.getName() + (dirty ? " *" : ""));
                        refreshProjects();
                    }
                })
                .setNegativeButton("取消", null)
                .show();
    }

    boolean saveCurrent(boolean toast) {
        if (editor == null) return false;
        if (currentFile == null) {
            String base = "未命名";
            int i = 1;
            File f = new File(projectDir, base + ".py");
            while (f.exists()) f = new File(projectDir, base + (++i) + ".py");
            currentFile = f;
        }
        try {
            writeFile(currentFile, editor.getText().toString());
            dirty = false;
            fileNameView.setText(currentFile.getName());
            refreshProjects();
            if (toast) Toast.makeText(this, "已保存 " + currentFile.getName(), Toast.LENGTH_SHORT).show();
            return true;
        } catch (Exception e) {
            Toast.makeText(this, "保存失败：" + e.getMessage(), Toast.LENGTH_LONG).show();
            return false;
        }
    }

    void runCode() {
        if (editor == null) return;
        final String code = editor.getText().toString();
        if (code.trim().isEmpty()) {
            Toast.makeText(this, "先写点代码", Toast.LENGTH_SHORT).show();
            return;
        }
        saveCurrent(false);
        final String dir = projectDir.getAbsolutePath();

        outputPanel.setVisibility(View.VISIBLE);
        outputView.setTextColor(C_OK);
        outputView.setText("正在运行…");

        new Thread(() -> {
            String out;
            try {
                PyObject r = Python.getInstance().getModule("runner").callAttr("run_code", code, dir);
                out = r == null ? "" : r.toString();
            } catch (Throwable t) {
                out = "运行失败：" + t;
            }
            final String s = out;
            runOnUiThread(() -> {
                outputView.setText(s);
                boolean bad = s.startsWith("运行失败") || s.contains("Traceback (most recent call last)");
                outputView.setTextColor(bad ? C_ERR : C_OK);
                ScrollView parent = outputView.getParent() instanceof ScrollView
                        ? (ScrollView) outputView.getParent() : null;
                if (parent != null) parent.scrollTo(0, 0);
            });
        }).start();
    }

    // ---------------- 设置页 ----------------
    View buildSettings() {
        ScrollView sc = new ScrollView(this);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(18), dp(22), dp(18), dp(30));
        sc.addView(box);

        box.addView(tv("设置", 24, text(), true));

        box.addView(sectionTitle("外观"));
        LinearLayout themeRow = new LinearLayout(this);
        themeRow.setOrientation(LinearLayout.HORIZONTAL);
        TextView tDark = chip("深色", dark);
        TextView tLight = chip("浅色", !dark);
        tDark.setOnClickListener(v -> setTheme(true));
        tLight.setOnClickListener(v -> setTheme(false));
        themeRow.addView(tDark);
        LinearLayout.LayoutParams g = lp(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        g.leftMargin = dp(8);
        themeRow.addView(tLight, g);
        box.addView(themeRow);

        LinearLayout sizeRow = new LinearLayout(this);
        sizeRow.setOrientation(LinearLayout.HORIZONTAL);
        sizeRow.setGravity(Gravity.CENTER_VERTICAL);
        sizeRow.setPadding(0, dp(14), 0, 0);
        TextView minus = chip("A－", false);
        TextView plus = chip("A＋", false);
        final TextView cur = tv(codeSize + " sp", 14, dim(), false);
        cur.setPadding(dp(14), 0, dp(14), 0);
        minus.setOnClickListener(v -> changeSize(-1));
        plus.setOnClickListener(v -> changeSize(1));
        sizeRow.addView(minus);
        sizeRow.addView(cur);
        sizeRow.addView(plus);
        box.addView(sizeRow);

        box.addView(sectionTitle("更新源设置"));
        String chNow = updateChannel();
        TextView chStable = wideButton((("stable".equals(chNow)) ? "✓ " : "") + "正式版（稳定版）", "stable".equals(chNow));
        chStable.setOnClickListener(v -> selectStableChannel());
        box.addView(chStable, marginTop(4));

        TextView chBeta = wideButton((("beta".equals(chNow)) ? "✓ " : "") + "Beta 版（公开稳定 Beta）", "beta".equals(chNow));
        chBeta.setOnClickListener(v -> askBetaKey(false));
        box.addView(chBeta, marginTop(10));

        TextView chInternal = wideButton((("beta_internal".equals(chNow)) ? "✓ " : "") + "内测版（需内测密钥）", "beta_internal".equals(chNow));
        chInternal.setOnClickListener(v -> askBetaKey(true));
        box.addView(chInternal, marginTop(10));

        TextView chTip = tv("Beta / 内测版需要对应密钥验证；切换更新源只影响检查更新，不会修改或删除本地项目文件。", 12, dim(), false);
        chTip.setPadding(0, dp(10), 0, 0);
        chTip.setLineSpacing(dp(3), 1f);
        box.addView(chTip);

        box.addView(sectionTitle("关于"));
        box.addView(infoRow("版本", APP_VER + "（手机版" + buildTagSuffix() + "）"));
        box.addView(infoRow("当前更新源", channelName()));
        box.addView(infoRow("Python", "3.11（随安装包自带）"));
        box.addView(infoRow("项目目录", "应用私有 files/projects"));

        TextView share = wideButton("分享当前项目", false);
        share.setOnClickListener(v -> shareCurrent());
        box.addView(share, marginTop(14));

        TextView fb = wideButton("反馈 / 提建议", false);
        fb.setOnClickListener(v -> openUrl(FEEDBACK_URL));
        box.addView(fb, marginTop(10));

        box.addView(infoRow("检查更新源", channelName()), marginTop(14));
        TextView upd = wideButton("检查更新", true);
        upd.setOnClickListener(v -> checkUpdate());
        box.addView(upd, marginTop(10));

        TextView about = tv("桌面版继续维护在 github.com/1lbh1/python-editor；手机版是同一套界面搬过来的，"
                + "运行日志、项目文件都在本机。", 12, dim(), false);
        about.setPadding(0, dp(20), 0, 0);
        about.setLineSpacing(dp(4), 1f);
        box.addView(about);
        return sc;
    }

    TextView sectionTitle(String s) {
        TextView t = tv(s, 13, dim(), true);
        t.setPadding(0, dp(26), 0, dp(10));
        return t;
    }

    TextView chip(String s, boolean on) {
        TextView t = tv(s, 14, on ? Color.WHITE : text(), true);
        t.setBackground(on ? round(C_ACCENT, 10) : roundStroke(card(), border(), 10));
        t.setPadding(dp(16), dp(8), dp(16), dp(8));
        t.setClickable(true);
        return t;
    }

    LinearLayout infoRow(String k, String v) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, dp(8), 0, dp(8));
        TextView kk = tv(k, 14, dim(), false);
        row.addView(kk, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        TextView vv = tv(v, 14, text(), false);
        row.addView(vv);
        return row;
    }

    TextView wideButton(String s, boolean primary) {
        TextView t = tv(s, 15, primary ? Color.WHITE : text(), true);
        t.setGravity(Gravity.CENTER);
        t.setBackground(primary ? round(C_ACCENT, 12) : roundStroke(card(), border(), 12));
        t.setPadding(0, dp(13), 0, dp(13));
        t.setClickable(true);
        return t;
    }

    LinearLayout.LayoutParams marginTop(int dpv) {
        LinearLayout.LayoutParams p = lp(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        p.topMargin = dp(dpv);
        return p;
    }

    void stashEditor() {
        if (editor != null) {
            pendingText = editor.getText().toString();
            pendingSel = editor.getSelectionEnd();
            if (pendingSel < 0) pendingSel = 0;
        }
        if (outputView != null && outputPanel != null) {
            pendingOut = outputView.getText().toString();
            pendingOutShow = outputPanel.getVisibility() == View.VISIBLE;
        }
    }

    void setTheme(boolean useDark) {
        stashEditor();
        dark = useDark;
        prefs.edit().putBoolean("dark", dark).apply();
        // 整套 View 都是代码画的，直接重建最省事，也不会残留旧颜色
        int keep = page;
        setContentView(buildRoot());
        page = keep;
        showPage(keep);
    }

    void changeSize(int delta) {
        stashEditor();
        codeSize = Math.max(11, Math.min(26, codeSize + delta));
        prefs.edit().putInt("codesize", codeSize).apply();
        if (editor != null) editor.setTextSize(TypedValue.COMPLEX_UNIT_SP, codeSize);
        // 设置页那个 sp 数字也要跟着变
        setContentView(buildRoot());
        showPage(2);
    }

    void shareCurrent() {
        if (currentFile == null) {
            Toast.makeText(this, "先在编辑页打开或保存一个项目", Toast.LENGTH_SHORT).show();
            return;
        }
        try {
            Intent i = new Intent(Intent.ACTION_SEND);
            i.setType("text/plain");
            i.putExtra(Intent.EXTRA_SUBJECT, currentFile.getName());
            i.putExtra(Intent.EXTRA_TEXT, readFile(currentFile));
            startActivity(Intent.createChooser(i, "分享代码"));
        } catch (Exception e) {
            Toast.makeText(this, "分享失败：" + e.getMessage(), Toast.LENGTH_SHORT).show();
        }
    }

    void openUrl(String u) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(u)));
        } catch (Exception e) {
            Toast.makeText(this, "打不开浏览器：" + e.getMessage(), Toast.LENGTH_SHORT).show();
        }
    }

    // ---------------- 更新源 / 密钥 ----------------
    String updateChannel() {
        String c = prefs.getString("updatechan", DEFAULT_CHANNEL);
        if (!"beta".equals(c) && !"beta_internal".equals(c)) return "stable";
        return c;
    }

    String channelName() {
        String c = updateChannel();
        if ("beta".equals(c)) return "Beta 版";
        if ("beta_internal".equals(c)) return "内测版";
        return "正式版";
    }

    String buildTagSuffix() {
        return BUILD_TAG == null || BUILD_TAG.isEmpty() ? "" : " · " + BUILD_TAG;
    }

    String[] updateSources() {
        String c = updateChannel();
        if ("beta".equals(c)) return UPDATE_SRC_BETA;
        if ("beta_internal".equals(c)) return UPDATE_SRC_INTERNAL;
        return UPDATE_SRC;
    }

    static String sha256Hex(String s) {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] digest = md.digest(s.getBytes(StandardCharsets.UTF_8));
            StringBuilder sb = new StringBuilder(digest.length * 2);
            for (byte b : digest) {
                sb.append(Character.forDigit((b >> 4) & 0xf, 16));
                sb.append(Character.forDigit(b & 0xf, 16));
            }
            return sb.toString();
        } catch (Exception e) {
            return "";
        }
    }

    static boolean verifyChannelKey(String rawInput, String targetSha256) {
        if (rawInput == null || targetSha256 == null) return false;
        String s = rawInput.trim();
        if (s.isEmpty()) return false;
        String lower = s.toLowerCase(Locale.US);
        if (s.matches("(?i)[0-9a-f]{64}") && targetSha256.equals(lower)) return true;
        return targetSha256.equals(sha256Hex(s));
    }

    void selectStableChannel() {
        prefs.edit().putString("updatechan", "stable").apply();
        Toast.makeText(this, "切换成功", Toast.LENGTH_SHORT).show();
        setContentView(buildRoot());
        showPage(2);
    }

    void askBetaKey(boolean internal) {
        final String target = internal ? KEY_INTERNAL_SHA256 : KEY_PUBLIC_SHA256;
        final String label = internal ? "内测版" : "Beta 版";
        EditText input = new EditText(this);
        input.setHint("输入密钥口令或 64 位哈希");
        input.setTextColor(text());
        input.setHintTextColor(dim());
        input.setTextSize(15);
        input.setSingleLine(true);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        LinearLayout wrap = new LinearLayout(this);
        wrap.setPadding(dp(20), dp(8), dp(20), 0);
        wrap.addView(input, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        new AlertDialog.Builder(this)
                .setTitle("输入" + label + "密钥")
                .setView(wrap)
                .setPositiveButton("验证", (d, w) -> {
                    String val = input.getText().toString();
                    if (verifyChannelKey(val, target)) {
                        if (internal) prefs.edit().putBoolean("beta_unlocked", true).apply();
                        Toast.makeText(this, "过关", Toast.LENGTH_SHORT).show();
                        confirmSwitchChannel(internal ? "beta_internal" : "beta", label);
                    } else {
                        new AlertDialog.Builder(this)
                                .setTitle("密钥验证")
                                .setMessage("失败")
                                .setPositiveButton("知道了", null)
                                .show();
                    }
                })
                .setNegativeButton("取消", null)
                .show();
    }

    void confirmSwitchChannel(String channel, String label) {
        String extra = "beta_internal".equals(channel)
                ? "内测版为实时更新源，更新频率高、改动未充分验证。"
                : "Beta 版为公开测试版，bug 可能较多。";
        new AlertDialog.Builder(this)
                .setTitle("风险确认")
                .setMessage("密钥验证：过关\n\n" + extra + "测试版本可能存在较多 bug，甚至影响你的 .py 项目文件。\n\n"
                        + "确认切换到「" + label + "」更新源吗？\n（切换只改变检查更新的源，不会修改或删除本地原有文件）")
                .setPositiveButton("确认切换", (d, w) -> {
                    prefs.edit()
                            .putString("updatechan", channel)
                            .putLong("lastcheck", 0)
                            .apply();
                    Toast.makeText(this, "切换成功", Toast.LENGTH_SHORT).show();
                    // 退出设置子页，回到主界面（首页），不触碰任何本地项目文件
                    showPage(0);
                })
                .setNegativeButton("取消", null)
                .show();
    }

    // ---------------- 自动更新 ----------------
    int myCode() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionCode;
        } catch (Exception e) {
            return 1;
        }
    }

    String myVer() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (Exception e) {
            return APP_VER;
        }
    }

    void autoCheckUpdate() {
        long last = prefs.getLong("lastcheck", 0);
        if (System.currentTimeMillis() - last < CHECK_GAP) return;
        prefs.edit().putLong("lastcheck", System.currentTimeMillis()).apply();
        checkUpdate(true);
    }

    void checkUpdate() {
        checkUpdate(false);
    }

    // silent=true：启动时偷偷查，没更新就一点动静都不要
    void checkUpdate(boolean silent) {
        if (!silent) Toast.makeText(this, "正在检查…", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            String body = null;
            boolean noCache = "beta_internal".equals(updateChannel());
            for (String src : updateSources()) {
                try {
                    String url = noCache ? src + "?t=" + System.currentTimeMillis() : src;
                    String t = httpGet(url);
                    if (t != null && t.contains("\"code\"")) { body = t; break; }
                } catch (Exception ignore) {
                }
            }
            final String js = body;
            runOnUiThread(() -> {
                if (js == null) {
                    if (!silent) Toast.makeText(this, "没查到更新信息（网络不通？）", Toast.LENGTH_LONG).show();
                    return;
                }
                int code = parseIntSafe(jsonStr(js, "code"));
                String ver = jsonStr(js, "ver");
                String apk = jsonStr(js, "apk");
                String note = jsonStr(js, "note");
                int mine = myCode();
                if (code > mine && apk != null && apk.startsWith("http")) {
                    promptUpdate(ver, note, apk);
                } else if (!silent) {
                    Toast.makeText(this, "已是最新（" + myVer() + "）", Toast.LENGTH_SHORT).show();
                }
            });
        }).start();
    }

    void promptUpdate(String ver, String note, String apk) {
        String msg = (note == null || note.isEmpty() ? "有新版本可以更新。" : note)
                + "\n\n当前 " + myVer() + " → 新版本 " + ver + "\n装之前会先下载安装包，装好后项目文件都还在。";
        new AlertDialog.Builder(this)
                .setTitle("发现新版本 " + ver)
                .setMessage(msg)
                .setPositiveButton("立即更新", (d, w) -> startUpdate(apk))
                .setNegativeButton("稍后", null)
                .show();
    }

    void startUpdate(String apkUrl) {
        // Android 8 起装应用要单独授权「安装未知应用」，没给就先带去设置页
        if (android.os.Build.VERSION.SDK_INT >= 26 && !getPackageManager().canRequestPackageInstalls()) {
            new AlertDialog.Builder(this)
                    .setTitle("需要允许安装")
                    .setMessage("系统要你先允许「Python 编辑器」安装应用，之后点更新就能直接装。")
                    .setPositiveButton("去设置", (d, w) -> {
                        try {
                            startActivity(new Intent(
                                    android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                                    Uri.parse("package:" + getPackageName())));
                        } catch (Exception e) {
                            Toast.makeText(this, "打不开设置：" + e.getMessage(), Toast.LENGTH_LONG).show();
                        }
                    })
                    .setNegativeButton("算了", null)
                    .show();
            return;
        }

        // 进度对话框：下载百分比直接刷在一条进度条上
        final android.widget.ProgressBar pb = new android.widget.ProgressBar(this, null,
                android.R.attr.progressBarStyleHorizontal);
        pb.setMax(100);
        final TextView tv = tv("0%", 13, dim(), false);
        tv.setPadding(dp(20), dp(10), dp(20), 0);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.addView(pb, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(6)));
        box.addView(tv);
        LinearLayout wrap = new LinearLayout(this);
        wrap.setOrientation(LinearLayout.VERTICAL);
        wrap.setPadding(dp(22), dp(14), dp(22), dp(6));
        wrap.addView(box);

        final AlertDialog dlg = new AlertDialog.Builder(this)
                .setTitle("正在下载更新")
                .setView(wrap)
                .setNegativeButton("取消", (d, w) -> downloading = false)
                .setCancelable(false)
                .create();
        dlg.show();

        downloading = true;
        new Thread(() -> {
            File out = new File(getExternalFilesDir(null), "update.apk");
            String err = null;
            try {
                java.net.HttpURLConnection c = (java.net.HttpURLConnection) new java.net.URL(apkUrl).openConnection();
                c.setConnectTimeout(15000);
                c.setReadTimeout(30000);
                c.setRequestProperty("User-Agent", "PyEditorMobile");
                c.connect();
                int total = c.getContentLength();
                InputStream in = c.getInputStream();
                FileOutputStream fo = new FileOutputStream(out);
                byte[] buf = new byte[16384];
                long got = 0;
                int r;
                int lastPct = -1;
                while ((r = in.read(buf)) > 0) {
                    if (!downloading) break;
                    fo.write(buf, 0, r);
                    got += r;
                    if (total > 0) {
                        final int pct = (int) (got * 100 / total);
                        if (pct != lastPct) {
                            lastPct = pct;
                            final int fpct = pct;
                            final long fgot = got;
                            final int ftotal = total;
                            runOnUiThread(() -> {
                                pb.setProgress(fpct);
                                tv.setText(fpct + "%  ·  " + (fgot / 1048576) + " / "
                                        + (ftotal / 1048576) + " MB");
                            });
                        }
                    }
                }
                fo.close();
                in.close();
                if (!downloading) err = "已取消";
            } catch (Exception e) {
                err = e.getMessage() == null ? e.toString() : e.getMessage();
            }
            final String e2 = err;
            runOnUiThread(() -> {
                if (dlg.isShowing()) dlg.dismiss();
                if (e2 != null) {
                    Toast.makeText(this, "下载失败：" + e2, Toast.LENGTH_LONG).show();
                    return;
                }
                installApk(out);
            });
        }).start();
    }

    volatile boolean downloading = false;

    void installApk(File apk) {
        try {
            Uri uri = Uri.parse("content://" + ApkProvider.AUTHORITY + "/" + apk.getName());
            Intent i = new Intent(Intent.ACTION_VIEW);
            i.setDataAndType(uri, "application/vnd.android.package-archive");
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
        } catch (Exception e) {
            Toast.makeText(this, "打开安装器失败：" + e.getMessage(), Toast.LENGTH_LONG).show();
        }
    }

    static String httpGet(String u) throws Exception {
        java.net.HttpURLConnection c = (java.net.HttpURLConnection) new URL(u).openConnection();
        c.setConnectTimeout(8000);
        c.setReadTimeout(8000);
        c.setRequestProperty("User-Agent", "PyEditorMobile");
        if (c.getResponseCode() != 200) return null;
        InputStream in = c.getInputStream();
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        byte[] buf = new byte[4096];
        int r;
        while ((r = in.read(buf)) > 0) bo.write(buf, 0, r);
        in.close();
        return new String(bo.toByteArray(), StandardCharsets.UTF_8);
    }

    // 极简 JSON 取字段：清单就几个键，专门引一个解析库不值当
    static String jsonStr(String js, String key) {
        int i = js.indexOf("\"" + key + "\"");
        if (i < 0) return null;
        int colon = js.indexOf(':', i);
        if (colon < 0) return null;
        int q1 = js.indexOf('"', colon + 1);
        if (q1 < 0) return null;
        int q2 = js.indexOf('"', q1 + 1);
        if (q2 < 0) return null;
        return js.substring(q1 + 1, q2);
    }

    static int cmpVer(String a, String b) {
        String[] x = a.split("\\."), y = b.split("\\.");
        for (int i = 0; i < Math.max(x.length, y.length); i++) {
            int p = i < x.length ? parseIntSafe(x[i]) : 0;
            int q = i < y.length ? parseIntSafe(y[i]) : 0;
            if (p != q) return p > q ? 1 : -1;
        }
        return 0;
    }

    static int parseIntSafe(String s) {
        try {
            StringBuilder sb = new StringBuilder();
            for (char c : s.toCharArray()) {
                if (c >= '0' && c <= '9') sb.append(c);
                else break;
            }
            return sb.length() == 0 ? 0 : Integer.parseInt(sb.toString());
        } catch (Exception e) {
            return 0;
        }
    }

    // ---------------- 文件读写 ----------------
    static String readFile(File f) throws Exception {
        FileInputStream in = new FileInputStream(f);
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        byte[] buf = new byte[8192];
        int r;
        while ((r = in.read(buf)) > 0) bo.write(buf, 0, r);
        in.close();
        return new String(bo.toByteArray(), StandardCharsets.UTF_8);
    }

    static void writeFile(File f, String s) throws Exception {
        FileOutputStream out = new FileOutputStream(f);
        out.write(s.getBytes(StandardCharsets.UTF_8));
        out.close();
    }

    @Override
    public void onBackPressed() {
        if (page != 0) {
            showPage(0);
            return;
        }
        super.onBackPressed();
    }
}