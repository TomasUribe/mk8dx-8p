#pragma once

#include <common.hpp>

/*
 * Offsets into MK8DX `main` (memory offsets, i.e. text starts at 0).
 * Only valid for update v23 (v1507328), main build id 158C0C7399AABD7BF83795C2EF3484C7.
 * Every site lists the instruction word we expect there; the mod verifies all of them
 * before touching anything, so another game version just leaves the mod inert.
 * How each site was found: docs/FINDINGS.md and docs/RE-NOTES.md.
 */
namespace mk8p::game {

    struct Site {
        const char* name;
        uintptr_t offset;
        u32 expected;
    };

    /* TitleSelect page event handler: (this, event*). event: +0x08 button id, +0x28 event type (2 = decide). */
    constexpr Site TitleSelectOnEvent   { "TitleSelect::onEvent",     0x4D92E8, 0xD105C3FF };
    /* Decide on ids 0x17..0x1A (5-8 players): `sub w8,w8,#0x17; cmp w8,#3; b.hi normal` -> Switch 2 dialog. */
    constexpr Site Switch2GateSub       { "gate: sub w8,w8,#0x17",    0x4D9460, 0x51005D08 };
    constexpr Site Switch2GateCmp       { "gate: cmp w8,#3",          0x4D9464, 0x71000D1F };
    constexpr Site Switch2GateBranch    { "gate: b.hi normal",        0x4D9468, 0x54001708 };
    constexpr uintptr_t Switch2GateNormalPath = 0x4D9748;
    /* Player-count handler: `cmp w21,#4; b.gt skip_split_setup` (5-8 skip the split-mode write). */
    constexpr Site SplitSetupCmp        { "split: cmp w21,#4",        0x4D9894, 0x710012BF };
    /*
     * With 3 or more views the game draws each one only every other frame: AFECC8 gives every view a mode per frame, 2 = draw it and keep a copy
     * (AFEE4C, this branch: any other mode returns), 1 = show the copy (AFED3C). Without a copy the mode is always 2, so leaving always = a new
     * picture of every view in every frame. The place was found by Palawizard (mk8dx-60fps-splitscreen, MIT).
     */
    constexpr Site ViewKeepBranch       { "view copy: b.ne return",   0xAFEE98, 0x54000FE1 };
    constexpr uintptr_t ViewKeepReturn = 0xAFF094;
    /* The scene's copies (+0x4220): one entry a view, whose turn is the frame number modulo the period (2 with 3-4 views) it is drawn at; -1: always. */
    constexpr ptrdiff_t SceneKeepCount  = 0x4228;
    constexpr ptrdiff_t SceneKeepViews  = 0x4230;
    constexpr ptrdiff_t SceneKeepPeriod = 0x4239;
    constexpr ptrdiff_t KeepViewSize    = 0x410;
    constexpr ptrdiff_t KeepViewTurn    = 0x409;
    constexpr Site SplitSetupBranch     { "split: b.gt skip",         0x4D9898, 0x5400048C };
    /* `str w21, [x8, #0x1fa4]`: local player count into the race settings (x8). Split mode is at +0x1fa8. */
    constexpr Site StorePlayerCount     { "store player count",       0x4D99A8, 0xB91FA515 };
    constexpr ptrdiff_t SettingsPlayerCount = 0x1FA4;
    constexpr ptrdiff_t SettingsSplitMode   = 0x1FA8;
    /* Local player manager setup: (mgr, count, bool, bool). Iterates up to 12 player slots. */
    constexpr Site PlayerMgrSetup       { "PlayerMgr::setup",         0x869180, 0xF81C0FF7 };
    /* The renderer's temporary textures (gpupool.cpp): allocate (pool, context, heap, name, format, kind, width, height, ...). */
    constexpr Site TextureSlotAlloc     { "texture slot alloc",       0x6290BC, 0xD101C3FF };
    constexpr Site GraphicsDriverInit   { "graphics driver init",     0x6044A8, 0xA9BE4FF4 };
    constexpr ptrdiff_t GpuManagerRef = 0x1308210;    /* -> a pointer to the manager of the texture and sampler slots */
    /* UI page transition: (this, target page). */
    constexpr Site PageTransition       { "Page::transition",         0x8BA5FC, 0xB940E808 };

    /*
     * GetFreeController(owner, playerIndex): picks the first controller object (ids 0-3 only)
     * not held by another player, else returns NULL. Only caller: Player::setState (864FCC),
     * which then does `strb [ctrl+0x394]` via 7CE99C - the run-1 crash for player 5.
     */
    constexpr Site GetFreeController    { "GetFreeController",        0x86A594, 0xAA1F03E9 };
    /* Returns the global controller manager (its PtrArray of controllers at +0x50). */
    constexpr Site GetControllerMgr     { "GetControllerMgr",         0x8ACE0C, 0xA9BF7BFD };

    /* Layouts (sead::PtrArray: s32 size, s32 capacity, T** ptrs). */
    constexpr ptrdiff_t PlayerMgrPlayers  = 0x50;  /* PlayerMgr: 16 players */
    constexpr ptrdiff_t PlayerController  = 0x200; /* Player: held controller object */
    constexpr ptrdiff_t PlayerIndex       = 0x48;  /* Player: index in PlayerMgr */
    constexpr ptrdiff_t CtrlMgrControllers = 0x50; /* controller manager: controller objects */
    constexpr ptrdiff_t ControllerSlot    = 0x768; /* controller: its id (0-3 in the stock game) */
    constexpr int MaxPlayers = 16;

    /*
     * KartDirector::CalcAI(director): per frame, queues AI work for every kart where
     * KartIsHumanOrRemote(kart) is false. Karts: s32 count at +0xC0, Kart** at +0xC8.
     */
    constexpr Site KartCalcAI           { "KartDirector::CalcAI",     0x13FA00, 0xD10103FF };
    /* true if kart->[0x38]->[8] == 2 (remote?) or kart->info(+0x8)->[0xD3] == 0 (not a CPU). */
    constexpr Site KartIsHumanOrRemote  { "Kart::isHumanOrRemote",    0x16DCA0, 0xF9401C08 };
    /* Kart::setCpu(kart, flag) (vtable 11BA6D8 thunk 142140): returns if unit+0xD2 is set, else ends a Bullet Bill (176054),
     * sets unit+0xD2 / +0xD3 (1730AC) and resets the kart's CPU driver (kart+0x18, 71570) so the AI drives it from where it is. */
    /* Result / ranking row highlight (racer index -> frame of the row's RaceHilightChange animation): 0 = CPU, 1..4 = local player 1-4
     * (86593C's player index + 1), 6..9 = team colours. Called from the race results (520600) and two ranking lists (505460, 50B008). */
    constexpr Site RowHighlight         { "rowHighlight(racer)",      0x420DA0, 0xD10103FF };
    /* DriverUnit::setCpu(unit, on) (1730AC): +0xD2 = +0xD3 = on; off restores +0xE7 from +0xE8. */
    constexpr Site DriverUnitSetCpu     { "DriverUnit::setCpu",       0x1730AC, 0x12000028 };
    /*
     * Race over? (86D17C, vtable +0xC8 of the race's sequence object, asked every frame while racing): past 9:59.999 always; else every
     * racer whose race-info type (+0x44) is 0 or 2 must have finished (racer state (7E7434(4)+0x1B0 -> +0x218 -> +0x68)[i] +0x3C bit 2).
     * Players 5-8's racers are type 1, so the race used to end without them (emulator, autodrive14).
     */
    /*
     * A scene's racer states (scene state +0x218; 600-byte objects, pointers at +0x68, count +0x60; rank +0x40, 13D778's karts read +0x50): its
     * init 86D918 (through the calculator group init 4DD78, before the kart director's 13D778 in the same loop) makes one per racer (86F7BC()
     * +0x180). The menu's (class vtable below) has 4: the driver unit update (182C14) of a kart 5-8 reads past the array.
     */
    constexpr Site CalcGroupInit        { "CalcGroup::init",          0x4DD78, 0xA9BD57F6 };
    constexpr Site KartAIInit           { "scene +0x240 part init",   0x2A9C,  0xD10443FF };
    constexpr Site RacerSlotsInit       { "scene +0x228 part init",   0xCEFB4, 0xA9BD57F6 };
    constexpr uintptr_t MenuRacersVtable  = 0x1260DD8;
    constexpr Site RaceOver             { "RaceSequence::isOver",     0x86D17C, 0xF81E0FF3 };
    constexpr Site KartSetCpu           { "Kart::setCpu",             0x16D9AC, 0xF81D0FF5 };
    constexpr ptrdiff_t DirectorKartCount = 0xC0;
    constexpr ptrdiff_t DirectorKarts     = 0xC8;
    constexpr ptrdiff_t KartInfo          = 0x08;
    constexpr ptrdiff_t KartInfoIsCpu     = 0xD3;
    constexpr ptrdiff_t KartIndex         = 0x40;  /* 0..11 */

    /*
     * Driver unit (= kart->info). Every frame the input struct at +0x170 is cleared and one source
     * fills it via vtable+0x20: +0x10 human pad (class vtable 11BADB0, fill 179940), +0x18 AI
     * (when +0xD3), +0x20 ghost/replay (when +0xE7). The human fill gets its controller through
     * 8ACF8C(kart index) -> controller index (-1 = none) and 8ACF3C(index) -> controller object, then
     * copies the controller's action flags (+0x114) into input+0x0 bits.
     */
    constexpr ptrdiff_t UnitInput         = 0x170;
    constexpr ptrdiff_t UnitHumanSource   = 0x10;
    constexpr ptrdiff_t HumanSourceUnit   = 0x10;  /* human source -> its unit */
    /* Human source fill(src, input): vtable 11BADB0 slot +0x20. */
    constexpr Site HumanFill            { "HumanSource::fill",        0x179940, 0xA9BE4FF4 };
    constexpr ptrdiff_t CtrlActionFlags   = 0x114;
    constexpr ptrdiff_t CtrlFlags8        = 0x8;
    constexpr ptrdiff_t CtrlStickX        = 0x120; /* f32, -1..1 */
    constexpr ptrdiff_t CtrlStickY        = 0x124; /* f32, -1..1 */
    constexpr ptrdiff_t CtrlSteerMode     = 0x344; /* 1 / 2 switch on assist paths (input+5 / +6) */
    constexpr ptrdiff_t CtrlTilt          = 0x35C; /* u8: motion steering (input+4) */
    /* The human fill calls 7C8904(ctrl, &v): ctrl+0x358 = v, then ctrl->vtable[0x98](ctrl). */
    constexpr size_t CtrlBlockSize        = 0x800;

    /*
     * playerHasUsableController(slotObj, singleMode): before character select (call at 4BAA00) the
     * menu checks every local player; the controller screen opens only if one fails (or +0x9D0 is
     * set, which nothing sets in practice). Usable = player+0x200 controller, vtable+0xA0 (connected)
     * and vtable+0x80 (style allowed).
     */
    constexpr Site PlayerHasUsableController { "playerHasUsableController", 0x8BE248, 0xA9BE4FF4 };
    constexpr uintptr_t ControllerScreenCheckReturn = 0x4BAA04;

