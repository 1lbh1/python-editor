package com.pyedit.mobile;

import android.app.Application;

import com.chaquo.python.Python;
import com.chaquo.python.android.AndroidPlatform;

public class App extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        // 手机上没有系统 Python，解释器随安装包一起带进来，这里只负责把它启起来
        if (!Python.isStarted()) {
            Python.start(new AndroidPlatform(this));
        }
    }
}