package org.opend2k;

import android.app.Activity;
import android.app.Application;
import android.content.pm.PackageManager;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;

import org.libsdl.app.SDLActivity;

/**
 * Meta Horizon OS stereo surface composition on SDL's SurfaceView (docs/horizon-os.md, platform/horizon_stereo.hpp).
 * The API is reached by reflection only; off Horizon OS available() is false and nothing else runs.
 *
 * A switch (UI thread): the surface's size first, then, once surfaceChanged reports it, setStereoComposition, then the
 * state and composedSbs (what the renderer's layout follows). setStereoComposition is posted to the front of the UI
 * queue, not called from surfaceChanged: that runs inside SurfaceView.updateSurface, which setStereoComposition calls.
 *
 * Threads: native code (SDL's thread) calls available() / request(); each change of state / composedSbs is pushed to
 * it (nativeState) under `lock`. An outcome is recorded only while its request is still the current one.
 */
public final class HorizonStereo {
    private HorizonStereo() {}

    private static final String TAG = "OpenD2K";
    private static final int MIN_SDK = 207;  // the first Meta VR OS SDK with stereo surface composition

    // metavr.view.SurfaceControlExt.STEREO_COMPOSITION_MONO / _SIDE_BY_SIDE (Meta VR OS SDK 207).
    private static final int STEREO_COMPOSITION_MONO = 0, STEREO_COMPOSITION_SIDE_BY_SIDE = 1;

    // horizon_stereo.hpp State: Mono, Pending, Active, Failed.
    private static final int STATE_MONO = 0, STATE_PENDING = 1, STATE_ACTIVE = 2, STATE_FAILED = 3;

    private static int availability = -1;  // -1 unknown, 0 no, 1 yes (cached: the OS does not change)
    private static Method setStereoComposition;  // metavr.view.SurfaceViewExt.setStereoComposition(SurfaceView, int)

    private static final Object lock = new Object();
    private static int requested = 0;  // (lock) 0 mono, 1 SBS
    private static int state = STATE_MONO;  // (lock)
    // (lock) The last composition setStereoComposition set on the current SurfaceView (a new one starts mono).
    private static boolean composedSbs;

    private static native void nativeState(int state, boolean sbs);  // horizon_stereo_android.cpp

    // (UI thread) SDL's SurfaceView and what is known about it; reset when SDL's activity creates a new one.
    private static SurfaceView view;
    private static int surfaceW, surfaceH;  // the surface's size (getSurfaceFrame, then surfaceChanged)
    private static int fixedW, fixedH;  // the buffer size set, 0 = the view's (setSizeFromLayout)
    private static int pendingMode = -1;  // the mode waiting for its surface size (0 mono, 1 SBS), -1 none
    private static Handler ui;  // the UI thread's (the composition, posted at the front of its queue)
    private static boolean lifecycleRegistered;

    /**
     * Meta VR OS SDK version (horizonos.os.Build.HorizonOsSdk.getVersion()), 0 when not on Horizon OS (as
     * metavrx.os.MetaVrOsSdkVersion, without its library).
     */
    private static int sdkVersion() {
        try {
            final Object v = Class.forName("horizonos.os.Build$HorizonOsSdk").getMethod("getVersion").invoke(null);
            return v instanceof Integer ? (Integer) v : 0;
        } catch (ReflectiveOperationException e) {  // (not Horizon OS, or an OS without it)
            return 0;
        }
    }

    /** True on Horizon OS with SDK 207+ where SurfaceViewExt.setStereoComposition resolves. */
    public static synchronized boolean available() {
        if (availability >= 0) return availability == 1;
        availability = 0;
        final Activity a = (Activity) SDLActivity.getContext();
        if (a == null) return false;
        final PackageManager pm = a.getPackageManager();
        if (!pm.hasSystemFeature("horizonos.software.horizon_os") && !pm.hasSystemFeature("oculus.hardware.standalone_vr"))
            return false;
        final int sdk = sdkVersion();
        Log.i(TAG, "Horizon OS stereo: SDK version " + sdk);
        if (sdk < MIN_SDK) return false;
        try {
            final Method m =
                    Class.forName("metavr.view.SurfaceViewExt").getMethod("setStereoComposition", SurfaceView.class, int.class);
            if (!Modifier.isStatic(m.getModifiers())) throw new NoSuchMethodException("setStereoComposition not static");
            setStereoComposition = m;
            availability = 1;
        } catch (ReflectiveOperationException e) {
            Log.w(TAG, "Horizon OS stereo unavailable: " + e);
        }
        return availability == 1;
    }

