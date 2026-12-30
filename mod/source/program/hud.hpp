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
    /* hudcol58: while an extra page is created, the HUD colour index (420D18) it should get instead of its partner's: 5 / 6 (red / blue team
     * frames) for players 5 and 6, else 0 (keep the game's). */
    s32 ColourOverride();
    /* UI page show / hide (724464 / 724484): mirrored onto the extra page of a RaceView page. */
    void OnShow(u8* page, s32 arg);
    void OnHide(u8* page, s32 arg);
    /*
     * Players 5-8's HUD and FINISH pages stay in state 2 (opening); players 1-4's are in 4 while they race. The "Are you sure you want to quit?" dialog after a race
     * waits until all pages before it are in 4 or 5: it never came (0.13.0-beta.5 and older, every race with 5-8 players). For that question they are in 4, too.
     */
    struct PagesSettled {
        explicit PagesSettled(u8* mgr);
        ~PagesSettled();
        u8* pages[8] = {};
    };
    void OnInputFree(u8* mgr, s32 id, s32 to, bool free);

    /*
     * Every frame for shared view v (share::BeforeSyncCameras): `half` 1 = player v+5's half, `draw` false on
     * blank58's hidden frames, `active` false while the view isn't on its kart camera. Returns whether view v
     * has an extra HUD page (then its 2D layer should follow the half).
     */
    bool PerFrame(s32 v, u32 half, bool draw, bool active);

    /*
     * layers58 (8 real views): player v+5's HUD page drawn every frame next to player v+1's: moved to the full-screen race HUD
     * layer (its draw table entry) with its root pane scaled / moved into player v+5's cell (xf = scale x, y relative to the
     * pane's own, translate x, y in layout units). Returns false (and gives the page its own layer back) when not racing.
     */
    bool Split(s32 v, bool active, const f32 (&extra)[4]);

    /* layers58: the UI page layer player v+5's HUD page is opened on (the race HUD page's, drawn by the full-screen race HUD 2D layer),
     * and the race HUD page's layer; -1 if there is no race page. */
    s32 ExtraLayerId(s32 v);
    s32 RaceLayerId();

    /*
     * The minimap: a player's icon has a ring in the player's colour (pane P_ColorBG_00, icon +0xE0), shown for human racers only (50A644);
     * players 5-8's karts are CPU racers. Its colour comes from RowHighlight like the results row's; MapIconsTick tints players 7 / 8's.
     */
    void AfterMapIconReset(u8* icon);
    void OnSceneClose(u8* scene);   /* before a UI scene destroys its pages */
    void MapIconsTick();
    /* Switch 2's minimap with 5-8 players: two thirds of the 4-player one, about the screen centre (same course in both, xyrQfoJ_hqw 2:10) */
    void AfterMapParams(u8* page);

    /*
     * grid58 (5-7 players): the 4-way vertical divider (P_Partition_y; _x is the horizontal one) runs down the
     * screen centre, through a view in every centred layout except 8 players, so it is hidden. Every frame of
     * a live race.
     */
    void GridDividers(s32 cols, s32 players);
    /* grid58: Switch 2's HUD sides per column (item box, place, coins / lap) on every player's RaceView page. Every frame of a live race. */
    void GridSides(s32 cols, s32 players, bool spare);
    /* its item box has the small second slot on the outer side: right in the right half of the 4-column grid. -1: the game's choice */
    s32 ItemBoxOnRight(s32 kart);
    /* Results / ranking rows: racers 4..7 (players 5-8's karts) get a player highlight instead of the CPU's. */
    u32 RowHighlight(s32 racer, u32 frame, bool mapIcon);
    /*
     * The race page's code handles five view objects by name; these do the same for players 5-8's: the frame update (finish: goal sound,
     * item box and counters out), the end of the HUD before the results, "everyone finished", the last lap's music, Renegade Roundup's sides.
     */
    void WithExtras(u8* obj, void (*fn)(u8*));                    /* obj the first one: fn for players 5-8's */
    void AfterViewObjUpdate(u8* obj, void (*update)(u8*));
    void RacePageCalc(u8* page, void (*orig)(u8*));
    void AfterRoundup(u8* page, bool show);
    void AfterShowHud(bool show);   /* the pause hides / shows every HUD part of players 1-4's pages: 5-8's too */
    /* the RaceViewFront pages ("FINISH!"): players 5-8's take their own view object; the root part is kept to fit it into the cell */
    void FrontCreate(u8* page, void (*orig)(u8*));
    void FrontBuilt(u8* part, u8* obj);
    /* grid58: the side of a battle score's message ("You hit ..."); the game goes by the view index, even = right of the number. */
    u8 BtMessageSide(u8* part, u8 left);
    void AfterRowSet(u8* row, s32 racer);
    void RowsTick();
    /* hwtest: times a player's item box disagreed with what they hold for half a second (until they finish); players 5-8's HUD pages that are up */
    u32 SlotDisagreements();
    s32 ExtraPagesUp();
    /* views58 / grid58: view v's HUD layer is fitted into a cell nx x ny of the quadrant its pages were built for; elements keep
     * their shape (inverse squeeze per element, like Split). Every frame the layer follows the cell. */
    void KeepShape(s32 v, f32 nx, f32 ny);
}
