package com.igalia.wolvic.ui.widgets.menus;

import android.content.Context;
import android.content.res.Configuration;
import android.net.Uri;
import android.view.View;

import androidx.annotation.IntDef;
import androidx.annotation.Nullable;

import com.igalia.wolvic.R;
import com.igalia.wolvic.ui.widgets.UIWidget;
import com.igalia.wolvic.ui.widgets.WidgetPlacement;
import com.igalia.wolvic.utils.ViewUtils;

import java.util.ArrayList;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.regex.Pattern;
import java.util.stream.IntStream;

public class VideoProjectionMenuWidget extends MenuWidget {

    @IntDef(value = { VIDEO_PROJECTION_NONE, VIDEO_PROJECTION_3D_SIDE_BY_SIDE, VIDEO_PROJECTION_360,
                      VIDEO_PROJECTION_360_STEREO, VIDEO_PROJECTION_180,
                      VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT, VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM,
                      VIDEO_PROJECTION_3D_TOP_BOTTOM, VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT })
    public @interface VideoProjectionFlags {}

    public static final int VIDEO_PROJECTION_NONE = -1;
    public static final int VIDEO_PROJECTION_3D_SIDE_BY_SIDE = 0;
    public static final int VIDEO_PROJECTION_360 = 1;
    public static final int VIDEO_PROJECTION_360_STEREO = 2;
    public static final int VIDEO_PROJECTION_180 = 3;
    public static final int VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT = 4;
    public static final int VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM = 5;
    public static final int VIDEO_PROJECTION_3D_TOP_BOTTOM = 6;
    public static final int VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT = 7;

    public interface Delegate {
        void onVideoProjectionClick(@VideoProjectionFlags int aProjection);
    }

    class ProjectionMenuItem extends MenuItem {
        @VideoProjectionFlags int projection;
        public ProjectionMenuItem(@VideoProjectionFlags int aProjection, String aString, int aImage) {
            super(aString, aImage, () -> handleClick(aProjection));
            projection = aProjection;
        }
    }

    ArrayList<MenuItem> mItems;
    Delegate mDelegate;
    @VideoProjectionFlags int mSelectedProjection = VIDEO_PROJECTION_3D_SIDE_BY_SIDE;

    public VideoProjectionMenuWidget(Context aContext) {
        super(aContext, R.layout.menu);

        updateUI();
    }

    @Override
    protected void initializeWidgetPlacement(WidgetPlacement aPlacement) {
        aPlacement.visible = false;
        aPlacement.width =  WidgetPlacement.dpDimension(getContext(), R.dimen.video_projection_menu_width);
        aPlacement.parentAnchorX = 0.5f;
        aPlacement.parentAnchorY = 1.0f;
        aPlacement.anchorX = 0.0f;
        aPlacement.anchorY = 0.0f;
        aPlacement.translationY = WidgetPlacement.dpDimension(getContext(), R.dimen.video_projection_menu_translation_y);
        aPlacement.translationZ = 2.0f;
    }

    @Override
    public void updateUI() {
        super.updateUI();

        createMenuItems();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);