    /** Asks for SBS (true) or mono (false); applied on the UI thread, the state follows. Same request twice: no-op. */
    public static void request(boolean sbs) {
        if (!available()) return;
        final int want = sbs ? 1 : 0;
        synchronized (lock) {
            if (want == requested) return;  // (after a failure: once more only when the request changes)
            requested = want;
            state = STATE_PENDING;
            publish();
        }
        final Activity a = (Activity) SDLActivity.getContext();
        if (a == null) {
            fail(want, "no activity");
            return;
        }
        a.runOnUiThread(HorizonStereo::apply);
    }

    private static int state() {
        synchronized (lock) {
            return state;
        }
    }

    private static void publish() { nativeState(state, composedSbs); }  // (lock)

    private static int requested() {
        synchronized (lock) {
            return requested;
        }
    }

    // (UI thread) `mode` set on the current view: composedSbs follows; the state too while `mode` is still requested.
    private static boolean composed(int mode) {
        synchronized (lock) {
            composedSbs = mode == 1;
            final boolean current = mode == requested;
            if (current) state = mode == 1 ? STATE_ACTIVE : STATE_MONO;
            publish();
            return current;
        }
    }

    // The reason logged; the state Failed while `want` is still requested.
    private static void fail(int want, String why) {
        final boolean current;
        synchronized (lock) {
            current = want == requested;
            if (current) {
                state = STATE_FAILED;
                publish();
            }
        }
        Log.e(TAG, "Horizon OS stereo: " + why + (current ? "" : " (superseded)"));
    }

    private static boolean failed() { return state() == STATE_FAILED; }

