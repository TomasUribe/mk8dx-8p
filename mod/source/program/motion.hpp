#pragma once

#include <common.hpp>

/*
 * Motion steering for players 5-8. The game's pad manager reads the motion sensors of every controller (block per controller, npad8), but only
 * players 1-4 and the handheld console have the controller object that turns them into a steering angle (7C6B64 / 7C7984: gravity, the filter,
 * 28 degrees = full lock, 20 with a sideways Joy-Con). Players 5-8 get such an object here, outside the game's lists: only its calc runs.
 */
namespace mk8p::motion {
    void AfterPadsCreate(u8* owner);   /* the game just made players 1-4's pads: makes players 5-8's */
    /* once per race frame for a player that steers with motion: the tilt -1..1, false without sensors */
    bool Tilt(s32 slot, f32& x);
    /* the game flips player 1's steering (mirrored course) */
    bool Flipped();
}
