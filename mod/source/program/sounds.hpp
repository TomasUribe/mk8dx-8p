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
    /* AF3E4, each frame of a kart's star. A human's own star is music, which the game keeps for players 1-4 only (83C74), and the star sound that
     * others hear is left out for every human. Karts 5-8 had neither: theirs is the one that others hear, next to a listener like their other sounds. */
    void Star(u8* kartSound, void (*orig)(u8*));
    /* 76CD4: the game fades a listener out when its player is through. Players 5-8 are heard through the same four: they go to one that is still
     * on, and the last one stays on until they are through as well. */
    void MuteListener(u8* listeners, s32 kart, u32 frames, void (*orig)(u8*, s32, u32));

    bool InRange(u8* source, bool (*orig)(u8*));   /* A689C: is a listener near enough for this object to sound at all? */
    /* 75A0E8, once per calc and listener for every sound that has a place (+0x20, a 3 x 4 matrix) and isn't a player's own kart's: how loud and from where that listener hears it */
    using HearFromFn = u32 (*)(u8* voice, u8* result, u8* listener, u32 index, u32 arg, u32* why);
    u32 HearFrom(u8* voice, u8* result, u8* listener, u32 index, u32 arg, u32* why, HearFromFn orig);

    /* for the log, a few times a race: what karts 0 and 4-7 have started, and what became of the voices (players 5-6 silent on semsem's console) */
    void Started(void* user, bool sounding);
    void VoicesUpdated(u8* voices, void (*orig)(u8*, u32), u32 arg);
    void VoiceRefused();
    void Report(u8* mgr);
}