    constexpr Site KartToControllerIdx  { "kartIndex->controllerIndex", 0x8ACF8C, 0xF81E0FF3 };
    constexpr Site ControllerByIdx      { "controllerIndex->controller", 0x8ACF3C, 0xF81E0FF3 };

    /*
     * View configuration (sys+0x7F8, 0x128 B): 5 view entries of 0x18 B at +0x38:
     *   +0x00 id, +0x04 screen slot (0-3, -1), +0x08 kind (1 = racer view), +0x0C ?, +0x10 ?,
     *   +0x14 target racer = kart index the view follows.
     * +0xB0[4] screen slot -> entry, +0xCC split (0 = 1 view, 1 = 2, 2 = 4).
     * ViewFill (7E76B8) fills it at race start (one entry per local player).
     */
    constexpr Site ViewFill             { "ViewConfig::fillRace",     0x7E76B8, 0xD10283FF };
    constexpr ptrdiff_t ViewEntries       = 0x38;
    constexpr ptrdiff_t ViewEntrySize     = 0x18;
    constexpr ptrdiff_t ViewEntrySlot     = 0x04;
    constexpr ptrdiff_t ViewEntryKind     = 0x08;
    constexpr ptrdiff_t ViewEntryTarget   = 0x14;
    constexpr ptrdiff_t ViewSlotMap       = 0xB0;
    constexpr ptrdiff_t ViewSplit         = 0xCC;

    /*
     * Render engine views: ViewSetup (3CBD94) copies the view configuration into 4 screen slots
     * (+0x9BC stride 0x20: entry index, 3D layer index +0x04, 2D layer +0x08, rect index +0x14),
     * then ApplyLayout (3CD194) writes rect[slot.rect] (table +0xA38, 16 B {x0,y0,x1,y1}, 13 rects,
     * built from the screen size by 3C9E30; full screen = rect 1 at +0xA48) into each layer.
     * Quadrant rects: 4 {0,h/2,w/2,h}, 5 {w/2,h/2,w,h}, 6 {0,0,w/2,h/2}, 7 {w/2,0,w,h/2}.
     */
    constexpr Site MenuViewFill         { "ViewConfig::fill",         0x7E7950, 0xA9BD57F6 };   /* (cfg, kind*): 2 and 6 = the menu's podiums */
    constexpr s32 MenuViews4P = 2, MenuViews2P = 6;
    constexpr Site ViewSetup            { "RenderEngine::setupViews", 0x3CBD94, 0xD10103FF };
    constexpr Site ApplyLayout          { "RenderEngine::applyLayout", 0x3CD194, 0x6DBA2BEB };
    constexpr ptrdiff_t ReSlots           = 0x9BC;
    constexpr ptrdiff_t ReSlotSize        = 0x20;
    constexpr ptrdiff_t ReRects           = 0xA38;
    constexpr ptrdiff_t ReLayout          = 0xBD8;
    constexpr ptrdiff_t ReScale           = 0xBDC;  /* f32 resolution scale applied to rects */
    constexpr ptrdiff_t ReLayers3D        = 0x120;  /* PtrArray of the 3D main layers (Sub0..Sub3) */
    constexpr ptrdiff_t ReLayers2D        = 0xB8;   /* PtrArray of the 2D (HUD) layers; slot +0x08 indexes it */
    constexpr ptrdiff_t LayerRect         = 0x30;   /* gsys layer: f32 {x0,y0,x1,y1}, copied to its context each frame */
    constexpr ptrdiff_t LayerViewBlock    = 0x70;   /* gsys 3D layer: view block (aspect f32 at +0xB0, dirty u8 at +0x8) */
    constexpr ptrdiff_t Layer3DFlags      = 0xDE4;  /* gsys 3D layer: u32 flags (bit 5 checked by the pass dispatch 68D1D8; podium layers have bit 2) */
    constexpr ptrdiff_t LayerPriority     = 0x88;   /* gsys layer: s32 draw order of its nodes (calcCommand 667358 sorts them into job lists) */

    /*
     * Racer manager (sys+0x808): 12 racer configs of 0x1C B at +0x4D1C {body, tire, glider,
     * character, u16 variant, type (0 human / 1 CPU), ?}, racer id map at +0x2D8 (12 x s32).
     * Its load step (vtable method 882A1C, (mgr, phase 1-12)) applies the configs to the racer
     * infos and loads their models in every phase whose flag (table F73D50) has bit 2.
     */
    constexpr Site RacerLoadPhase       { "RacerMgr::loadPhase",      0x882A1C, 0xD10283FF };
    constexpr ptrdiff_t RacerConfigs      = 0x4D1C;
    /* Race infos (86F7BC current, 86F7D4 the one the UI reads: results 52CBC8, map icons 42027C): 12 racer records at +0x30, the
     * RacerConfig layout below; the racer manager's configs (+0x4D1C) are filled from them. */
    constexpr u32 RaceInfoCur             = 0x86F7BC;
    constexpr u32 SceneState              = 0x7E7434;   /* (4) = the 3D scene's; +0x1B0 -> its parts (+0x218 racer states, +0x238 kart director) */
    constexpr u32 RaceInfoUi              = 0x86F7D4;
    constexpr ptrdiff_t RaceInfoRacers    = 0x30;
    /* Racer entries = the PlayerMgr's 16 Player objects (8ACE28 = GetPlayerMgr; u32 count +0x50, Player* +0x58), what the race results
     * (53F9AC -> 5205CC) and rankings show; +0x208 smart steering, +0x209 auto-accelerate, +0x20C motion steering;
     * +0x4C player index (-1: CPU), +0x1A0 name, +0x21C character, +0x220 variant, +0x228 team, +0x22C kart index. */
    constexpr u32 RacerEntries            = 0x8ACE28;
    constexpr ptrdiff_t EntryName         = 0x1A0;   /* UTF-16, the character's name for every racer */
    constexpr s32 EntryNameLen            = 16;      /* u16s rewritten (32 bytes seen; the field may be longer) */
    constexpr ptrdiff_t EntryCharacter    = 0x21C;
    constexpr ptrdiff_t EntryVariant      = 0x220;
    constexpr ptrdiff_t EntryMiiKind      = 0x23C; /* s32: 1 = +0x240 holds the Mii (nn::mii::CharInfo) a driver model with a Mii character takes its head from */
    constexpr ptrdiff_t EntryMii          = 0x240;
    constexpr size_t    MiiSize           = 0x5C;
    constexpr u32 UserInfo                = 0x8ACE98;  /* -> +0x488: the user's own profile, +0x18 their Mii, +0x7C bit 0x10 it has one */
    constexpr uintptr_t EntryOfKart       = 0x86E8E4;  /* (kart index) -> entry index, -1 = none */
    constexpr Site DriverMiiEntry         { "DriverModel::ctor Mii", 0xD512C, 0xB9423D09 };   /* x8 = the racer entry (null in the menu for karts 5-8), w22 = kart */
    constexpr ptrdiff_t EntryKart         = 0x22C;
    /* kart index -> PlayerMgr player index (86E8E4: PlayerMgr+0x1CC[k]); player+0x230 = racer id. */
    constexpr uintptr_t KartToPlayer = 0x86E8E4;
    constexpr uintptr_t GetPlayerMgr = 0x8ACE28;
    constexpr ptrdiff_t PlayerRacerId = 0x230;
    constexpr ptrdiff_t RacerIdMap        = 0x2D8;
    constexpr u32 RacerLoadPhaseFlags[12] = { 0x1FE, 0x10, 0xC, 0x1, 0xC, 0x2, 0xF2, 0x82, 0xFE, 0x200, 0xF2, 0xB2 };
    /* Racer info setters (info, const RacerConfig* cfg); the load step passes cfg = &configs[slot]. */
    constexpr Site RaceSetupFinish      { "race setup: count racers", 0x86EDB4, 0xF81E0FF3 };
    /* PlayerMgr commit (the RacerEntries object): the race setup's 12 rows are written from its 16 Players (enabled, picks set, type not 4) */
    constexpr Site PlayersCommit        { "PlayerMgr::commit",        0x869A14, 0xF81B0FF9 };
    constexpr u32 PlayerSetState          = 0x864FCC;   /* (player, const s32* state) */
    constexpr u32 PlayerClearLocal        = 0x8657DC;   /* (player): what the game does to each CPU player it adds */
    constexpr ptrdiff_t EntryState        = 0x44;    /* 0 local player, 1 CPU, 2 nobody */
    constexpr ptrdiff_t EntryDisabled     = 0x50;    /* u8 */
    constexpr ptrdiff_t EntryPick         = 0x210;   /* RacerConfig (body ... type, team) */
    constexpr u32 PlayerDisable           = 0x865238;   /* (player, bool): false enables it and gives it a racer slot (+0x230) */
    constexpr Site RacerSetInfo         { "RacerInfo::set",           0x892080, 0xF81E0FF3 };
    constexpr Site RacerSetInfoLoad     { "RacerInfo::setAndLoad",    0x8920EC, 0xD10243FF };  /* + model requests */
    constexpr Site RacerSetInfoSwap     { "RacerInfo::setBuffered",   0x892338, 0xD10383FF };
    constexpr ptrdiff_t RacerConfigSize   = 0x1C;

