#pragma once

#include <common.hpp>

/* Screen/view experiments for the 8-view milestone (see docs/RE-NOTES.md "Views", "Cameras"). */
namespace mk8p::views {
    /* After the game filled the view configuration for a race (view5, viewprobe). */
    void AfterViewFill(u8* cfg);
    /* Before the render engine writes slot rects into its layers (halfviews, viewprobe). */
    void BeforeApplyLayout(u8* re);
    /* Once per drawn frame, before the render engine syncs its 4 cameras (alt4). */
    void BeforeSyncCameras(u8* re);
    /* After the camera manager bound a camera to each of the 4 views (camprobe). */
    void AfterBindViews(u8* camMgr, uintptr_t caller);
    /* Once per race logic frame (camprobe: camera and kart positions about once a second). */
    void PerRaceFrame(bool newRace);
}
