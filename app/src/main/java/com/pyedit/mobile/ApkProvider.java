package com.pyedit.mobile;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import java.io.File;

/**
 * 给系统安装器递 APK 用的最小 Provider。
 * 直接 file:// 从 Android 7 起会抛 FileUriExposedException，用这个绕开；
 * 没引 AndroidX，自己写一个比拉整套 core 库轻。
 */
public class ApkProvider extends ContentProvider {

    static final String AUTHORITY = "com.pyedit.mobile.apk";

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws java.io.FileNotFoundException {
        String name = uri.getLastPathSegment();
        if (name == null) throw new java.io.FileNotFoundException("bad uri");
        File dir = getContext().getExternalFilesDir(null);
        File f = new File(dir, name);
        if (!f.exists()) throw new java.io.FileNotFoundException(f.getAbsolutePath());
        return ParcelFileDescriptor.open(f, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public String getType(Uri uri) {
        return "application/vnd.android.package-archive";
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] args, String sort) {
        return null;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] args) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] args) {
        return 0;
    }
}