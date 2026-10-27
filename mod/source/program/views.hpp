#pragma once

#include <common.hpp>

/* Screen/view experiments for the 8-view milestone (see docs/RE-NOTES.md "Views", "Cameras"). */
namespace mk8p::views {
    /* After the game filled the view configuration for a race (view5, viewprobe). */
    void AfterViewFill(u8* cfg);
    /* Before the render engine writes slot rects into its layers (halfviews, viewprobe). */
    void BeforeApplyLayout(u8* re);
    /* Once per race logic frame, before the render engine syncs its 4 cameras (counts frames). */
    void BeforeSyncCameras(u8* re);
    /* Before RenderEngine::draw_ copies the layer rects into the layer contexts (alt4). */
    void BeforeDraw(u8* re);
    /* Kart camera ctor (cam58): returns the kart's unit if its CPU flag was lowered for the ctor. */
    u8* BeforeKartCamera(u8* kart);
    void AfterKartCamera(u8* cam, u8* kart, u8* unit);
    /* After the camera manager bound a camera to each of the 4 views (camprobe). */
    void AfterBindViews(u8* camMgr, uintptr_t caller);
    /* Once per race logic frame (camprobe: camera and kart positions about once a second). */
    void PerRaceFrame(bool newRace);
}
