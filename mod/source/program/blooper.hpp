#pragma once

#include <common.hpp>

/*
 * The Blooper in front of players 5-8 (`layers58`). A Blooper object has one model per game view (+0x98 view 0, +0x328 / 330 / 338 views 1-3),
 * each shown only in its view and held in front of that view's camera while it inks the screen (state 2). Players 5-8 get four more models,
 * shared by all Bloopers (one attack at a time), moved the way the game moves its own (28D30) with the extra layer's camera.
 */
namespace mk8p::blooper {
    void AfterCreate(u8* item);          /* 285B4: a Blooper loaded its models (all of a race's one after the other) */
    void AfterAttackStart(u8* item);     /* 27EBC: state 2 begins, the karts it goes for are known */
    void AfterCalc(u8* item);            /* 28998: per frame */
    void RaceFrame(bool newRace);                    /* hides them when their Blooper is gone */
}
