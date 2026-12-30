#pragma once

#include <common.hpp>

/*
 * sound58: players 5-8's karts as loud and complete as players 1-4's. The game has four listeners, the points the cameras of players 1-4 look at, and gives a kart
 * its own sounds (engine, drift, sparks, boost, landing ...) when it is near one of them. Karts 5-8 were heard only when they happened to pass
 * one of players 1-4. Here such a kart's sounds are placed as far from a listener, and in the same direction, as the kart is from its own camera.
 */
namespace mk8p::sounds {
    extern void* g_SoloUser;   /* sndsolo (testing): the one kart whose sounds start */
    void AfterPosition(u8* kartSound);   /* after AEB88 */
    void AfterViews(u8* mgr);            /* after AA208 */
}
