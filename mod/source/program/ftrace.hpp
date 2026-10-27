#pragma once

#include <common.hpp>

/*
 * `frametrace` probe: which thread runs the game's calc, camera, draw and gate steps, in which order and
 * how far apart, recorded per event in short windows (once the race runs, after every unpause, and later
 * in the race). A full window is written to the log during the next pause (or at the next race), so the
 * writing doesn't disturb the frames it measures.
 *
 * Runs 13-14: views58's frame pairs were a frame off at race start or after a pause, and right after
 * another pause; the windows should show what differs between the two.
 */
namespace mk8p::ftrace {
    enum Event : u8 {
        RaceFrame   = 'R',  /* KartCalcAI (race logic), value = race frame */
        CamCalc     = 'C',  /* after CameraMgr::calc, value = camera half applied */
        SyncCams    = 'S',  /* RenderEngine::syncCameras, value = view 0's rect half */
        DrawBegin   = 'B',  /* invokeDrawTV, value = camera half | rect half << 1 at that moment */
        DrawEnd     = 'E',  /* value = drawn */
        CalcBegin   = 'F',  /* SystemTask::calcFrame */
        CalcEnd     = 'f',
        FrameCalc   = 'M',  /* gsys frame calc, value = frame counter afterwards */
        CalcCommand = 'G',  /* gsys calcCommand */
        DrawGate    = 'D',  /* gsys draw gate, value = drawn */
        Clip        = 'L',  /* ClipMgr::calc */
        Toggle      = 'P',  /* Minus / Plus on controllers 5-8 */
        SysFlags    = 'X',  /* after the frame calc: gsys sys+0x1B8 flag word, low 16 bits (bits 0x100 / 0x200 / 0x4000: frame-in-flight?) */
        RenderFlags0 = 'Y', /* renderer 0's flags (+0xCB0), low 16 bits */
        RenderFlags1 = 'Z', /* renderer 1's flags */
        LayerState  = 'V',  /* after the frame calc: slot 0's 3D layer flags (+0x78) | draw-list bits (+0x82) << 8 */
    };

    bool On();
    void Record(Event e, u32 value);
    /* Race logic thread, every race frame (after share::BeforeRaceFrame). */
    void OnRaceFrame(bool newRace);
    /* Every syncCameras call (also while paused): writes the window out once the race is paused. */
    void OnSync();
    void OnFrameCalc(u8* sys);
    void OnDrawGate(bool drawn);
    void OnCalcFrame(bool begin);
    void OnCalcCommand();
    /* Plus on controllers 5-8: open a window (the pairing just changed, so runs get both pairings). */
    void OnPairShift();

    /* Calls since boot, for camprobe. */
    struct Counts {
        u32 calcFrames, frameCalcs, calcCommands, gatesDrawn, gatesSkipped;
    };
    Counts Get();
}
