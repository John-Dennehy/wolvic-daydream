/* -*- Mode: Java; c-basic-offset: 4; tab-width: 4; indent-tabs-mode: nil; -*-
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

package com.igalia.wolvic;

import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.WindowManager;

import androidx.activity.ComponentActivity;

import com.google.vr.ndk.base.AndroidCompat;
import com.google.vr.ndk.base.GvrLayout;
import com.igalia.wolvic.ui.widgets.WidgetManagerDelegate;
import com.igalia.wolvic.utils.SystemUtils;

import java.util.ArrayList;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * Daydream (Google VR) platform activity. The GVR SDK owns the display: a GvrLayout hosts our
 * GLSurfaceView as its presentation view and the native side renders into the GVR swap chain
 * from the GLSurfaceView render thread.
 */
public class PlatformActivity extends ComponentActivity {
    static String LOGTAG = SystemUtils.createLogtag(PlatformActivity.class);
    // Max time the UI thread waits for the render thread when pausing or destroying.
    private static final long RENDER_THREAD_TIMEOUT_MS = 3000;

    @SuppressWarnings("unused")
    public static boolean filterPermission(final String aPermission) {
        return false;
    }

    public static boolean isPositionTrackingSupported() {
        // Daydream has 3DoF head tracking only.
        return false;
    }

    protected Intent getStoreIntent() {
        // Dummy implementation.
        return null;
    }

    protected String getEyeTrackingPermissionString() { return null; }

    public final PlatformActivityPlugin createPlatformPlugin(WidgetManagerDelegate delegate) { return null; }

    private GvrLayout mLayout;
    private GLSurfaceView mView;
    private final ArrayList<Runnable> mPendingEvents = new ArrayList<>();
    private volatile boolean mSurfaceCreated = false;

    final Object mRenderLock = new Object();

    private final Runnable activityDestroyedRunnable = () -> {
        synchronized (mRenderLock) {
            activityDestroyed();
            mRenderLock.notifyAll();
        }
    };

    private final Runnable activityPausedRunnable = () -> {
        synchronized (mRenderLock) {
            activityPaused();
            mRenderLock.notifyAll();
        }
    };

    private final Runnable activityResumedRunnable = this::activityResumed;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        Log.d(LOGTAG, "PlatformActivity onCreate");
        super.onCreate(savedInstanceState);

        // Tell the system this is a VR activity (Daydream VR mode: no system UI, sustained performance).
        AndroidCompat.setVrModeEnabled(this, true);

        // Keep the screen on.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);

        mLayout = new GvrLayout(this);
        mView = new GLSurfaceView(this);

        // Async reprojection must be enabled before the presentation view is set.
        if (mLayout.setAsyncReprojectionEnabled(true)) {
            AndroidCompat.setSustainedPerformanceMode(this, true);
        }

        mView.setEGLContextClientVersion(3);
        mView.setEGLConfigChooser(8, 8, 8, 8, 24, 0);
        // Keep the GL context (and the GVR swap chain living in it) across pause/resume.
        mView.setPreserveEGLContextOnPause(true);

        mView.setRenderer(
                new GLSurfaceView.Renderer() {
                    @Override
                    public void onSurfaceCreated(GL10 gl, EGLConfig config) {
                        Log.d(LOGTAG, "In onSurfaceCreated");
                        activityCreated(getAssets(), mLayout.getGvrApi().getNativeGvrContext());
                        notifyPendingEvents();
                    }

                    @Override
                    public void onSurfaceChanged(GL10 gl, int width, int height) {
                        Log.d(LOGTAG, "In onSurfaceChanged " + width + "x" + height);
                    }

                    @Override
                    public void onDrawFrame(GL10 gl) {
                        drawGL();
                    }
                });

        mLayout.setPresentationView(mView);
        mLayout.getUiLayout().setCloseButtonListener(this::finish);

        setImmersiveSticky();
        setContentView(mLayout);
    }

    @Override
    protected void onPause() {
        Log.d(LOGTAG, "PlatformActivity onPause");
        runOnRenderThreadAndWait(activityPausedRunnable);
        mLayout.onPause();
        mView.onPause();
        super.onPause();
    }

    @Override
    protected void onResume() {
        Log.d(LOGTAG, "PlatformActivity onResume");
        super.onResume();
        mLayout.onResume();
        mView.onResume();
        queueRunnable(activityResumedRunnable);
        setImmersiveSticky();
    }

    @Override
    protected void onDestroy() {
        Log.d(LOGTAG, "PlatformActivity onDestroy");
        super.onDestroy();
        runOnRenderThreadAndWait(activityDestroyedRunnable);
        // Native resources that depend on the GVR context are gone: now the GVR context can go too.
        mLayout.shutdown();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            setImmersiveSticky();
        }
    }

    // Runs the runnable on the render thread and blocks until it has run. It does not wait if the
    // render thread has not started yet, because then the runnable would only run after the wait.
    private void runOnRenderThreadAndWait(Runnable aRunnable) {
        if (!mSurfaceCreated) {
            return;
        }
        synchronized (mRenderLock) {
            queueRunnable(aRunnable);
            try {
                mRenderLock.wait(RENDER_THREAD_TIMEOUT_MS);
            } catch (InterruptedException e) {
                Log.e(LOGTAG, "Render thread runnable interrupted: " + e);
            }
        }
    }

    void setImmersiveSticky() {
        getWindow()
                .getDecorView()
                .setSystemUiVisibility(
                        View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                                | View.SYSTEM_UI_FLAG_FULLSCREEN
                                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }

    void queueRunnable(Runnable aRunnable) {
        synchronized (mPendingEvents) {
            if (mSurfaceCreated) {
                mView.queueEvent(aRunnable);
            } else {
                mPendingEvents.add(aRunnable);
            }
        }
    }

    // Called on the render thread once the native side has been created.
    private void notifyPendingEvents() {
        synchronized (mPendingEvents) {
            mSurfaceCreated = true;
            for (Runnable runnable : mPendingEvents) {
                mView.queueEvent(runnable);
            }
            mPendingEvents.clear();
        }
    }

    private native void activityCreated(Object aAssetManager, final long aGVRContext);
    private native void activityPaused();
    private native void activityResumed();
    private native void activityDestroyed();
    private native void drawGL();
}
