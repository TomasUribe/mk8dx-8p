#pragma once

#include <common.hpp>

/*
 * Lakitu for players 5-8 (layers58): the start signal, the lap sign, the wrong-way sign and the finish flag. The game makes one Lakitu per
 * view (JugemObj: +0x168 = view, +0x169 = kart), drawn in that view only, for the four views of its view table.
 */
namespace mk8p::lakitu {
    void AfterCreate(u8* director);              /* after 7E9D40(JugemDirector): one more for each of players 5-8 */
    bool ViewToSet(u32 view, u32& gameView);     /* true for views 4-7: 10F120(lakitu, view) switches those off, so it gets a view it knows */
    void AfterSetView(u8* lakitu, u32 view);     /* and this puts the real one in */
}
