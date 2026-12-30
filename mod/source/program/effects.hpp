#pragma once

#include <common.hpp>

/*
 * Particle effects in players 5-8's views (layers58). Each frame the game lists the effect groups every view draws (drift sparks, boosts,
 * dust and hits of the karts near it, its own screen effects such as the ink), for views 0-3 only; the rest were empty lists: no effects at all.
 */
namespace mk8p::effects {
    void AfterKartGroups(u8* mgr);     /* after 108A2C(effect manager) */
    /* A kart driven by a player puts its drift sparks, boosts and tricks in the group of its view, found in the game's 4-view table: none for
     * players 5-8 (-1, which made it kart 12's group). Their karts get views 4-7, and the emitters' "own view only" masks follow. */
    void AfterUserView(u8* part, u8* user);
    u32 SetViews(u32 mask);            /* an effect shown in all of the game's four views is shown in players 5-8's as well */
    u32 ViewMask(const u8* user, u8* set, u32 mask);
    void AfterScreenGroups(u8* mgr);   /* after 1093E4(effect manager) */

    /* Course objects with an emitter per view, for views 0-3 only (the arrows on the road of the tour courses and Rainbow Road, the light of
     * item boxes that belong to one lap): emitter v serves view 4 + v as well, drawn in whichever of the two shows the object. */
    using ShownIn = bool (*)(u8* object, s32 view);
    bool SharedShown(u8* object, s32 view, ShownIn shown);                       /* what emitter `view` is asked: is the object in either view? */
    void CourseObject(u8* object, ptrdiff_t emitters, ShownIn shown);            /* each frame, before the object's own update */
    s32 NearKart(u8* arrow, s32 view, s32 kart);                                 /* the closer of the two views' karts */
    bool RainbowArrow(u8* arrow, s32 view, u8* area, bool (*inside)(u8*, const f32*), bool in);

    /* 2D effects (ink splashes) have a layer per view, for views 0-3 only: after view 0's was drawn, the same layer is drawn again in each
     * of the cells of players 5-8 with their kart's group. */
    using LayerDraw = void (*)(u8* layer, u8* ctx, u32 pass);
    void AfterLayer2D(u8* layer, u8* ctx, u32 pass, LayerDraw draw);

    /* A kart's own screen effects (speed lines) start only when its view is found in the game's 4-view table: the kart index to look for. */
    /* The layer's camera is made for a 16:9 picture: in a 4 x 2 cell (480 x 540) the ink was half as wide as it should be. While this lives the
     * camera's width follows the cell the layer is drawn in, for players 1-4's layers too. */
    struct InkShape {
        explicit InkShape(u8* ctx);
        ~InkShape();
        f32* m = nullptr;
        f32 kept[4];
    };
    s32 ViewKart(const u8* fx, s32 kart);
    s32 OwnKart(const u8* fx, s32 kart);   /* and the real one, for the object ViewKart changed it on */

    bool HasExtraView(s32 kart);   /* a kart of players 5-8 with a picture of its own: a Blooper inks it like players 1-4's */
}