    /*
     * Cameras. Every kart owns a kart camera (ctor 117DE8, made for all karts by the KartDirector ctor),
     * whose init (1184E4) registers it in the camera manager (= C7A48()+0x1F8) by kart index (C8F24):
     * 12 entries of 0x28 B at +0x3D0 {camera (kartCam+0x8), alternate (kartCam+0x40), kartCam+0x78,
     * u8* use-alternate (kartCam+0xCA)}. BindViews (C89CC; called from the KartDirector at 13EF00)
     * gives view v the camera of its view entry's target kart (C8F48); the bound node of view v is at
     * +0x3B0 + v*8 (node+0 = camera).
     */
    constexpr Site CamBindViews         { "CameraMgr::bindViews",     0xC89CC,  0xD101C3FF };
    constexpr uintptr_t GetCameraScene    = 0xC7A48;
    constexpr uintptr_t CamViewTarget     = 0xC8F48;  /* (mgr, view) -> target kart, -1 if none */
    constexpr ptrdiff_t CameraSceneMgr    = 0x1F8;
    constexpr ptrdiff_t CamMgrViewNodes   = 0x3B0;
    constexpr ptrdiff_t CamMgrTable       = 0x3D0;
    constexpr ptrdiff_t CamMgrTableStride = 0x28;
    /*
     * CameraMgr::calc (vtable method C8B60, every logic frame): for each view v with a bound camera
     * (top of the list at +0x78 + v*0xD0) C8D1C(mgr, v, camera): kart cameras are type 1 (camera+8), so
     * C9568 copies position / look-at / up (camera+0xC..+0x2C) and fovy (+0x30) into the view's own output
     * camera (mgr+0x5B0 + v*0x60, projection mgr+0x730 + v*0xC0) and points mgr->[0x60][v] / [0x68][v]
     * at them; then each output camera's vtable+0x20 (cam, cam+8) builds its matrix and bit 0 of
     * mgr+0xAF0 + v*4 is cleared. No blending between cameras.
     */
    constexpr Site CamMgrCalc           { "CameraMgr::calc",          0xC8B60,  0xF81E0FF3 };
    constexpr uintptr_t CamApplyView      = 0xC8D1C;  /* (mgr, view, camera) */
    constexpr ptrdiff_t CamMgrViewCams    = 0x60;     /* -> camera*[4], the views' output cameras */
    constexpr ptrdiff_t CamMgrViewProjs   = 0x68;     /* -> projection*[4] */
    constexpr ptrdiff_t CamMgrViewDirty   = 0xAF0;    /* u32[4] */
    constexpr ptrdiff_t CamMgrOutputCams  = 0x5B0;    /* the views' own output cameras, 0x60 each (C9568) */
    constexpr ptrdiff_t CamMgrOutputCamSize = 0x60;
    /* View target accessors, hooked for noclip58 (only while ClipMgr::calc runs on its thread). */
    constexpr Site CamViewRacer         { "CameraMgr::viewRacer",     0xC9380,  0xD100C3FF };  /* (mgr, v) -> racer handle */
    constexpr Site CamViewTargetSite    { "CameraMgr::viewTarget",    0xC8F48,  0xF81E0FF3 };  /* (mgr, v) -> kart index */
    /*
     * Objects that are only there on some laps (+0x8: number of laps, +0x10: {u32 count, object**} a lap, +0x18: s32[4], the lap view v shows, -1 none yet): per frame and view 0-3
     * the lap of the view's racer (racer info +0x7A); when it changes, the old lap's objects go and the new one's come, in that view (virtual +0x218: object, on, view).
     */
    constexpr Site LapObjectsCalc       { "LapObjects::calc",         0x112F5C, 0xD101C3FF };
    constexpr ptrdiff_t ObjectLapVisible  = 0x218;
    /*
     * A kart that a Boo hides: (kart, on, keep its shadow, own view too): visible in views 0-3, or off in all but its own player's (unit +0xAC: 0-3, -1 for karts 5-8); and
     * (unit, f32 own, f32 others): its opacity in its own player's view and in the others', views 0-3 only unless both are the same.
     */
    constexpr Site KartVisible          { "Kart::setVisible",         0x16D500, 0xA9BC5FF8 };
    constexpr Site KartOpacity          { "DriverUnit::setOpacity",   0x17298C, 0xFC1C0FEA };
    /*
     * (a view's camera blocks: +0xB0 count, +0xB8 blocks of 0x80; view; buffer): starts the view's blocks for a picture: field 0x17 = the view's number, 0x18 = four floats, 1
     * at the view's place. A see-through model's shader multiplies its 4 opacities (gsys_xlu_zprepass_alpha) with those, so in views 4-7 they came out as 0.
     */
    constexpr Site ViewPick             { "ViewContext::begin",       0x6FDAE4, 0xD10243FF };
    constexpr uintptr_t UniformWrite = 0x63593C;                                                       /* (block, data, field, values, first, count) */
    constexpr uintptr_t UnitViewShow = 0x173020, KartModelViewShow = 0xE0C14;                       /* (unit, on, view); (kart model, on, shadow, view) */
    constexpr uintptr_t BodyOpacity = 0x121B6C, KartModelOpacity = 0xDD984, UnitFxOpacity = 0x116F54;  /* (unit +0x50 / kart model / unit +0x70, f32, view) */
    constexpr uintptr_t SceneRoot         = 0x7E7434, RacerInfoOf = 0x800044;   /* () -> root; (racer handle) -> racer info */
    constexpr u32 InvalidRacerHandle      = 0xFFFFFFFF;  /* the u16 pair at F7337C */
    /*
     * ClipMgr::calc (112440, from 10B154): per view, the clip pattern of the ClipArea its target racer is in
     * (C9380 racer handle -> racer table +0x78, or C8F48 kart -> position -> ClipArea list 7FFB60) is applied
     * when it changes: the pattern's course objects are hidden in that view (19BF14(obj, 0, v)); -1 (no
     * target) shows every clip object, -2 (not a racer view) hides them.
     */
    constexpr Site ClipCalc             { "ClipMgr::calc",            0x112440, 0xD10203FF };
    constexpr ptrdiff_t KartCamKart       = 0xB0;   /* kart camera -> its kart (index at +0x40, unit at +0x8) */
    constexpr ptrdiff_t KartCamPoseB      = 0x20;   /* f32 x3 written at placement (11864C): kart pos + offsets */
    constexpr ptrdiff_t UnitPosition      = 0x2A8;  /* driver unit: f32 x, y, z */
    /*
     * Kart camera ctor (kartCam, kart): the camera starts active (+0xC8 = 1) unless the kart's unit has
     * +0xD2 (CPU: set from the racer config type by the unit ctor at 16FB20; 1730B4 sets +0xD2 and +0xD3
     * together) or +0xE7 (ghost). Inactive cameras are never placed or updated (run 8: karts 5-8's
     * camera position stayed at 0,0,0 while kart 5 drove).
     */
    constexpr Site KartCamCtor          { "KartCamera::ctor",         0x117DE8, 0xD101C3FF };
    constexpr ptrdiff_t KartCamActive     = 0xC8;
    constexpr ptrdiff_t UnitCpuFlag       = 0xD2;
    constexpr ptrdiff_t UnitGhostFlag     = 0xE7;
    /* RenderEngine calc, once per race logic frame (run 8: 60/s like KartCalcAI, from 3C495C). */
    constexpr Site RenderSyncCameras    { "RenderEngine::syncCameras", 0x3CC218, 0xFC1A0FE8 };
    /* (RenderEngine::draw_ 3C6A20 is a sead task vtable method; run 9: never called in races.) */
    /* gsys::SystemTask "Draw(invokeDrawTV)" (task, drawCtx): draws the TV image, once per shown frame
     * (only caller 7044D0, the "Draw(TV)" step). */
    constexpr Site InvokeDrawTV         { "SystemTask::invokeDrawTV", 0x705B4C, 0xD10483FF };

    /*
     * The frame steps around it (frametrace, 0.7.5), all static (2026-10-27):
     * - SystemTask::calcFrame (703A90, vtable E95FD0): "CalcFrame" ... "CalcCommand" (667358).
     * - gsys frame calc (666E54, from 705504 inside calcFrame): per-renderer layer calc, then
     *   `sys+0x57A`++ (u8 frame counter). sys = *(*(main+0x12FA5E0)).
     * - draw gate (66771C, from invokeDrawTV): draws when `+0x57A % +0x57B == 0`; the ctor (666740)
     *   sets the divisor +0x57B to 1 and nothing else writes it, so it draws every frame.
     */
    constexpr Site CalcFrame            { "SystemTask::calcFrame",    0x703A90, 0xD10203FF };
    constexpr Site FrameCalc            { "gsys frame calc",          0x666E54, 0xD10243FF };
    constexpr Site CalcCommand          { "gsys calcCommand",         0x667358, 0xA9BA6FFC };
    constexpr Site DrawGate             { "gsys drawTV gate",         0x66771C, 0xA9BC5FF8 };
    constexpr ptrdiff_t FrameCounter      = 0x57A;
    /* gsys layer setVisible(layer, bool) (applyLayout's 3D / 2D layers): bit 0 of the u16 flags at +0x78, under the
     * renderer's lock; the frame calc (666E54) only draws layers whose flags have bits 0-1 set (665FFC). */
    constexpr Site LayerSetVisible      { "gsys Layer::setVisible",   0x6651A8, 0xA9BE4FF4 };
    constexpr ptrdiff_t LayerFlags        = 0x78;

