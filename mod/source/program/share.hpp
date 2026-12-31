#pragma once

#include <common.hpp>

/*
 * Shared quadrants (`views58`): with 5-8 players, quadrant v shows player v+1 (kart v) in its left half
 * and player v+5 (kart v+4) in its right half, for every v below the number of extra players. The
 * 4-way split draws every view on every shown frame while the scene changes every other frame (run 11),
 * so each shared view alternates between the two karts every shown frame: both halves get ~30 new
 * pictures a second at the 4-player GPU cost. See docs/DESIGN-8VIEWS.md.
 */
namespace mk8p::share {
    /* Once per shown frame (SystemTask::invokeDrawTV). */
    void OnDrawTV();
    /* layers58: after the render layer manager made its layers (3CA44C): four more 3D layers for players 5-8. */
    void CreateExtraLayers(u8* re);
    bool LayersMode();
    /* spare58: 5 / 7 players in wide mode get Switch 2's spare cell (bottom right, the leader's camera); the bottom row isn't centred */
    bool SpareCell();
    /* layers58: one of the four extra 3D layers. */
    bool ExtraLayersReady();
    bool IsExtraLayer(u8* layer);
    void InstallPodiumHooks();   /* podium8: the menu presenter's per-player calls drop players 5-8 */
    /*
     * podium58: the podium kart of player 5+v stands on kart v's platform, turning with it (instead of its UI controller's update, which can't
     * run: its player is -1). What 14824C does for players 1-4's karts: pose the unit; `model` = the update's third argument.
     * ParkKart: a kart whose player isn't in the game goes where the menu parks karts 1-4 (left at the scene's origin, on in every view, it
     * showed behind the rules page).
     */
    void PodiumReact(s32 v, bool on = true);   /* player 5 + v's character waves and speaks (the player has picked) */
    void PlatformKart(s32 v, u8* kartV, u8* unit, u64 model);
    void ParkKart(s32 v, u8* unit);
    void NewKartDirector(bool menu8);   /* podium58: a kart director was built; the menu's 8-kart one? */
    /* autodrive58 (testing): per KartDirector::calcAI, the players' karts get the game's auto drive ~15 s in */
    void AutoDriveAll(u8* director, bool newRace);
    /* podium8: Kart::playerInfo for menu kart 4-7: player k-4's record with player k+1's character and parts */
    u8* PodiumPlayerInfo(s32 kart);
    /* is this kart of the character screen waiting for its files (state 4)? done with loading, its old set torn down (state 3)? */
    bool MenuKartWaiting(s32 kart);
    bool MenuKartIdle(s32 kart);
    /* layers58: the kart extra layer k follows in a race (the leader in the spare cell), or -1; `eye` = its camera's eye, then its target */
    s32 ExtraTarget(s32 k, const f32*& eye);
    /* view v's camera, players 1-4: position, look-at point, up; nullptr outside a race */
    const f32* ViewCamera(s32 v);
    /* Whether this is view 0's 2D layer, and the rect of extra layer k (nullptr while hidden). */
    bool IsFirstLayer2D(const u8* layer);
    const f32* ExtraRect(s32 k);
    u8* ExtraLayer(s32 k);   /* layers58: extra 3D layer k (scene view 4 + k) while it is shown, else nullptr */

    /* layers58: an extra layer is visible (placed on a player 5-8 cell). */
    bool ExtraShown();
    void BindExtraLayers(u8* scene);
    u32 ShownFrames();

    /* Is render slot / view entry `v` (0-3) shared with player v+5 in this race? */
    bool Shared(s32 v);

    /* Before applyLayout writes the slot rects: shared quadrants become their left halves (3D and HUD). */
    void BeforeApplyLayout(u8* re);
    /* Every logic frame, before syncCameras: shared slots' 3D layers take the half of this frame. */
    void BeforeSyncCameras(u8* re);
    /* After the camera manager's per-frame update: right-half frames get kart v+4's camera in view v. */
    void AfterCameraCalc(u8* camMgr);
    void KartVisible(u8* kart, bool on, bool shadow, bool ownToo);   /* after the game's own for views 0-3 */
    void KartOpacity(u8* unit, f32 mine, f32 others);
    void LapObjects(u8* mgr, bool fresh);   /* after the game's own update for views 0-3 */
    /* Every race logic frame (KartCalcAI): pairing clock, `bind58` rebinding and `hudalt` view-entry switching. */
    void BeforeRaceFrame(bool newRace);
    /* Plus on controllers 5-8: shift the frame pairs by one (if the halves flicker between two karts). */
    void TogglePhase(s32 player);
    /* Minus on controllers 5-8: switch blank58 on / off (starts on with the `blank58` flag). */
    void ToggleBlank(s32 player);
    /* ClipMgr::calc (noclip58): shared views report no target racer while it runs on this thread. */
    void BeforeClipCalc();
    void AfterClipCalc();
    bool NoClipFor(u32 view);
    /* The view configuration (sys+0x7F8), seen when the game fills it for a race (hudalt). */
    void SetViewConfig(u8* cfg);

    /* Is the mod calling bindViews itself (callers skip logging then)? */
    bool InOwnBind();
    /* For camprobe: half used by the last camera update, and frames where camera and rect disagreed. */
    u32 LastCameraHalf();
    u32 Mismatches();
    /* CameraMgr::calc calls (camprobe compares the rate with shown frames). */
    u32 CameraCalcs();
    /* frametrace: the pairing clock and the half view 0's 3D layer got at the last syncCameras. */
    u32 PairClock();
    u32 LastRectHalf();
    /* frametrace: slot 0's 3D layer (nullptr outside the shared layout). */
    u8* TraceLayer();
    /* wait58: the game's "race over?" answer (86D17C) also waits for players 5-8 to finish (within the game's time limit). */
    bool RaceOver(bool over);
    bool Finished(s32 k);   /* racer k (the players come first) is through */
}