    private static SurfaceView findSurfaceView(View v) {
        if (v instanceof SurfaceView) return (SurfaceView) v;
        if (v instanceof ViewGroup) {
            final ViewGroup g = (ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); ++i) {
                final SurfaceView s = findSurfaceView(g.getChildAt(i));
                if (s != null) return s;
            }
        }
        return null;
    }

    // (UI thread) SDL's (new) SurfaceView: listeners on it, match_parent, what was known about the old one forgotten.
    private static void attach(SurfaceView s) {
        view = s;
        synchronized (lock) {  // (no composition set on it yet; an SBS request is switched again: Pending)
            if (composedSbs) {
                composedSbs = false;
                if (state == STATE_ACTIVE) state = STATE_PENDING;
                publish();
            }
        }
        final Rect frame = s.getHolder().getSurfaceFrame();  // (0 x 0 before its first surface)
        surfaceW = frame.width();
        surfaceH = frame.height();
        fixedW = fixedH = 0;
        if (ui == null) ui = new Handler(Looper.getMainLooper());
        // SDL adds the view as wrap_content: with a fixed size it would then never grow with the panel.
        final ViewGroup.LayoutParams lp = s.getLayoutParams();
        if (lp != null && (lp.width != ViewGroup.LayoutParams.MATCH_PARENT || lp.height != ViewGroup.LayoutParams.MATCH_PARENT)) {
            lp.width = lp.height = ViewGroup.LayoutParams.MATCH_PARENT;
            s.setLayoutParams(lp);
        }
        s.getHolder().addCallback(surfaceSize);
        s.addOnLayoutChangeListener(relayout);
        s.getViewTreeObserver().addOnWindowFocusChangeListener(focused -> postInstallInput());
        if (!lifecycleRegistered) {
            SDLActivity.getContext().getApplication().registerActivityLifecycleCallbacks(lifecycle);
            lifecycleRegistered = true;
        }
    }

    // (UI thread) the requested mode onto SDL's SurfaceView: the surface's size now, the composition once the surface
    // has it (at once, or from surfaceChanged).
    private static void apply() {
        final int want = requested();
        final SurfaceView s = findSurfaceView(SDLActivity.getContentView());
        if (s == null) {
            pendingMode = -1;
            fail(want, "SDL's SurfaceView not found");
            return;
        }
        if (s != view) attach(s);
        installInput();
        pendingMode = want;
        fixBuffer(s, want == 1);
        if (surfaceReady(want)) complete();
        else Log.i(TAG, "Horizon OS stereo: " + (want == 1 ? "side by side" : "mono") + " waits for the surface "
                + expectedW(want) + "x" + expectedH(want) + " (now " + surfaceW + "x" + surfaceH + ")");
    }

    // (UI thread) the surface's size for a mode: SBS the fixed 2W x H, mono the view's (0 = not known yet).
    private static int expectedW(int mode) { return mode == 1 ? fixedW : view != null ? view.getWidth() : 0; }
    private static int expectedH(int mode) { return mode == 1 ? fixedH : view != null ? view.getHeight() : 0; }

    private static boolean surfaceReady(int mode) {
        final int w = expectedW(mode), h = expectedH(mode);
        return w > 0 && h > 0 && surfaceW == w && surfaceH == h;
    }

    // (UI thread) the surface has the pending mode's size: the composition, then the state.
    private static void complete() {
        final int mode = pendingMode;
        final SurfaceView s = view;
        if (mode < 0 || s == null) return;
        pendingMode = -1;
        try {
            setStereoComposition.invoke(null, s, mode == 1 ? STEREO_COMPOSITION_SIDE_BY_SIDE : STEREO_COMPOSITION_MONO);
        } catch (InvocationTargetException e) {  // (what the API threw)
            fail(mode, "setStereoComposition failed: " + e.getCause());
            return;
        } catch (IllegalAccessException e) {
            fail(mode, "setStereoComposition failed: " + e);
            return;
        }
        if (!composed(mode)) return;  // a newer request is queued
        Log.i(TAG, "Horizon OS stereo: " + (mode == 1 ? "side by side" : "mono") + " (view " + s.getWidth() + "x"
                + s.getHeight() + ", surface " + surfaceW + "x" + surfaceH + ")");
    }

    // (UI thread) SBS: the buffer 2W x H for a W x H view (each eye W x H); mono: the view's size.
    private static void fixBuffer(SurfaceView s, boolean sbs) {
        final int w = s.getWidth(), h = s.getHeight();
        if (sbs && w > 0 && h > 0) {
            if (fixedW == 2 * w && fixedH == h) return;
            fixedW = 2 * w;
            fixedH = h;
            s.getHolder().setFixedSize(fixedW, fixedH);
        } else if (!sbs && fixedW != 0) {
            fixedW = fixedH = 0;
            s.getHolder().setSizeFromLayout();
        }
    }

    // The view resized (a panel resized in the headset, or laid out after the request): the SBS buffer follows.
    private static final View.OnLayoutChangeListener relayout = (v, l, t, r, b, ol, ot, or, ob) -> {
        if (v != view || requested() != 1 || failed()) return;
        if (r - l == or - ol && b - t == ob - ot) return;
        fixBuffer((SurfaceView) v, true);
        Log.i(TAG, "Horizon OS stereo: view " + (r - l) + "x" + (b - t) + ", buffer " + fixedW + "x" + fixedH);
    };

    // The surface's size (the input scale; a pending switch's confirmation). SDL's surfaceChanged may resume it
    // (SDLSurface.handleResume), which sets SDL's touch listener again: the wrappers are re-installed after it.
    private static final SurfaceHolder.Callback surfaceSize = new SurfaceHolder.Callback() {
        @Override public void surfaceCreated(SurfaceHolder holder) {}
        @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            if (view == null || holder != view.getHolder()) return;
            surfaceW = width;
            surfaceH = height;
            Log.i(TAG, "Horizon OS stereo: surface " + width + "x" + height);
            if (pendingMode >= 0 && surfaceReady(pendingMode)) ui.postAtFrontOfQueue(() -> {
                if (pendingMode >= 0 && surfaceReady(pendingMode)) complete();
            });
            postInstallInput();
        }
        @Override public void surfaceDestroyed(SurfaceHolder holder) {}
    };

    // A resumed activity: the wrappers again (SDL's resume replaced them); a new SurfaceView (re-created activity) gets
    // the mode through apply(), as does a switch the old view did not finish. A destroyed activity's view is let go.
    private static final Application.ActivityLifecycleCallbacks lifecycle = new Application.ActivityLifecycleCallbacks() {
        @Override public void onActivityResumed(Activity a) {
            if (a != SDLActivity.getContext()) return;
            a.getWindow().getDecorView().post(() -> {
                final SurfaceView s = findSurfaceView(SDLActivity.getContentView());
                final int st = state();
                if (s != null && s != view && st != STATE_FAILED && (requested() == 1 || st == STATE_PENDING)) apply();
                else installInput();
            });
        }
        @Override public void onActivityDestroyed(Activity a) {
            if (view != null && view.getContext() == a) {
                view = null;
                pendingMode = -1;  // (the next apply() starts it again on the new view)
            }
        }
        @Override public void onActivityCreated(Activity a, Bundle b) {}
        @Override public void onActivityStarted(Activity a) {}
        @Override public void onActivityPaused(Activity a) {}
        @Override public void onActivityStopped(Activity a) {}
        @Override public void onActivitySaveInstanceState(Activity a, Bundle b) {}
    };

    // ---- Input: events in the view's coordinates -> SDL's surface coordinates ----

    private static final Matrix scale = new Matrix();  // (UI thread)

    // The pointer event scaled by surface / view size, or null when unchanged (not a pointer, e.g. a joystick's axes;
    // mono; sizes not known yet).
    private static MotionEvent scaled(View v, MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_CLASS_POINTER)) return null;
        final int vw = v.getWidth(), vh = v.getHeight();
        if (vw <= 0 || vh <= 0 || surfaceW <= 0 || surfaceH <= 0 || (surfaceW == vw && surfaceH == vh)) return null;
        final MotionEvent c = MotionEvent.obtain(e);
        scale.setScale(surfaceW / (float) vw, surfaceH / (float) vh);
        c.transform(scale);
        return c;
    }

    private static final View.OnTouchListener touchWrap = (v, e) -> {
        final View.OnTouchListener sdl = (View.OnTouchListener) v;  // (SDLSurface handles its own touches)
        final MotionEvent c = scaled(v, e);
        if (c == null) return sdl.onTouch(v, e);
        try {
            return sdl.onTouch(v, c);
        } finally {
            c.recycle();
        }
    };

    private static final View.OnGenericMotionListener motionWrap = (v, e) -> {
        final View.OnGenericMotionListener sdl = sdlMotionListener();
        if (sdl == null) return false;
        final MotionEvent c = scaled(v, e);
        if (c == null) return sdl.onGenericMotion(v, e);
        try {
            return sdl.onGenericMotion(v, c);
        } finally {
            c.recycle();
        }
    };

    // SDLActivity.getMotionListener() (its class is package-private to org.libsdl.app: reached by reflection, once).
    private static View.OnGenericMotionListener motionListener;
    private static View.OnGenericMotionListener sdlMotionListener() {
        if (motionListener == null) {
            try {
                motionListener = (View.OnGenericMotionListener) SDLActivity.class.getMethod("getMotionListener").invoke(null);
            } catch (ReflectiveOperationException e) {
                Log.w(TAG, "Horizon OS stereo: SDL's motion listener not found: " + e);
            }
        }
        return motionListener;
    }

    // (UI thread) the wrappers on SDL's view (in place of SDL's own listeners, which they call).
    private static void installInput() {
        final SurfaceView s = view;
        if (!(s instanceof View.OnTouchListener)) return;
        s.setOnTouchListener(touchWrap);
        if (sdlMotionListener() != null) s.setOnGenericMotionListener(motionWrap);
    }

    // After SDL's own resume handling (which sets its touch listener again) has run.
    private static void postInstallInput() {
        final SurfaceView s = view;
        if (s != null) s.post(HorizonStereo::installInput);
    }
}