    /*
     * Race HUD (hud58, static RE 2026-10-27, see hud.hpp and DESIGN-8VIEWS.md "HUD").
     * - RaceScene::setupUi (406870, scene vtable): opens the Race page (id 0x69) and, per view entry v, the
     *   RaceView (0x65+v) and RaceViewFront (0x6A+v) pages: registry[id] = factory / owner, then openPage.
     * - Page registry (8BCC5C()): +8 + id*8 factory, +0x448 + id*8 owner scene; ids 0..0x87 (string table
     *   EE5434, id = index - 1). UI manager (8BDC8C()): +0x28 / +0x30 pages by id, +0x38 / +0x40 draw layer
     *   per id (u8, 0xFF = not drawn; show 724464 / hide 724484 write it).
     * - Page: +0xA0 id, +0xDC UI layer, +0xE8 page kind (RaceView: 0x65 + view).
     * - Race page view list (5326DC, from its onCreate): +0x350 count, +0x354 capacity (5, inline at +0x360),
     *   +0x358 data; objects of 0x118 bytes (54FCC4(obj, view, &viewEntry, racePage)): +0xF4 kart, +0xF8
     *   player, +0x100 slot; the RaceView builder (547F78) stores its HUD parts in it.
     * - RaceView onCreate (547D20): view object = racePage list[86EB84(kind - 0x65)] (86EB84 = viewConfig
     *   +0xB0[view]).
     */
    constexpr Site RaceViewList         { "RacePage::buildViews",     0x5326DC, 0xD10103FF };
    constexpr Site RaceUiSetup          { "RaceScene::setupUi",       0x406870, 0xD101C3FF };
    constexpr Site RaceViewCreate       { "RaceViewPage::onCreate",   0x547D20, 0xD10183FF };
    constexpr Site ViewSlot             { "viewSlot(view)",           0x86EB84, 0xF81E0FF3 };
    constexpr Site SelCalc              { "SelectFlow::calc",         0x4B99C8, 0xD10543FF };
    constexpr Site PageShow             { "UiPage::show",             0x724464, 0x39C37408 };
    constexpr Site SceneUpdate          { "UiScene::updatePages",     0x8BD6D8, 0xD105C3FF };
    /* A page's state (+0x120): 3 opening, 4 open, 5 covered, 6 closing, 7, 8 closed. (page, transition or null) */
    constexpr Site PageOpen             { "UiPage::open",             0x8BB3E0, 0xF900B001 };
    constexpr Site PageClose            { "UiPage::close",            0x8BBB40, 0xF81E0FF3 };
    constexpr Site PageTick             { "UiPage::tick",             0x8BC378, 0xF81D0FF5 };
    constexpr Site GridCursorOn         { "Grid::cursorOn",           0x8AF3F4, 0xD10303FF };
    constexpr Site SlotReady            { "Select::slotReady",        0x14A858, 0xF81E0FF3 };
    constexpr Site GridActivateAll      { "Grid::activateAll",        0x8AFDD0, 0xA9BE4FF4 };
    constexpr Site SelSetup             { "SelectFlow::setup",        0x4B74A4, 0xD10783FF };
    constexpr Site GridMoveDone         { "Grid::moveDone",           0x8AFF64, 0xB9401008 };
    constexpr Site CursorPage           { "Ui::cursorPage",           0x8BF228, 0xF81E0FF3 };
    constexpr Site GridPlaceCursors     { "Grid::placeCursors",       0x8B01EC, 0xF81E0FF3 };
    constexpr Site GridDecide           { "Grid::decide",             0x8AFFA4, 0xF81D0FF5 };
    constexpr Site LocalSlotGet         { "LocalSlot::get",           0x8BF158, 0xF81E0FF3 };
    constexpr Site TriggerSlot          { "Trigger::slot",            0x8B4174, 0xD101C3FF };
    constexpr Site CellDecide           { "Cell::decide",             0x435BA0, 0xD100C3FF };
    constexpr Site PartsFillReels       { "PartsFlow::fillReels",     0x4C0490, 0xD10203FF };
    constexpr Site CellUndecide         { "Flow::cellUndecide",       0x8BA814, 0xF940D808 };
    constexpr Site ReadyPlateFold       { "ReadyPlate::fold",         0x47A290, 0xA9BE4FF4 };   /* (the "Ready!" plate of a parts window) */
    constexpr Site PartsNamePlate       { "PartsFlow::namePlate",     0x4C1FE0, 0xD10143FF };   /* (flow, slot, column: body / tire / glider) */
    constexpr Site SceneClose           { "UiScene::closePages",      0x8B3B3C, 0xD10143FF };
    constexpr Site UiClosePage          { "UiMgr::closePage",         0x7261C8, 0xF9401809 };
    constexpr Site RenderMakeLayers     { "RenderLayerMgr::makeLayers", 0x3CA44C, 0xD10303FF };
    constexpr Site RenderBindScene      { "RenderLayerMgr::bindScene", 0x3CCE58, 0xA9BE4FF4 };
    constexpr Site SceneInit            { "ModelScene::init",          0x6A8FEC, 0xA9BA6FFC };
    constexpr Site ModelViewAlloc       { "Model::allocViews",         0x6DB72C, 0xFC190FE8 };
    constexpr Site ModelCreate          { "Model::create",             0x69BB0C, 0xA9BA6FFC };
    constexpr Site ModelViewBlock       { "Model::makeViewBlock",      0x6DB638, 0xD10143FF };
    /*
     * Model::buildDrawLists(model, entries) (virtual, vtables DDB118 / 12B9BD0): per entry (0x30 B, list ends at a null queue) the queue
     * pointer is at +0x20 and the queue's first u16 is the model view slot the model indexes (items at model[0xC] + slot * 0x58). layers58
     * keeps models at 4 slots: scene views 4-7 (the extra layers') borrow slots 0-3 here.
     */
    constexpr Site ModelDrawLists       { "Model::buildDrawLists",     0x6E131C, 0xD10303FF };
    constexpr Site Layer3DPriority      { "Layer3D::updatePriority",   0x68D474, 0x39779008 };
    /*
     * agl DisplayList begin(record pool, ctx, name, s32 key) -> index: every step of a layer is recorded into its own command list, on
     * whichever core runs the layer's job; the renderer sorts the lists by key (684590, comparator 684A64) and submits them in that order.
     * key = 0xFFFF + layer id * 0x102 + step (680F2C); 0 = the renderer's begin, 0x201FF = its end.
     */
    constexpr Site RecordBegin          { "agl::DisplayList::begin",   0x684FA4, 0xD10203FF };
    constexpr Site Layer3DPass          { "gsys::Layer3D::pass",       0x68D1D8, 0xA9BE4FF4 };   /* (layer, passInfo: u32 pass at +0) */
    constexpr Site SceneJobCalc         { "ModelScene::jobCalc",       0x7210F0, 0xD101C3FF };
    constexpr Site ModelViewCalc        { "Model::viewCalc",           0x6E2430, 0xFC190FE8 };
    constexpr Site DirectorInit         { "KartDirector::init",        0x13D778, 0xD10303FF };
    constexpr Site HeapCreate           { "sead::ExpHeap::create",     0x605128, 0x120000A5 };
    constexpr Site KartPlayerInfo       { "Kart::playerInfo",          0x89FC4C, 0xF81E0FF3 };
    constexpr Site KartViewVis          { "Kart::setModelViewVisible", 0x173448, 0x6DBB2BEB };
    constexpr Site RecordDriverSeLoad   { "RacerRecord::loadDriverSe", 0x89708C, 0xD10183FF };   /* (record +0x2C0 holder, picks, flag) */
    constexpr Site RecordBodySeLoad     { "RacerRecord::loadBodySe",   0x897FB4, 0xD10103FF };   /* (record +0x360 holder, picks, flag) */
    constexpr Site KartViewMask         { "Kart::setViewMask",         0x16F060, 0x394D8008 };   /* (kart, mask): +0x362, reloads the views if loaded */
    constexpr Site KartUiNotify         { "MenuUi::kartNotify",        0x427648, 0xF9403800 };
    constexpr Site PageHide             { "UiPage::hide",             0x724484, 0x39C37408 };
    constexpr Site UiActivate           { "UiMgr::activatePage",      0x8BD18C, 0xD10103FF };
    constexpr Site UiInputFree          { "UiMgr::nothingAbove",      0x8BD480, 0xD10103FF };   /* (mgr, &id, &-1): are all active pages above this one closed (state 4 or 5)? A dialog opens only then */
    constexpr Site UiDeactivate         { "UiMgr::deactivatePage",    0x8BD26C, 0xD100C3FF };   /* (mgr, &id): off the active list, hidden, no longer ticked */
    constexpr Site RankPartInit         { "RankPart::init",           0x513914, 0xD100C3FF };
    constexpr Site PartSetVisible       { "LytPart::setVisible",      0x8AE098, 0xF9400808 };
    constexpr Site CharaPanelPlayer     { "CharaPanel::setPlayer",    0x4BE55C, 0xA9BD57F6 };
    constexpr Site UiCreatePage         { "UiMgr::createPage",        0x726330, 0xD10183FF };
    constexpr Site PanelsCreate         { "CharaPartsPage::create",   0x4BE8D0, 0xD10303FF };
    constexpr Site PanelColor           { "SelectPanel::setPlayer",   0x43CE4C, 0xA9BE4FF4 };
    constexpr Site AnimSetFrameAt       { "Anim::setFrameAt",         0x8AD3C4, 0xFC1E0FE8 };
    constexpr Site AnimSetFrame         { "Anim::setFrame",           0x8AD300, 0xFC1E0FE8 };
    constexpr Site PadMgrUpdate         { "PadMgr::update",           0x5FC03C, 0xD10203FF };
    constexpr Site PageCalc             { "UiPage::calc",             0x8BC504, 0xD10283FF };
    constexpr Site PageUpdate           { "UiPage::update",           0x7245F4, 0xD10103FF };
    constexpr Site UiOpenPage           { "UiScene::openPage",        0x8B3CB0, 0xF81D0FF5 };
    constexpr Site UiPageRegistry       { "ui::pageRegistry()",       0x8BCC5C, 0xD0005248 };
    constexpr Site UiManager            { "ui::manager()",            0x8BDC8C, 0xB0005248 };
    constexpr ptrdiff_t UiDrawData      = 0xB48;        /* the HUD's two drawing buffers, +0x1A8: which of them the next update fills (0, 1) */
    constexpr ptrdiff_t UiDrawBuffer    = 0x1A8;
    constexpr Site RaceViewObjCtor      { "RaceViewObj::ctor",        0x54FCC4, 0xD10103FF };
    constexpr Site GameNew              { "operator new",             0x5FA960, 0xF81E0FF3 };
    constexpr Site GetViewConfig        { "viewConfig()",             0x8ACE60, 0xA9BF7BFD };
    constexpr u32 RaceViewPageId          = 0x65;
    constexpr uintptr_t RaceViewVtable    = 0x1289240;  /* of the pages 0x65.. in a race (selprobe logs) */
    constexpr ptrdiff_t RaceViewRootPane  = 0x3D0;   /* RaceView page: its layout's RootPane (pane dump of pages 101-104, stateprobe) */
    /* RaceViewFront pages (one per player, over the RaceView page): the "FINISH!" banner (L_Finish_00), stored in the view object's +0x40 */
    constexpr u32 FrontPageId             = 0x6A;
    constexpr Site FrontCreate          { "RaceViewFront::onCreate",  0x548E2C, 0xD10143FF };
    constexpr Site FrontBuild           { "RaceViewFront::build",     0x548FD4, 0xA9BA6FFC };   /* (page, root part, view object) */
    constexpr u32 RacePageId              = 0x69;   /* 0x75 in mode 4 (406870) */
    constexpr u32 RacePageIdAlt           = 0x75;
    constexpr uintptr_t RacePageVtable    = 0x1287160;   /* both ids' */
    /*
     * Race page panes (rc_RaceView_Cmn_00, onCreate 531CE0): the split-screen dividers P_Partition_x (horizontal,
     * 1280 x 2 at the centre, run 19) and P_Partition_y (vertical), found with findPane(racePage+0x320+0x30, SafeString) (8AD8E8) and shown
     * with setPaneVisible (8ADE74: pane+0x58 bit 0). 4-way: both shown; 2-way: only _y (the 2-player views are side by side).
     */
    constexpr Site FindPane             { "ui::findPane",             0x8AD8E8, 0xD100C3FF };
    constexpr ptrdiff_t RacePageRoot      = 0x320;
    constexpr uintptr_t SafeStringVtableGot = 0x12F9E28;   /* GOT slot; vtable = *slot + 0x10 */
    constexpr ptrdiff_t PaneTranslate     = 0x30;   /* f32 x, y, z (inferred from nn::ui2d::Pane) */
    constexpr ptrdiff_t PaneScale         = 0x48;   /* f32 x, y (nn::ui2d::Pane) */
    constexpr ptrdiff_t PaneSize          = 0x50;   /* f32 w, h (7302BC) */
    constexpr ptrdiff_t PaneFlags         = 0x58;   /* bit 0 visible (8ADE74) */
    constexpr ptrdiff_t PaneAlpha         = 0x59;   /* u8; +0x5A = with the parents' (593A20 draws with it) */
    constexpr ptrdiff_t PaneName          = 0xB8;   /* char[24] (emulator dump of the item box part) */
    constexpr uintptr_t PicturePaneVtable = 0x12BF298;   /* nn::ui2d::Picture (item box / rank pictures) */
    constexpr u8 PaneMtxDirty             = 0x10;   /* PaneFlags bit 4: global matrix dirty (nn::ui2d::Pane; set by the setters) */
    constexpr ptrdiff_t PageId            = 0xA0;
    constexpr ptrdiff_t PageLayer         = 0xDC;
    constexpr ptrdiff_t PageKind          = 0xE8;
    constexpr ptrdiff_t PageViewObj       = 0x1D0;
    constexpr ptrdiff_t RacePageViews     = 0x350;  /* s32 count, s32 capacity, then the data pointer at +8 */
    constexpr ptrdiff_t ViewObjKart       = 0xF4;
    constexpr ptrdiff_t ViewObjRootPart   = 0xE0;   /* the RaceView page's root layout part (547F78) */
    constexpr size_t ViewObjSize          = 0x118;
    /*
     * The race page's code names its first five view objects one by one instead of walking the list (static RE 2026-12-22): the frame
     * update (534DE4 -> 5500E4: finish, telops), the state machine (53430C: GO, "all finished", the end of the HUD 551378) and
     * the Renegade Roundup side messages (534BB4 / 534CCC -> 551584 / 551594).
     */
    constexpr ptrdiff_t ViewObjRacer      = 0x20;    /* the racer's record; its +0x3C bit 0: finished */
    constexpr ptrdiff_t ViewObjLapPart    = 0x30;    /* +0xD1 lap shown, +0xD2 number of laps */
    constexpr ptrdiff_t ViewObjEndFrames  = 0x104;   /* frames since the finish */
    constexpr ptrdiff_t ViewObjTagTimer   = 0x108;   /* rivals' name tags; below 0: none */
    constexpr ptrdiff_t ViewObjActive     = 0x110;
    constexpr ptrdiff_t ViewObjFinished   = 0x111;
    constexpr Site ViewObjUpdate        { "RaceViewObj::update",      0x5500E4, 0xD100C3FF };
    constexpr Site ViewObjFinish        { "RaceViewObj::finish",      0x5502F0, 0xD101C3FF };
    constexpr Site ViewObjHudOut        { "RaceViewObj::hudOut",      0x551378, 0xF81D0FF5 };
    constexpr Site RacePageStateCalc    { "RacePage::stateCalc",      0x53430C, 0xD10203FF };
    constexpr Site RoundupShow          { "RacePage::roundupShow",    0x534BB4, 0xF81E0FF3 };
    constexpr Site RoundupHide          { "RacePage::roundupHide",    0x534CCC, 0xF81E0FF3 };
    constexpr Site ViewObjRoundupShow   { "RaceViewObj::roundupShow", 0x551584, 0xF9407008 };
    constexpr Site ViewObjRoundupHide   { "RaceViewObj::roundupHide", 0x551594, 0xF9407000 };
    constexpr Site RaceSceneGet         { "RaceScene::get",           0x7E73D8, 0x900058A8 };

