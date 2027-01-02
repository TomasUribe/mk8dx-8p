#pragma once

#include <common.hpp>

/*
 * realspeed: the game's speed doesn't follow the frame rate. The game does one logic step per picture (procFrame A8475C: draw, calc, wait for
 * the screen), so at 50 pictures a second it runs at 5/6 speed. Here a clock counts the logic steps that real time is owed; when a picture took
 * too long, the missing steps run right before the next one, without preparing a picture for them. See pace.cpp.
 */
namespace mk8p::pace {
    void Install();            /* realspeed, or fpscap= (testing) */
    void OnRaceStep();         /* the race logic ran (KartDirector::CalcAI) */
    bool CatchingUp();         /* in a step without a picture */
    void LatePause(u8* race);  /* after the menus' update: a pause asked for in such a step */
    /* around SystemTask::calcFrame: effects and model animations get the time of all steps since the last picture */
    void BeforePicture(u8* task);
    void AfterPicture(u8* task);
    /* calcprof: the time of a part of the mod's own work on the game's main thread (listed under its id) */
    struct Part {
        explicit Part(u32 id);
        ~Part();
        bool on;
    };
    /* calcprof: the time of a 3D layer's drawing pass, per view and per core */
    struct Pass {
        Pass(s32 view, u32 pass);
        ~Pass();
        s32 view;
        u32 pass;
        u64 from;
    };
}
