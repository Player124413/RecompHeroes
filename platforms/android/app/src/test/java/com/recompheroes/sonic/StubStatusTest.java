package com.recompheroes.sonic;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/**
 * JVM unit tests for the stub logic (no android.* framework needed).
 * Runs as `testDebugUnitTest`; executed in CI right after assembling the APK.
 */
public class StubStatusTest {

    @Test
    public void gameIdIsNtscU() {
        assertEquals("G9SE8P", StubStatus.GAME_ID);
    }

    @Test
    public void descriptionMarksItselfAsStub() {
        assertTrue(StubStatus.appDescription().toLowerCase().contains("stub"));
    }

    @Test
    public void buildTagMatchesVersionName() {
        assertEquals("0.1.0-stub", StubStatus.BUILD_TAG);
    }

    @Test
    public void statusLineCarriesGameId() {
        assertTrue(StubStatus.statusLine(true, "native ok").contains(StubStatus.GAME_ID));
    }

    @Test
    public void statusLineFallsBackWhenNativeMissing() {
        String line = StubStatus.statusLine(false, null);
        assertTrue(line.contains("native stub NOT loaded"));
        assertTrue(line.contains(StubStatus.GAME_ID));
    }

    @Test
    public void statusLineUsesNativeValueWhenAvailable() {
        String line = StubStatus.statusLine(true, "jni-says-hi");
        assertTrue(line.contains("jni-says-hi"));
    }

    @Test
    public void nativeLibraryIsNotAvailableOnJvm() {
        // The .so is only packaged inside the APK for x86_64 Android, never on the JVM,
        // so loading must fail here in a deterministic way.
        assertFalse(NativeBridge.isNativeAvailable());
    }
}