    /*
     * Driver unit ctor (unit, kart index, kart, racer info, f32): from the racer info type (+0xD54)
     * it sets +0xD0 (type 0 human), +0xD2/+0xD3 (type 1 CPU), +0xD4 (type 3); human units also get a
     * 0x120 component (150498, unit[0x14]); the stats setup (170738) uses the CPU stat row 0x14 when
     * +0xD2 is set, else the parts' stats. The kart camera ctor (117DE8) runs afterwards.
     */
    constexpr Site DriverUnitCtor       { "DriverUnit::ctor",         0x16FA58, 0xD10403FF };
    constexpr ptrdiff_t RacerInfoType     = 0xD54;  /* racer info: 0 human, 1 CPU, 2 ghost, 3 ? */

    /*
     * Item owner, one per kart (ctor ~3F6D4: +0x38 = 0, +0x3C = 0, +0x40 = kart index). Its input step
     * (3FC70, from 3F814) asks kart.isCpu() (14222C = unit+0xD2): a CPU reads "item button held" from
     * owner+0x38 and the throw direction from owner+0x3C (both written by the CPU driver's button
     * setter 718E0 / steering 71A2C); a human reads them from its Player's controller (player+0x200:
     * +0x14C bit 2, +0x164) and returns when it has none, which is the case for karts 4..7 (run 10).
     * The direction is a stick-Y float (162F0: throw back when < -0.5, or < 0.5 for item kind 2).
     */
    /*
     * Race audio's human-kart registration (in the per-kart audio setup): every kart whose unit says "human" is stored
     * at mgr+0xA0[mgr+0x104] and the count raised, with no bound. The array has 4 slots (+0xA0..+0xBF); +0xC0.. are other
     * kart pointers (leader etc.), so humans 5-7 overwrite those and an 8th writes +0xD8, which the per-frame loop
     * (AA16C: mgr+0xA0[k]+0x258 -> vcall +0xA0) then calls into: the 8-human crash at race start. At this instruction
     * (ldrsw x8, [x20, #0x104]) x20 = mgr, x19 = the kart's audio object.
     */
    constexpr Site AudioHumanReg        { "RaceAudio::registerHuman",  0xAC35C,  0xB9810688 };
    constexpr Site PadsCreate           { "ControllerMgr::createPads", 0x7C53EC, 0xD10203FF };   /* (owner, ids): at boot, players 1-4's pad objects */
    /*
     * Rumble. 40 places in the race logic (hits, hops, landings, boosts, coins ...) play one of the game's 29 rumble patterns for a kart through
     * 7C9284(volume, kart, pattern*, 3 vectors, sides), which asks 86EAC4 for the kart's controller: -1 for players 5-8's. At RumbleKartCtrl
     * (mov w20, w0) that answer is in w0 and the kart in w25. The rest finds the controller by index with these two copies of one function.
     */
    constexpr Site RumbleKartCtrl       { "Rumble: kart's controller", 0x7C92C4, 0x2A0003F4 };
    constexpr Site ControllerByIdx2     { "controllerIndex->controller (2)", 0x8ACEEC, 0xF81E0FF3 };
    constexpr Site RumblePlayerCalc     { "RumblePlayer::calc",     0x7CA5C4, 0xA9BC5FF8 };   /* (player), every vibration tick: patterns to its 18 targets (+0x48D8, 0x48 each) */
    constexpr uintptr_t RumbleStop      = 0x8CEF3C;   /* (controller): ends its patterns */
    /*
     * A kart's sounds (+0x1624 kart, +0x38 position, +0x68 the listeners: count +0x6C, 0x140 each: +0x90 view matrix, +0xC0 the camera's look-at point).
     * KartSoundPos copies the kart's position once per calc; KartSoundViews gives the karts of players 1-4 their listener and counts them (+0x10C).
     */
    constexpr Site KartSoundPos         { "KartSound::calcState",     0x0AEB88, 0xD101C3FF };
    /* (listeners, kart, frames): that kart's player is through: their listener fades out and gives its karts nothing any more (entry +0x1CB; only
     * caller A09F0, the goal's sound). */
    constexpr Site ListenerMute         { "Listeners::muteKart",      0x076CD4, 0xF81D0FF5 };
    constexpr Site KartSoundViews       { "KartSoundMgr::calcViews",  0x0AA208, 0xD10143FF };
    constexpr Site SoundInRange         { "SoundSource::calcRange",   0x0A689C, 0xFC180FEC };   /* (source) -> a listener is near enough */
    constexpr Site SoundHeardBy         { "Sound::calcListener",      0x75A0E8, 0xD10203FF };   /* (sound, result, listener, index, bool, u32*) -> heard at all */
    constexpr Site KartSoundStar        { "KartSound::calcStar",      0x0AF3E4, 0xD100C3FF };   /* (sound): the star as others hear it, held while it lasts; a human's own is music (83C74, four players) */
    /*
     * A bug of the game's: 74D70 starts a menu sound and, for nine of them (table 11B4E48: the cursor, decide, the pause menu's ...), notes which it started (+8 and +0 of
     * the handle, x22). When the sound engine refused it, x22 is null and the note is a read at address 0 (75008): the crash of GitHub issue 3, a cursor moved on the
     * character screen. More players = more sounds at once. This instruction (mov x22, xzr) is where all refusals come by; 7505C returns "no sound".
     */
    constexpr Site UiSoundRefused       { "UiSound::startRefused",    0x074F58, 0xAA1F03F6 };
    constexpr uintptr_t UiSoundNone     = 0x07505C;
    constexpr uintptr_t AudioSystem     = 0x0875FC, AudioListeners = 0x088580;   /* () -> system, (system) -> the listeners, as KartSound +0x68 */
    constexpr Site ItemBoxGive          { "ItemOwner::startRoulette", 0x3FC30, 0xD10083FF };   /* (owner, slot, s32* item drawn, bool): from an item box */
    constexpr Site ItemOwnerInput       { "ItemOwner::calcInput",     0x3FC70,  0xD102C3FF };
    /*
     * Race page pause (pause58, Ghidra 2026-12-11). The Race page's event handler (5379B0, vtable 1287D18) calls
     * requestPause(page, slot + 1) (53529C, thunk at 535298) when the Plus / Minus trigger part (page+0x2B8, event flags & 0x18) of
     * local UI slot `slot` fires while the page state (+0x124) is 5 and the race info (page+0x2E8)->+0x38 is 6 (racing). It plays
     * SE_RC_PAUSE_ON, hides the HUD panes (5358D0), stores slot + 1 at page+0x3F3 and switches the page to its pause link (page+0x1D0 ->
     * Race_Pause 0x6F). The pause page's setup (53E0BC) reads page+0x3F3 - 1 and gives only that slot a cursor, so only that slot's
     * controller runs the menu. The resume (535D3C) stores 0xF6 there (a negative cooldown: the byte must be 0 again before a new pause).
     */
    /*
     * Race_Pause 0x6F (vtable 1288830): onCreate builds part rc_Pause_Sg_00 (page +0x1E0) with up to four panels L_SwitchBtns_0<slot> (as many as
     * race settings +0x188, the local players) and the buttons L_Btn_00 / 01; the setup of each pause gives the owner's slot the cursor.
     * page +0x51E: closing by itself (no resume call, no sound); page +0x1A8: mask of the slots it listens to.
     */
    constexpr u32 PausePageId             = 0x6F;
    constexpr ptrdiff_t PausePagePart     = 0x1E0;
    constexpr Site PauseCreate          { "RacePause::onCreate",      0x53C9EC, 0xA9BA6FFC };
    constexpr Site PauseSetup           { "RacePause::setup",         0x53E0BC, 0xD10143FF };
    constexpr Site PartGroupShow        { "PartGroup::show",          0x54FBAC, 0xA9BE4FF4 };   /* (page +0x1D0): the pause page's parts in */
    constexpr Site PartGroupHide        { "PartGroup::hide",          0x54FC24, 0xF81E0FF3 };
    /* effects.cpp: the effect manager's per-frame lists of the groups each view draws: groups 0, 5 and 10 + kart; 31 + kart = that kart's screen effects */
    constexpr Site EffectKartGroups     { "EffectMgr::kartGroups",   0x108A2C, 0xFC180FEA };
    constexpr Site EffectUserView       { "KartEffect::userView",    0x126308, 0xA9BE4FF4 };   /* (effect part, its user): user +0x224 = the view its kart is the target of, -1 = none */
    /* Each effect set gets the 16-bit view mask of its user (w22) every frame; AF3C0 lists a set for a view only when the view's bit is in it.
     * The kart code builds the mask of its four views (16D500): 0xF at most. */
    constexpr Site EffectSetViews       { "xlink2::setViewMask",     0x78F000, 0xAA1303E0 };
    constexpr Site EffectViewMask       { "KartEffect::viewMask",    0x104B08, 0xB9003C08 };   /* str w8, [x0, #0x3c]: the views an emitter set (x0) of user x22 is drawn in */
    constexpr Site EffectScreenGroups   { "EffectMgr::screenGroups", 0x1093E4, 0xD101C3FF };
    /* Course objects with an effect emitter per view (view masks 1, 2, 4, 8; the emitter's user +0xF8, read every frame): effects.cpp CourseObject */
    constexpr Site ObjectShownIn        { "Object::isShownInView",   0x19BEDC, 0xF9402009 };   /* (object, view); only those objects ask */
    constexpr Site RoadArrowCalc        { "RoadArrow::calc",         0x2FE8B0, 0xFC160FEE };   /* tour courses: effects "Arrow" and "Light" */
    constexpr Site RoadArrowAnimCalc    { "RoadArrowAnim::calc",     0x300210, 0xD106C3FF };   /* the same, moved by an animation */
    constexpr Site RoadArrowNear        { "RoadArrow::nearKart",     0x2FED94, 0x2A0003F7 };   /* w0 = the kart of view x20: the arrow makes way for it */
    constexpr Site ItemBoxLightCalc     { "ItemBox::calcLight",      0x2955C8, 0xA9BA6FFC };   /* effects "Light" and "Get"; per view for a box of one lap */
    constexpr Site RainbowArrowArea     { "RainbowArrow::inArea",    0x1EEB64, 0x93407E88 };   /* w0 = x23(area x21, position of view w20's kart) */
    constexpr ptrdiff_t RoadArrowEmitters     = 0x458;
    constexpr ptrdiff_t RoadArrowAnimEmitters = 0x440;
    constexpr ptrdiff_t ItemBoxEmitters       = 0x598;
    constexpr ptrdiff_t RainbowArrowEmitters  = 0x440;
    constexpr ptrdiff_t ObjectLapCount        = 0x1D0;
    constexpr uintptr_t ProjectionDevice = 0x61B91C;    /* sead::Projection::getDeviceProjectionMatrix: a pointer to its cached copy */
    constexpr Site EffectLayer2DDraw    { "EffectLayer2D::draw",     0x3C8C1C, 0xD10603FF };   /* (2D layer, draw context, pass): the layer's listed effect groups */
    constexpr Site KartScreenFxCalc     { "KartScreenFx::calc",      0x14E7D4, 0xD10303FF };   /* +0x3A4 = kart; looks for its view in the 4-view table */
    constexpr Site KartScreenFxArea     { "KartScreenFx::area",     0x14F654, 0x941C92D2 };   /* bl 87419C(course areas, w1 = kart), x19 = the effects object */
    /* ItemBox part's setup (510460): w25 = its view (0-3; a kart no view has: 0), bit 0 = the layout with the small second slot on the right */
    constexpr Site ItemBoxSide          { "ItemBox::pickLayout",     0x510A68, 0x320003E1 };
    constexpr Site ItemBoxBoo           { "ItemBox::makeBoo",        0x510E38, 0x2A080323 };   /* w25 again: the layer of its Boo model */
    constexpr Site BlooperInkCheck      { "Blooper::inkCheck",       0x283F8, 0x6B14001F };   /* cmp w0, w20: is kart w20 the one of local player 3 (the last of four asked)? else no ink on screen */
    /* The Blooper (blooper.cpp); object: +0x449 state (2 = in front of the screens), +0x44C its clock, +0x480 / +0x48C u8 per kart */
    constexpr Site BlooperCreate        { "Blooper::createModels",   0x285B4, 0xD10183FF };
    constexpr Site BlooperAttackStart   { "Blooper::enterAttack",    0x27EBC, 0xF81D0FF5 };
    constexpr Site BlooperCalc          { "Blooper::calc",           0x28998, 0xFC1A0FE8 };
    constexpr uintptr_t ItemLoadModel       = 0x17034;    /* (item, file, model name, model**, anim**, 0, 0) */
    constexpr uintptr_t ItemKart            = 0x1120C;    /* (item, kart index) -> the kart's object */
    constexpr uintptr_t KartHidden          = 0x142378;
    constexpr uintptr_t KartInAirFx         = 0x142528;
    constexpr uintptr_t AnimFind            = 0x695664;   /* (anim, SafeString*) -> index */
    constexpr uintptr_t AnimPlay            = 0x6952E0;   /* (anim, slot, index, 0, 0) */
    constexpr uintptr_t ModelCalcAnim       = 0x691538;
    constexpr uintptr_t ModelCalcMatrix     = 0x691DD0;
    constexpr uintptr_t CameraPoint         = 0x619698;   /* (camera, f32 out[3], const f32 in[3]): camera space to world */
    constexpr uintptr_t CameraRight         = 0x6195F8;
    constexpr uintptr_t CameraUp            = 0x61960C;
    constexpr uintptr_t MakeAxes            = 0x8C087C;
    constexpr uintptr_t BlooperCameraOffset = 0x1319574;
    constexpr uintptr_t BlooperModelName    = 0xED8207;
    constexpr uintptr_t BlooperLiftUp       = 0xED5984;
    constexpr uintptr_t BlooperLiftDown     = 0xED5A18;
    constexpr Site LakituCreate         { "JugemDirector::create",   0x7E9D40, 0xD10103FF };   /* one Lakitu per view of the view table */
    constexpr Site LakituSetView        { "JugemObj::setView",       0x10F120, 0xF81D0FF5 };   /* (lakitu, u8 view): switched off from 4 up */
    constexpr uintptr_t EffectGroupShow   = 0x6AF940;  /* (model scene, group, view) */
    constexpr uintptr_t EffectGroupsClear = 0x6AF9F8;  /* (model scene, view) */
    constexpr s32 EffectGroupPlayer         = 0x16;       /* + view: the effects of a kart a player drives (drift sparks, boosts, tricks); 0x1A-0x1D are not used */
    constexpr uintptr_t EffectUserViewIdx   = 0x224;
    constexpr s32 EffectGroupScreen         = 0x1F;       /* + kart: its camera / screen effects (ink) */
    constexpr s32 EffectGroupView           = 0x16;       /* + view: Lakitu's (0x1E is the next one used, so there is room for 8) */
    constexpr uintptr_t ModelViewMask       = 0x68FB7C;   /* (model unit list, u16 view bits) */
    constexpr uintptr_t ViewportApply       = 0x61E104;   /* (viewport: f32 rect +8, command buffer, frame buffer) */
    constexpr Site PauseSwitchNew      { "PauseSwitch::PauseSwitch",0x51C088, 0xF81D0FF5 };   /* (switch, parameters): before its panes are looked up */
    constexpr Site PauseSwitchToggle    { "PauseSwitch::toggle",      0x51CD34, 0xD10183FF };   /* (switch): value of its slot's player, sound, animation */
    /* (race page, show): every HUD part of the race page, RaceView 0x65-0x68 (547BC8) and RaceViewFront 0x6A-0x6D (548DB4); off while paused */
    constexpr Site HudPanes             { "RacePage::showHud",        0x5358D0, 0xD10103FF };
    constexpr Site RaceViewPanes        { "RaceView::showParts",      0x547BC8, 0xA9BD57F6 };
    constexpr Site FrontPanes           { "RaceViewFront::showParts", 0x548DB4, 0xA9BD57F6 };
    /* a button's letter (part 434974: +0xB4 slot, +0xB8 kind 0 X / Y, 1, 2 none, 3 L, 4 R): "BtnIconPtn" frame by the slot's controller */
    constexpr Site ButtonIconCalc       { "ButtonIcon::calc",         0x434B30, 0xF81D0FF5 };
    /* Controller::setSmartSteering(ctrl, on) (7CE99C: ctrl+0x394), what the pause menu's switch (51CD34) calls along with Player+0x208. */
    constexpr Site CtrlSetMotion        { "Controller::setMotionSteer", 0x7CE99C, 0x12000028 };   /* +0x394: gyro steering (not smart steering) */
    /*
     * HUD colour index of a player (hudcol58): 0 with one local player, player colour + 1 (1-4) otherwise, 5 / 6 = the team (+0x27 of the
     * race settings set). The RaceView builder (547F78, from onCreate 547D20) calls it once per page with the view object's player and
     * applies the index as an animation frame to the item box (512720), the rank part (+0x1DC), the lap / coin part (512FA4), 514ECC and
     * the two alarm parts (526048), so frames 5 / 6 (red / blue team rings) exist on all of them.
     */
    /* Battle score part init (RaceView page +0x208, class vtable 1284D90 slot +0x50): draws the score text "0" and resets its animation. */
    constexpr uintptr_t BtScoreVtable     = 0x1284DA0;   /* the part's vtable (ref 1284D90 + 0x10) */
    constexpr uintptr_t LapCoinVtable     = 0x1284BB8;   /* RaceView page +0x200 (not in battles) */
    constexpr Site LapCoinReset         { "LapCoinPart::raceReset",   0x512A30, 0xD10243FF };   /* coins 0, lap 1, the race's number of laps */
    constexpr Site BtScoreMessage       { "BtScorePart::message",     0x514F20, 0xD10143FF };   /* (part, event, u8 left), from 535DE0 with left = even view index; left: T_BtScoreInfoL_00 (right of the number), else ..R_00 */
    constexpr Site BtScoreInit          { "BtScorePart::init",        0x514694, 0xD10203FF };
    constexpr Site RowSet               { "RankingRow::set",          0x5205CC, 0xD10243FF };   /* (row, &character, racer, flag, ?): results board row (layout at row +0x30) */
    /*
     * Pause menu switch (smart steering / motion / auto-accelerate / item, 51C088: +0xC8 local slot, +0xCC kind 0 smart, 1 motion,
     * 2 accelerate, 3 ?). Its update (51C440, thunk 51C438 with w1 = 1) reads LocalSlot::get(slot)->getPlayer() (8BE068): Player +0x20C,
     * its controller's +0x394, +0x209. The pause page builds four of them per player panel L_SwitchBtns_0<slot> (53C9EC).
     */
    /* (switch, event): a press of its button. Every open window's switch of that local slot gets it, whichever page it is on */
    constexpr Site PauseSwitchPress     { "PauseSwitch::onEvent",     0x51CC2C, 0xA9BE4FF4 };
    constexpr Site PauseSwitchUpdate    { "PauseSwitch::update",      0x51C440, 0xD10183FF };
    /*
     * Parts icons of the characters' own colours (Standard Kart, Super Glider ...: Luigi's green): the icon holder (settings 8BF0B0(3) +0x1B0) loads
     * them in batches: begin 40C360 (drops every loaded one), request(holder, &character, variant) 4104A8 per player, commit 40C29C (loads). The
     * character flow (4BADB0) does it for the local players whose slot is decided; variant = 41FFD8(&Player +0x210: body, tire, glider).
     */
    constexpr Site IconCommit           { "PartsIcons::commit",       0x40C29C, 0xD100C3FF };
    constexpr Site IconHolderInit       { "PartsIcons heaps",         0x40BD38, 0xF81B0FF9 };   /* (holder, pictures, list, name, texture bytes, 0) */
    constexpr ptrdiff_t IconHolderCaller  = 0x40C64C;    /* the parts icons' holder; three other kinds share the function */
    constexpr u32 HeapCurrent             = 0x609F64;    /* sead::HeapMgr::getCurrentHeap (mgr) */
    constexpr uintptr_t HeapMgrRef        = 0x12F9E48;   /* -> a pointer to the heap manager */
    constexpr u32 IconRequest             = 0x4104A8;
    constexpr u32 IconIndex               = 0x40F884;    /* (holder, 0 kart / 2 glider, part, &character, colour) -> picture */
    constexpr u32 UiSetText               = 0x8ADC54;   /* (text box pane, const char16_t*): TextBox vtable +0x110 SetString(pane, s, 0, length) */
    constexpr ptrdiff_t TextBoxString     = 0xE0;       /* its string, UTF-16 (SetString 596040 writes there) */
    constexpr u32 PartsVariant            = 0x41FFD8;
    /* A menu kart's UI controller update (1481C8(ctl = kart +0x30, unit = kart +0x8, kart +0x10), from the kart's calc 16EACC): its state machine
     * (+0x188) works on the kart of its player (+0xC0; -1 for podium58's karts 5-8) through the director and the menu presenter. */
    constexpr Site MenuKartPicked       { "MenuKartCtl::picked",      0x149B28, 0xD10043FF };   /* (controller): the player has picked: the character waves and speaks (state 4) */
    constexpr Site MenuKartUnpicked     { "MenuKartCtl::unpicked",    0x149C08, 0xD10043FF };   /* (controller): the player took the pick back (state 3) */
    constexpr Site MenuKartGlider       { "MenuKartCtl::glider",      0x14A038, 0x91010008 };   /* (controller, out, at once): the glider column: glider out, camera up */
    constexpr Site MenuKartShow         { "MenuKart::showPlayer",     0x14A7AC, 0xD100C3FF };   /* (local player, on): their kart on its platform; the parts screen asks for every slot, by who has picked */
    constexpr Site MenuKartCtlUpdate    { "MenuKartCtl::update",      0x1481C8, 0xA9BE4FF4 };
    constexpr Site LocalSlotPlayer      { "LocalSlot::getPlayer",     0x8BE068, 0xF81E0FF3 };
    constexpr uintptr_t MapIconColourReturn = 0x50B00C;   /* after the map icon's call of RowHighlight */
    constexpr Site MapParams            { "RaceMapPage::params",    0x533368, 0xD100C3FF };   /* (page): the course's map for this split: +0x338 scale, +0x33C x, y, +0x344 icon scale, +0x348 alpha */
    constexpr Site MapIconReset         { "MapIcon::reset",           0x50A644, 0xD10103FF };
    constexpr Site HudColourIndex       { "HudColour::index",         0x420D18, 0xF81E0FF3 };
    constexpr Site RacePause            { "RacePage::requestPause",   0x53529C, 0xD100C3FF };
    constexpr ptrdiff_t RacePageState     = 0x124;
    constexpr ptrdiff_t RacePageInfo      = 0x2E8;  /* the race info object: +0x38 = race state (6 racing, 7 finished) */
    constexpr ptrdiff_t RaceInfoMode      = 0x38;
    constexpr Site UnitAssistSetup      { "DriverUnit assists",       0x1728A0, 0xA9BD57F6 };   /* (unit, bool players-1-4) -> result via x8: smart steering (Player +0x20C), auto-accelerate (+0x209 -> unit +0xEF); at the end of the unit's calc 173FE4, every frame */
    constexpr ptrdiff_t UnitHasPlayer     = 0xD0, UnitAutoAccelerate = 0xEF;   /* 173FE4 presses Accelerate for it, only once the race has started (unit +0x29C == 1) */
    constexpr ptrdiff_t RaceInfoKind      = 0x8;    /* RaceInfoCur() +0x8: 1 VS race, 3 battle, 5 the menu's podium scene */
    constexpr s32 KindMenu                = 5;
    constexpr ptrdiff_t RacePauseOwner    = 0x3F3;
    /* a controller's pad object (motion.cpp; built in 7C53EC): +0x120 the tilt, or the stick without sensors, +0x1EC the stick, +0x178 its block in the pad manager */
    constexpr size_t    PadObjSize        = 0x298;
    constexpr uintptr_t PadObjVtableGot   = 0x130EDC0;
    constexpr uintptr_t PadObjBase        = 0xA7F1A0;  /* (obj, owner, index) */
    constexpr uintptr_t PadObjFilter      = 0x8CD878;
    constexpr uintptr_t PadObjReset       = 0x7C6A34;
    constexpr uintptr_t PadObjCalc        = 0x7C6B64;
    constexpr uintptr_t ControllerDevice  = 0x619220;  /* (owner, 0xE) -> the pad manager */
    constexpr ptrdiff_t ItemOwnerUse      = 0x38;   /* u8 item button held (CPU path) */
    constexpr ptrdiff_t ItemOwnerDir      = 0x3C;   /* f32 throw direction (CPU path) */
    constexpr ptrdiff_t ItemOwnerKart     = 0x40;
    constexpr ptrdiff_t ItemOwnerBox      = 0x58;   /* its first item slot: u8 +0x41 = 3: an item to use (45C14) */
    constexpr ptrdiff_t ItemBoxState      = 0x41;
    constexpr u8        ItemBoxReady      = 3;
    constexpr ptrdiff_t ItemOwnerInUse    = 0x70;   /* s32, -1 = none */
    constexpr ptrdiff_t ItemOwnerThrown   = 0xD8;

