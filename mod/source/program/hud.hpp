#pragma once

#include <common.hpp>

/*
 * `hud58`: a race HUD (rank, item box, coins / lap, alarms) for players 5-8 in the shared quarters.
 *
 * Each 4-player HUD is a RaceView page (UI page id 0x65 + view) built in its onCreate (547D20) from one of
 * the Race page's view objects (54FCC4, list at racePage+0x350, 5 slots): the parts read their kart from
 * the object (+0xF4) and the Race page drives them through it (events go to every object whose +0xF4 is the
 * kart, 5355D8). For every shared view v this adds a view object for kart v+4 to that list and opens one
 * more RaceView page for it under a free page id from the online / local-wireless / trial range (63..100,
 * picked per race). Both pages run every frame; per frame only one of them has its layout's root pane
 * visible: player v+1's on its own frames, player v+5's on that player's, neither on blank58's hidden frames
 * (run 19: the UI draw table, mgr+0x40[id], doesn't decide what is drawn). See docs/DESIGN-8VIEWS.md "HUD".
 */
namespace mk8p::hud {
    /* After the Race page built its 5 view objects (5326DC). */
    void AfterViewList(u8* racePage);
    /* After the race scene opened its UI pages (406870): opens the extra RaceView pages. */
    void AfterUiSetup(u8* scene);
    /* RaceView onCreate (547D20): returns the view an extra page is for, else -1. */
    s32 BeforeCreate(u8* page);
    void AfterCreate(u8* page, s32 view);
    /* View -> view object index (86EB84) while an extra page is created, else -1. */
    s32 SlotOverride();
    /* UI page show / hide (724464 / 724484): mirrored onto the extra page of a RaceView page. */
    void OnShow(u8* page, s32 arg);
    void OnHide(u8* page, s32 arg);

    /*
     * Every frame for shared view v (share::BeforeSyncCameras): `half` 1 = player v+5's half, `draw` false on
     * blank58's hidden frames, `active` false while the view isn't on its kart camera. Returns whether view v
     * has an extra HUD page (then its 2D layer should follow the half).
     */
    bool PerFrame(s32 v, u32 half, bool draw, bool active);

    /*
     * grid58 with 3 columns (5-6 players): the 4-way vertical divider (P_Partition_y; run 19: _x is the
 * horizontal one, 1280 x 2 at the centre) would cut through the
     * middle column. With 5 players it is moved and stretched over the spare cell (bottom right, a black
     * filler); with 6 it is hidden. `cols` = grid columns, `players` = players in the race. Every frame.
     */
    void GridDividers(s32 cols, s32 players);
}
