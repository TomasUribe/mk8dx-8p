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
    /* 76CD4: the game fades a listener out when its player is through. Players 5-8 are heard through the same four: they go to one that is still
     * on, and the last one stays on until they are through as well. */
    void MuteListener(u8* listeners, s32 kart, u32 frames, void (*orig)(u8*, s32, u32));

    /* for the log, a few times a race: what karts 0 and 4-7 have started, and what became of the voices (players 5-6 silent on semsem's console) */
    void Started(void* user, bool sounding);
    void VoicesUpdated(u8* voices, void (*orig)(u8*, u32), u32 arg);
    void VoiceRefused();
    void Report(u8* mgr);
}