    /*
     * The frame loop (realspeed, pace.cpp): framework procFrame (A8475C) = draw (A8482C), calc (A84AF4: the calc tree), wait for the screen (A84D44).
     * One logic step per picture, all on one thread. The tree's root node is at +0x48 of the method tree manager (framework +0x40).
     */
    constexpr Site ProcCalc             { "Framework::procCalc",      0xA84AF4, 0xF81E0FF3 };
    constexpr Site TreeWalk             { "MethodTreeNode::call",     0x6020DC, 0xA9BE4FF4 };   /* pace.cpp has its own copy */
    /*
     * Every sound effect starts here by name: (user, asset, handle), asset +8 -> u32 offset into the name table, whose base is the two globals
     * (or-mask, wrap). A kart's own slipstream loop (KartSound AF53C) never plays: its test is y < y - 200.
     */
    constexpr Site SoundEmit            { "xlink2::User::emit",        0x78C92C, 0xA9BB67FA };
    constexpr ptrdiff_t SoundNameMask   = 0x12FA2E8;
    constexpr ptrdiff_t SoundNameWrap   = 0x12FA2E0;
    constexpr ptrdiff_t SoundEventId    = 0x20;     /* u32, against the handle's */
    constexpr ptrdiff_t SoundEventSet   = 0x98, SoundEventChanged = 0x9A;   /* u16, bit 0 = volume */
    constexpr ptrdiff_t SoundEventVolume = 0x9C;
    constexpr Site KartSoundsCalc       { "KartSoundMgr::calc",       0x0AA16C, 0xA9BD57F6 };   /* (mgr): its lists of karts, see AudioHumanReg */
    /*
     * The sound engine's voices (96): voices +8 (pointers), +0x10 in use, +0x20 at most, +0x24 dropped by the audio renderer (out of time) in this update.
     * A voice: +0x28 live, +0xA4 priority. VoicesUpdate counts the drops; VoiceAlloc returns null when all are in use.
     */
    constexpr Site VoicesUpdate         { "VoiceManager::update",      0x5D9ED8, 0xF81C0FF7 };
    constexpr Site VoiceAlloc           { "VoiceManager::alloc",       0x5D9F8C, 0xAA0003E8 };
    /*
     * Wireless / LAN play with 2 players on this console (title select, button 0x29): the count goes to the settings, the player manager and the
     * network login (8544C8 -> +0x14). lan4 makes them 3 or 4, too: the Pia library and the session code hold 4 players per console (987D18, 9073C8).
     */
    constexpr Site LanStoreCount        { "lan: mov w9,#2",           0x4DA0F4, 0x321F03E9 };
    constexpr Site LanMgrCount          { "lan: mov w1,#2",           0x4DA100, 0x321F03E1 };
    constexpr Site LanLoginCount        { "lan: mov w0,#2",           0x4DA2E0, 0x321F03E0 };
    constexpr Site LanIsPair            { "lan: cset w0,eq",          0x852348, 0x1A9F17E0 };
    constexpr Site LanPlayerPool        { "lan: mov w2,#2 (pool)",    0x84CDE8, 0x321F03E2 };   /* records of this console's players (0x130 each) */
    /* network play picks "1 player" or "2 players" pages by number; 3-4 players have their own (0x2D -> 0x2E characters, 0x30 -> 0x31 kart parts) */
    constexpr Site LanCountStored       { "lan: str w9,[count]",      0x4DA0F8, 0xB91FA509 };
    constexpr Site PageLinkSet          { "PageLink::set",            0x8B1FBC, 0xB9400028 };   /* (link, page*, state*, back*, s32, s32) */
    constexpr Site PageLinkNext         { "PageLink::setNext",        0x8B209C, 0xB9400028 };   /* (link, page*, state*, s32) */
    constexpr Site PageById             { "getPage",                  0x8BF0EC, 0xF81E0FF3 };   /* (page*) */
    constexpr ptrdiff_t SettingsPlayers = 0x1FA4;
    constexpr s32 ModeWireless2P        = 7;
    constexpr Site NetSetError          { "net error",                0x5568FC, 0xB9400028 };   /* (mgr, code*) */
    constexpr Site NetReport            { "net report",               0x854E50, 0xD100C3FF };   /* (kind*, reason string) */
    constexpr Site LanAlone             { "lan: cmp w0,w21 (alone)",  0x829754, 0x6B15001F };   /* players in the session <= own players: disconnect */
    constexpr Site LanInfoPack          { "lan: pack player info",    0x397414, 0xD10243FF };   /* (module): +68 buffer (0x442 bytes), +70 count and +78 list of the local players' records */
    constexpr Site LanPlayerRecord      { "lan: player -> record",   0x84B98C, 0xF81C0FF7 };   /* (net players, player, key, force, local index): kart, Mii and name of a local player */
    constexpr Site LanPlayerUpdate      { "lan: player -> record 2", 0x849874, 0xD10103FF };   /* (net players, local index): the same after a change */
    constexpr Site LanSecondMii         { "lan: second Mii chosen",  0x4DC608, 0xD10143FF };   /* (page): gives player 2 the Mii chosen */
    constexpr uintptr_t PlayerGuest     = 0x86575C;     /* (player, 1, 1): a guest without an account, named after the Mii */
    constexpr uintptr_t PlayerSetMii    = 0x864B58;     /* (player, Mii*): data, face and name */
    constexpr uintptr_t RatingReset     = 0x86BBD0;
    constexpr ptrdiff_t LanOwnMiis      = 0x6B0;        /* net players: -> player 1's Mii (+0x6C0 player 2's) */
    constexpr uintptr_t PlayerManager   = 0x8ACE28;     /* () -> +0x50 count, +0x58 players */
    constexpr ptrdiff_t PlayerMii       = 0xE4;         /* player (+0xD0 kart, ...): its Mii */
    constexpr uintptr_t UiData          = 0x8BF0B0;     /* (kind*) -> kind 3 = the menu's data */
    constexpr ptrdiff_t MiiListCount    = 0x498;        /* menu data: the console's Miis, +8 -> list of { Mii*, account } */
    constexpr Site LanAloneRace         { "lan: cmp w0,w21 (race)",   0x829EA4, 0x6B15001F };   /* the same comparison while racing */
    constexpr Site LanEnough            { "lan: cinc w20 (own)",      0x4F8C10, 0x1A881514 };   /* the lobby's OK needs more players than this */
    /*
     * The main menu's rows (mn_TopMenuNX_00): one class, +0x3CC type (0 single, 1 multiplayer, 2 online, 3 wireless; 5 = multiplayer with 4 buttons,
     * unused), +0x3D0 up to 7 buttons, +0x408 how many, +0x40C the chosen one. All rows share a layout with 7 buttons. TopRowInit creates them
     * by type (TopRowButtons), gives them ids and texts, and picks the "On" animation (as wide as the buttons, TopRowAnim).
     */
    constexpr Site TopRowInit           { "TopMenuRow::init",         0x4383C4, 0xD101C3FF };
    constexpr Site TopRowButtons        { "top row: type (buttons)",  0x4383F4, 0x71001D1F };
    constexpr Site TopRowAnim           { "top row: type (anim)",     0x4395A0, 0x71001D1F };
    constexpr ptrdiff_t TopRowType      = 0x3CC, TopRowList = 0x3D0, TopRowCount = 0x408, TopButtonId = 0x48;
    constexpr s32 TopRowWireless        = 3, TopRowFour = 5;
    constexpr f32 TopButtonPitch        = 98.f;
    constexpr s32 ButtonWireless1P      = 0x28;
    constexpr uintptr_t MessageById     = 0x8ADB88;     /* (id) -> text */
    constexpr uintptr_t PaneSetText     = 0x8ADC54;     /* (pane, text) */
    constexpr s32 MessagePlayers2       = 0x843;        /* "2p", then "3p", "4p" */
    /*
     * "This console's players: single player mode ? 1 : 2" (3FE658): tst w0,#1 / mov wN,#1 / cinc wD,wN,eq. lan4 turns it into ? 1 : n
     * (and w0,w0,#1 or, for 4, ubfiz w0,w0,#1,#1 / mov wN,#n / lsr wD,wN,w0).
     */
    struct OneOrTwo { ptrdiff_t tst, mov, cinc; u32 n, d; };
    constexpr OneOrTwo LanOneOrTwo[] = {
        { 0x424E88, 0x424E8C, 0x424E94, 8, 21 },   /* picks submitted */
        { 0x424F04, 0x424F08, 0x424F10, 8, 21 },   /* picks reset */
        { 0x4615D8, 0x4615E0, 0x4615E4, 9, 9 },   /* room list: seats */
        { 0x461680, 0x461688, 0x46168C, 9, 9 },   /* room list: join */
        { 0x4E2D68, 0x4E2D6C, 0x4E2D70, 8, 22 },   /* lobby: enough players */
        { 0x4F8C08, 0x4F8C0C, 0x4F8C10, 8, 20 },   /* lobby: OK button */
        { 0x4FAD18, 0x4FAD1C, 0x4FAD20, 8, 19 },   /* lobby page */
        { 0x532808, 0x53280C, 0x532810, 8, 0 },   /* 532810 */
    };
    constexpr Site LanSessionInfo       { "lan session info",         0x8380B4, 0xD10143FF };
    constexpr Site JobWait              { "JobQueue::wait",           0x6223F0, 0xA9BD57F6 };
    constexpr Site JobSubmit            { "JobQueue::submit",         0x62211C, 0xD10183FF };   /* (queue, name, list, most threads, ...) */
    constexpr ptrdiff_t FrameworkTreeMgr  = 0x40;
    constexpr ptrdiff_t TreeMgrCalcRoot   = 0x48;
    constexpr ptrdiff_t TaskModelStep     = 0x5C0;      /* SystemTask: f32 model time step (1.0), x each scene's own rate (6AB60C) */
    constexpr uintptr_t ParticleMgrPtr    = 0x12FBE58;  /* -> pointer to the particle manager */
    constexpr ptrdiff_t ParticleRates     = 0xC258;     /* f32 time step per effect group (6F0EBC, 6F14E4), 1.0 */
    constexpr s32 ParticleGroups          = 0x40;
    /* SystemTask::calcFrame's job stages: the game's callback object (vtable[0](obj, stage 0-6, &queue): 3DE50C) */
    constexpr ptrdiff_t TaskGameCallback  = 0x598;
    constexpr ptrdiff_t TaskJobQueue      = 0x588;
    constexpr ptrdiff_t TaskStageQueue    = 0x5A0;
    constexpr s32 TaskStages              = 12;     /* 0-11; 12-14 belong to the picture. The sound's are after the draw jobs (8-10) */
    constexpr uintptr_t JobQueueRun       = 0x62222C;
    constexpr uintptr_t JobQueueWait      = 0x6223F0;
    constexpr uintptr_t CsLock            = 0x618088;
    constexpr uintptr_t CsUnlock          = 0x618098;

