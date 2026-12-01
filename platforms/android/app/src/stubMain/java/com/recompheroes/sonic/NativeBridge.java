package com.recompheroes.sonic;

/**
 * Loads the native stub library and exposes it to the app.
 *
 * The native game is not linked yet (the APK pipeline ships a stub), so loading
 * can legitimately fail — callers must use {@link #isNativeAvailable()} first and
 * degrade gracefully.
 */
final class NativeBridge {

    private static final boolean LOADED = load();

    private static boolean load() {
        try {
            System.loadLibrary("heroes_stub");
            return true;
        } catch (UnsatisfiedLinkError e) {
            return false;
        }
    }

    private NativeBridge() {
        // utility class
    }

    static boolean isNativeAvailable() {
        return LOADED;
    }

    /** Native status line (game id, build tag). Call only when {@link #isNativeAvailable()}. */
    static native String nativeStatus();
}
