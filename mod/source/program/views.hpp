#pragma once

#include <common.hpp>

/* Screen/view experiments for the 8-view milestone (see docs/RE-NOTES.md "Views"). */
namespace mk8p::views {
    /* After the game filled the view configuration for a race (view5, viewprobe). */
    void AfterViewFill(u8* cfg);
    /* Before the render engine writes slot rects into its layers (halfviews, viewprobe). */
    void BeforeApplyLayout(u8* re);
}