    constexpr Site AllSites[] = {
        TitleSelectOnEvent, Switch2GateSub, Switch2GateCmp, Switch2GateBranch,
        SplitSetupCmp, SplitSetupBranch, ViewKeepBranch, StorePlayerCount, PlayerMgrSetup, PageTransition,
        GetFreeController, GetControllerMgr, KartCalcAI, KartIsHumanOrRemote, KartSetCpu, DriverUnitSetCpu, RaceOver, RowHighlight,
        KartToControllerIdx, ControllerByIdx, PlayerHasUsableController, HumanFill, UnitAssistSetup,
        ViewFill, MenuViewFill, ViewSetup, ApplyLayout, RacerLoadPhase,
        RacerSetInfo, RacerSetInfoLoad, RacerSetInfoSwap, CamBindViews, RenderSyncCameras,
        KartCamCtor, InvokeDrawTV, DriverUnitCtor, ItemOwnerInput, AudioHumanReg, CamMgrCalc,
        CamViewRacer, CamViewTargetSite, LapObjectsCalc, KartVisible, KartOpacity, ViewPick, ClipCalc, CalcFrame, FrameCalc, CalcCommand, DrawGate, LayerSetVisible,
        RaceViewList, RaceUiSetup, RaceViewCreate, ViewSlot, PageShow, PageHide, PageOpen, PageClose, PageUpdate, PageCalc, UiActivate, UiDeactivate, UiInputFree, RankPartInit, LapCoinReset, PadMgrUpdate, PartSetVisible, AnimSetFrame, AnimSetFrameAt, PanelColor, CharaPanelPlayer, PanelsCreate, UiCreatePage, UiOpenPage, UiPageRegistry, SelCalc, SceneUpdate, PageTick, GridCursorOn, SlotReady, GridActivateAll, SelSetup, GridMoveDone, CursorPage, GridPlaceCursors, GridDecide, LocalSlotGet, TriggerSlot, CellDecide, PartsFillReels, CellUndecide, ReadyPlateFold, PartsNamePlate, SceneClose, UiClosePage, RenderMakeLayers, RenderBindScene, SceneInit, ModelViewAlloc, ModelCreate, ModelViewBlock, SceneJobCalc, ModelViewCalc, ModelDrawLists, RecordBegin, Layer3DPass, TextureSlotAlloc, GraphicsDriverInit, IconHolderInit, Layer3DPriority, DirectorInit, HeapCreate, KartPlayerInfo, KartUiNotify, KartViewMask, KartViewVis, RecordDriverSeLoad, RecordBodySeLoad,
        UiManager, RaceViewObjCtor, GameNew, GetViewConfig, FindPane, RacePause, CtrlSetMotion, HudColourIndex, RowSet, BtScoreInit, BtScoreMessage, FrontCreate, FrontBuild, ViewObjUpdate, ViewObjFinish, ViewObjHudOut, RacePageStateCalc, RoundupShow, RoundupHide, ViewObjRoundupShow, ViewObjRoundupHide, RaceSceneGet,
        RumblePlayerCalc, PauseSwitchUpdate, PauseSwitchPress, PauseCreate, PauseSetup, PartGroupShow, PartGroupHide, PauseSwitchNew, EffectKartGroups, EffectUserView, EffectSetViews, EffectViewMask, EffectScreenGroups, ObjectShownIn, RoadArrowCalc, RoadArrowAnimCalc, RoadArrowNear, ItemBoxLightCalc, RainbowArrowArea, EffectLayer2DDraw, KartScreenFxCalc, KartScreenFxArea, ItemBoxGive, PadsCreate, DriverMiiEntry, ItemBoxSide, ItemBoxBoo, BlooperInkCheck, BlooperCreate, BlooperAttackStart, BlooperCalc, LakituCreate, LakituSetView, PauseSwitchToggle, HudPanes, RaceViewPanes, FrontPanes, ButtonIconCalc, LocalSlotPlayer, IconCommit, MenuKartPicked, MenuKartUnpicked, MenuKartGlider, MenuKartShow, MenuKartCtlUpdate, CalcGroupInit, KartAIInit, RacerSlotsInit, RaceSetupFinish, PlayersCommit, MapIconReset, MapParams, ProcCalc, TreeWalk, KartSoundsCalc, VoicesUpdate, VoiceAlloc, KartSoundPos, KartSoundViews, SoundHeardBy, KartSoundStar, UiSoundRefused, SoundInRange, ListenerMute, RumbleKartCtrl, ControllerByIdx2, SoundEmit, JobWait, JobSubmit,
        LanStoreCount, LanMgrCount, LanLoginCount, LanIsPair, LanPlayerPool, LanCountStored, TopRowInit, TopRowButtons, TopRowAnim, PageLinkSet, PageLinkNext, PageById, NetSetError, NetReport, LanInfoPack, LanPlayerRecord, LanPlayerUpdate, LanSecondMii, LanAlone, LanAloneRace, LanEnough, LanSessionInfo,
    };

    constexpr u32 InstNop = 0xD503201F;

    constexpr u32 InstBranch(uintptr_t from, uintptr_t to) {
        return 0x14000000 | ((static_cast<u32>((to - from) >> 2)) & 0x03FFFFFF);
    }
}
