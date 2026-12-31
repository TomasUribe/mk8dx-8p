#pragma once

#include <common.hpp>

/*
 * `sel8`: an 8-panel character / kart select screen like the Switch 2's (left column P1 P3 P5 P7, right P2 P4 P6 P8).
 *
 * The Switch 1 screens have four player panels: name banners and part strips in the Lyt_CharaPartsM2 page (id 22, layout
 * mn_CharaKartSlct_Multi) and four 3D podiums drawn through the render engine's four slots (layout 3, rects 8-11, one quadrant
 * each). Step 1 (this file): a second copy of page 22 for players 5-8, opened next to the original (like hud58's extra RaceView
 * pages), both squeezed into half the screen height so the eight banners sit in four rows per side.
 */
namespace mk8p::selscreen {
    bool On();
    f32 RowStep2();   /* two player rows apart, layout units: players 5-8's rows from players 1-4's */
    /* After the menu scene opened a UI page (8B3CB0). */
    void AfterOpen(u8* scene, s32 id, s32 layer);
    /* Before page 22's setup (4BE8D0) builds its panels: the copy gets page 22's kind (the layout choice). */
    void BeforePanelsCreate(u8* page);
    /* Page shown / hidden (724464 / 724484): mirrored onto the copy. */
    void OnShow(u8* page, s32 arg);
    void OnHide(u8* page, s32 arg);
    /* Every frame (render engine syncCameras, also in menus). */
    void PerFrame(u8* re);
    /* dual8: instance B of the select flow (page 46's copy) and its pages. */
    bool IsB(u8* flow);
    bool InB();
    bool IsBPage(u8* page);   /* one of instance B's page copies (not the panels page) */
    void OnSceneClose(u8* scene);
    void ForgetPages();
    s32 Phase();
    /* Page::transition gate for the two select flows (true = skip it this frame) */
    bool HoldTransition(u8* self, u8* target, uintptr_t caller);   /* B's context is switched in */
    void EnterB();   /* switch the context to instance B (page table, picks, pads) around its calc */
    void ExitB();
    void TintPauseCursor(s32 slot);   /* each frame of a pause by player 5 + slot; -1: player 1's again */
    bool IsBList(u8* page);     /* one of players 5-8's colour lists */
    void AfterPlaceCursors(u8* grid);   /* after a grid placed its cursors (8B01EC) */
    void BeforeSceneUpdate();   /* before each scene page update */
    void UpdateB(u8* scene);   /* after each scene page update: B's pages tick in B's context */
    /* sel58 round 2 starts or ends: live and frozen panel pages trade places. */
    void Swap();
    /* dual8: player 5+k's current character / body / tire / glider (B's copy of the race settings' pick tables), false when unknown */
    s32 BColumn(s32 k);   /* the parts column player 5+k is on: 0 body, 1 tires, 2 glider; -1 not choosing parts */
    bool BPartsReady(s32 k);   /* player 5+k's kart is chosen ("Ready!") */
    u32 BColour(s32 k, u32 chara);   /* the colour player 5+k has for that character (0 = the first, or it has none) */
    u32 PressSerial(s32 k);    /* goes up with every new button press of player 5 + k on these screens */
    /* B's flows activate the panels (page 22, in their context players 5-8's copy) with another order than the mod did, and the game's own check only
     * finds a page up to that place in the list: the copy was in it twice, drawn twice (too dense) and ticked twice, and one entry stayed behind. */
    bool ActiveInB(u8* mgr, s32 id);
    bool IsPanelsB(u8* page);   /* players 5-8's banners and part strips */
    bool BPick(s32 k, u32& chara, u32& body, u32& tire, u32& glider);
    /* dual8: the parts icon holder's commit (40C29C): players 5-8's characters' colour icons are requested too (only players 1-4's were) */
    void IconHeapSize(u32& size, u32& list);   /* room for eight players' parts icons, if the game's memory has it */
    void BeforeIconCommit(u8* holder);
    u32 EmptyBoxes();   /* parts pictures of players 5-8 that were not loaded, since the start */
    /* probe: log the pane tree of UI page `id` */
    void DumpPageTree(u32 id);
}