        updateUI();
    }

    public void setParentWidget(UIWidget aParent) {
        mWidgetPlacement.parentHandle = aParent.getHandle();
    }

    public void setDelegate(@Nullable Delegate aDelegate) {
        mDelegate = aDelegate;
    }

    private void createMenuItems() {
        mItems = new ArrayList<>();

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_NONE, getContext().getString(R.string.video_mode_2d),
                R.drawable.ic_icon_videoplayback_2d));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_3D_SIDE_BY_SIDE, getContext().getString(R.string.video_mode_3d_side),
                R.drawable.ic_icon_videoplayback_3dsidebyside));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_3D_TOP_BOTTOM, getContext().getString(R.string.video_mode_3d_top_bottom),
                R.drawable.ic_icon_videoplayback_3dtopbottom));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_360, getContext().getString(R.string.video_mode_360),
                R.drawable.ic_icon_videoplayback_360));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT, getContext().getString(R.string.video_mode_360_stereo_leftright),
                R.drawable.ic_icon_videoplayback_360_stereo_leftright));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_360_STEREO, getContext().getString(R.string.video_mode_360_stereo),
                R.drawable.ic_icon_videoplayback_360_stereo));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_180, getContext().getString(R.string.video_mode_180),
                R.drawable.ic_icon_videoplayback_180));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT, getContext().getString(R.string.video_mode_180_left_right),
                R.drawable.ic_icon_videoplayback_180_stereo_leftright));

        mItems.add(new ProjectionMenuItem(VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM, getContext().getString(R.string.video_mode_180_top_bottom),
                R.drawable.ic_icon_videoplayback_180_stereo_topbottom));


        super.updateMenuItems(mItems);

        mWidgetPlacement.height = mItems.size() * WidgetPlacement.dpDimension(getContext(), R.dimen.menu_item_height);
        mWidgetPlacement.height += mBorderWidth * 2;
    }

    private void handleClick(@VideoProjectionFlags int aVideoProjection) {
        mSelectedProjection = aVideoProjection;
        if (mDelegate != null) {
            mDelegate.onVideoProjectionClick(aVideoProjection);
        }
    }

    public @VideoProjectionFlags int getSelectedProjection() {
        return mSelectedProjection;
    }

    public void setSelectedProjection(@VideoProjectionFlags int aProjection) {
        mSelectedProjection = aProjection;
        int index = IntStream.range(0, mItems.size())
                .filter(i -> ((ProjectionMenuItem)mItems.get(i)).projection == aProjection)
                .findFirst()
                .orElse(-1);
        setSelectedItem(index);
    }

    private static final float FULL_SBS_MIN_ASPECT = 2.6f;
    private static final float FULL_TB_MAX_ASPECT = 1.2f;

    private static final Pattern AUDIO_ONLY_CUE_PATTERN = Pattern.compile(
            "(?<![a-z0-9])(?:3d|360|8d|binaural|spatial)[\\s_\\-]*(?:audio|sound)(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern EXPLICIT_180_PATTERN = Pattern.compile(
            "(?<![a-z0-9])(?:vr180|180x180|fisheye180|180fisheye|mkx200|rf52|180[\\s_\\-]*(?:lr|tb|ou|sbs|3d|3dh|3dv|vr)|(?:lr|tb|ou|sbs|3d|3dh|3dv|vr)[\\s_\\-]*180)(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern BARE_180_PATTERN = Pattern.compile(
            "(?<![a-z0-9])180(?:deg|°)?(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern EXPLICIT_360_PATTERN = Pattern.compile(
            "(?<![a-z0-9])(?:vr360|equirect(?:angular)?|360[\\s_\\-]*(?:lr|tb|ou|sbs|3d|stereo|vr)|(?:lr|tb|ou|sbs|3d|stereo|vr)[\\s_\\-]*360)(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern BARE_360_PATTERN = Pattern.compile(
            "(?<![a-z0-9])360(?:deg|°)?(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern SBS_PATTERN = Pattern.compile(
            "(?<![a-z0-9])(?:h?f?sbs|3dh|side[\\s_\\-]*by[\\s_\\-]*side|left[\\s_\\-]*(?:to[\\s_\\-]*)?right|(?:180|360|3d|vr)[\\s_\\-]*lr|lr[\\s_\\-]*(?:180|360|3d|vr)|[_\\-]lr)(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern TB_PATTERN = Pattern.compile(
            "(?<![a-z0-9])(?:[hf](?:tb|ou)|3dv|top[\\s_\\-]*(?:to[\\s_\\-]*)?bottom|over[\\s_\\-]*under|(?:180|360|3d|vr)[\\s_\\-]*(?:tb|ou|tab)|(?:tb|ou|tab)[\\s_\\-]*(?:180|360|3d|vr)|_(?:tb|ou))(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);
    private static final Pattern STEREO_PATTERN = Pattern.compile(
            "(?<![a-z0-9])(?:3d|stereo|stereoscopic|vr180|180x180|fisheye180|180fisheye|mkx200|rf52)(?![a-z0-9])",
            Pattern.CASE_INSENSITIVE);

    public static @VideoProjectionFlags int getAutomaticProjection(String aURL, AtomicBoolean autoEnter) {
        return getAutomaticProjection(aURL, null, 0, 0, autoEnter);
    }

    public static @VideoProjectionFlags int getAutomaticProjection(
            @Nullable String aURL,
            @Nullable String aTitle,
            int aVideoWidth,
            int aVideoHeight,
            AtomicBoolean autoEnter) {
        autoEnter.set(false);
        Uri uri = (aURL != null) ? Uri.parse(aURL) : null;

        if (uri != null && !uri.isOpaque()) {
            String projection = uri.getQueryParameter("mozVideoProjection");
            if (projection == null) {
                projection = uri.getQueryParameter("mozvideoprojection");
            }
            if (projection != null) {
                projection = projection.toLowerCase();
                autoEnter.set(projection.endsWith("_auto"));

                if (projection.startsWith("360lr")) {
                    return VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT;
                } else if (projection.startsWith("360tb") || projection.startsWith("360s")) {
                    return VIDEO_PROJECTION_360_STEREO;
                } else if (projection.startsWith("360")) {
                    return VIDEO_PROJECTION_360;
                } else if (projection.startsWith("180lr")) {
                    return VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT;
                } else if (projection.startsWith("180tb")) {
                    return VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM;
                } else if (projection.startsWith("180")) {
                    return VIDEO_PROJECTION_180;
                } else if (projection.startsWith("3dtb")) {
                    return VIDEO_PROJECTION_3D_TOP_BOTTOM;
                } else if (projection.startsWith("3d")) {
                    return VIDEO_PROJECTION_3D_SIDE_BY_SIDE;
                }
                autoEnter.set(false);
                return VIDEO_PROJECTION_NONE;
            }
        }

        StringBuilder raw = new StringBuilder();
        if (uri != null && !uri.isOpaque()) {
            if (uri.getPath() != null) {
                raw.append(uri.getPath()).append(' ');
            }
            if (uri.getQuery() != null) {
                raw.append(uri.getQuery()).append(' ');
            }
            if (uri.getFragment() != null) {
                raw.append(uri.getFragment()).append(' ');
            }
        } else if (aURL != null) {
            raw.append(aURL).append(' ');
        }
        if (aTitle != null) {
            raw.append(aTitle);
        }

        String cleaned = AUDIO_ONLY_CUE_PATTERN.matcher(raw.toString()).replaceAll(" ");
        boolean hasSBS = SBS_PATTERN.matcher(cleaned).find();
        boolean hasTB = TB_PATTERN.matcher(cleaned).find();
        boolean hasStereo = STEREO_PATTERN.matcher(cleaned).find();
        boolean has180 = EXPLICIT_180_PATTERN.matcher(cleaned).find()
                || ((hasSBS || hasTB || hasStereo) && BARE_180_PATTERN.matcher(cleaned).find());
        boolean has360 = EXPLICIT_360_PATTERN.matcher(cleaned).find()
                || ((hasSBS || hasTB || hasStereo) && BARE_360_PATTERN.matcher(cleaned).find());

        float aspect = (aVideoWidth > 0 && aVideoHeight > 0)
                ? (float) aVideoWidth / (float) aVideoHeight
                : 0.0f;

        if (has180) {
            autoEnter.set(true);
            if (hasSBS) {
                return VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT;
            } else if (hasTB) {
                return VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM;
            } else if (hasStereo) {
                return (aspect > 0.0f && aspect <= FULL_TB_MAX_ASPECT)
                        ? VIDEO_PROJECTION_180_STEREO_TOP_BOTTOM
                        : VIDEO_PROJECTION_180_STEREO_LEFT_RIGHT;
            }
            return VIDEO_PROJECTION_180;
        }

        if (has360) {
            autoEnter.set(true);
            if (hasSBS) {
                return VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT;
            } else if (hasTB) {
                return VIDEO_PROJECTION_360_STEREO;
            } else if (hasStereo) {
                return (aspect > 0.0f && aspect <= FULL_TB_MAX_ASPECT)
                        ? VIDEO_PROJECTION_360_STEREO
                        : VIDEO_PROJECTION_360_STEREO_LEFT_RIGHT;
            }
            return VIDEO_PROJECTION_360;
        }

        if (hasSBS) {
            autoEnter.set(true);
            return VIDEO_PROJECTION_3D_SIDE_BY_SIDE;
        }

        if (hasTB) {
            autoEnter.set(true);
            return VIDEO_PROJECTION_3D_TOP_BOTTOM;
        }

        if (aspect >= FULL_SBS_MIN_ASPECT) {
            return VIDEO_PROJECTION_3D_SIDE_BY_SIDE;
        }

        return VIDEO_PROJECTION_NONE;
    }

    @Override
    public void onGlobalFocusChanged(View oldFocus, View newFocus) {
        if (!ViewUtils.isEqualOrChildrenOf(this, newFocus) && isVisible()) {
            hide(KEEP_WIDGET);
        }
    }

}
