#include "npad.hpp"

namespace mk8p::npad {

    bool Read(u32 id, u32& style, StateRaw& st) {
        st = {};
        style = nn::hid::GetNpadStyleSet(id).bits;
        if (style & (1 << 0))      nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadFullKeyState*>(&st), id);
        else if (style & (1 << 2)) nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadJoyDualState*>(&st), id);
        else if (style & (1 << 3)) nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadJoyLeftState*>(&st), id);
        else if (style & (1 << 4)) nn::hid::GetNpadState(reinterpret_cast<nn::hid::NpadJoyRightState*>(&st), id);
        else return false;
        TurnSideways(style, st);
        return (st.attributes & 1) != 0;
    }
}
