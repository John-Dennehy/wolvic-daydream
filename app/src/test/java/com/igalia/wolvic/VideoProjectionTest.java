package com.igalia.wolvic;

import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_180;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_360;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_360_STEREO;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_3D_SIDE_BY_SIDE;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_3D_TOP_BOTTOM;
import static com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget.VIDEO_PROJECTION_NONE;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import com.igalia.wolvic.ui.widgets.menus.VideoProjectionMenuWidget;

import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;

import java.util.concurrent.atomic.AtomicBoolean;

@RunWith(RobolectricTestRunner.class)
@Config(manifest = Config.NONE, application = TestApplication.class)
public class VideoProjectionTest {

    @Test
    public void testMozVideoProjectionQueryParams() {
        AtomicBoolean autoEnter = new AtomicBoolean(false);

        assertEquals(VIDEO_PROJECTION_360,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=360", autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_360_STEREO,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=360s_auto", autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=360lr", autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=180lr_auto", autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=180tb", autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_3D_SIDE_BY_SIDE,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=3d", autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_3D_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection("https://example.com/watch?mozVideoProjection=3dtb_auto", autoEnter));
        assertTrue(autoEnter.get());
    }

    @Test
    public void testSiteAgnostic180Detection() {
        AtomicBoolean autoEnter = new AtomicBoolean(false);

        assertEquals(VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/videos/beach-vr180-sbs", "Beach VR180", 3840, 1920, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/video/clip_180_LR.mp4", "Sample", 0, 0, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/video/clip_180_TB.mp4", "Sample", 0, 0, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Mountain Hike 180 Over-Under", 2048, 2048, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "VR180 Experience", 3840, 1920, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "VR180 Experience", 2048, 2048, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_180,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Panorama 180 VR", 1920, 1080, autoEnter));
        assertTrue(autoEnter.get());
    }

    @Test
    public void testSiteAgnostic360AndFlat3DDetection() {
        AtomicBoolean autoEnter = new AtomicBoolean(false);

        assertEquals(VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Rollercoaster 360 SBS", 3840, 1920, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_360_STEREO,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Space Walk 360 Over-Under", 3840, 3840, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_360_STEREO,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "360 3D Tour", 2048, 2048, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "360 3D Tour", 3840, 1920, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_360,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Equirectangular Demo", 3840, 1920, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_3D_SIDE_BY_SIDE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Nature 3D HSBS", 1920, 1080, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_3D_SIDE_BY_SIDE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Movie Side by Side", 1920, 1080, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_3D_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Nature HOU 3D", 1920, 1080, autoEnter));
        assertTrue(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_3D_TOP_BOTTOM,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch", "Movie Over-Under", 1920, 1080, autoEnter));
        assertTrue(autoEnter.get());
    }

    @Test
    public void testNegativeCasesAndAspectRatioFallback() {
        AtomicBoolean autoEnter = new AtomicBoolean(false);

        assertEquals(VIDEO_PROJECTION_NONE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/watch?v=12345", "Regular 2D Video", 1920, 1080, autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_NONE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/workout", "180 seconds workout", 1920, 1080, autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_NONE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/help", "Watch on your tab", 1920, 1080, autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_NONE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/review", "360 degree review", 1920, 1080, autoEnter));
        assertFalse(autoEnter.get());

        assertEquals(VIDEO_PROJECTION_NONE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/asmr", "3D audio ASMR", 1920, 1080, autoEnter));
        assertFalse(autoEnter.get());

        // 2.39:1 cinema widescreen must stay flat
        assertEquals(VIDEO_PROJECTION_NONE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/cinema", "Cinema Trailer", 2390, 1000, autoEnter));
        assertFalse(autoEnter.get());

        // 3.55:1 full-SBS aspect ratio pre-selects SBS in menu without auto-entering
        assertEquals(VIDEO_PROJECTION_3D_SIDE_BY_SIDE,
                VideoProjectionMenuWidget.getAutomaticProjection(
                        "https://example.com/stream", "Untitled Stream", 3840, 1080, autoEnter));
        assertFalse(autoEnter.get());
    }
}
