#pragma once

#include <common.hpp>

/*
 * Motion steering for players 5-8. The game's pad manager reads the motion sensors of every controller (block per controller, npad8), but only
 * players 1-4 and the handheld console have the controller object that turns them into a steering angle (7C6B64 / 7C7984: gravity, the filter,
 * 28 degrees = full lock, 20 with a sideways Joy-Con). Players 5-8 get such an object here, outside the game's lists: only its calc runs.
 */
namespace mk8p::motion {
    void AfterPadsCreate(u8* owner);   /* the game just made players 1-4's pads: makes players 5-8's */
    /* once per race step and player: their pad's buttons and sensors. Returns the kart input's trick bits of a shake */
    u32 Update(s32 slot);
    /* after it: the tilt -1..1, false without sensors */
    bool Tilt(s32 slot, f32& x);
    /*
     * Rumble: the game's own patterns for players 5-8. Its rumble code only wants a controller's pad object, whether it may rumble, and the last
     * pattern with its age (a weaker one doesn't cut a stronger one short): a stand-in controller per player, found by an index of its own.
     */
    s32 RumbleIndex(s32 slot);         /* the stand-in's controller index; Update must have run */
    u8* RumbleController(u32 index);   /* nullptr: one of the game's own */
    void RumbleProbe(u8* player);
    void RumbleFrame(s32 slot);        /* once per race step */
    void RumbleStop();                 /* every motor of players 5-8 off */
    /* the game flips player 1's steering (mirrored course) */
    bool Flipped();
}
