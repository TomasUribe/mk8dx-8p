#pragma once

#include <common.hpp>
#include "npad_layout.hpp"

namespace nn::hid {
    struct NpadFullKeyState;
    struct NpadJoyDualState;
    struct NpadJoyLeftState;
    struct NpadJoyRightState;
    struct NpadHandheldState;
    struct NpadStyleSet { u32 bits; };
    NpadStyleSet GetNpadStyleSet(u32 const& id);
    void GetNpadState(NpadFullKeyState* out, u32 const& id);
    void GetNpadState(NpadJoyDualState* out, u32 const& id);
    void GetNpadState(NpadJoyLeftState* out, u32 const& id);
    void GetNpadState(NpadJoyRightState* out, u32 const& id);
    void GetNpadState(NpadHandheldState* out, u32 const& id);
    void SetSupportedNpadIdType(u32 const* ids, unsigned long count);
    void DisconnectNpad(u32 const& id);
    /* rumble58 (imports of the game: SDK 4.x signatures) */
    struct NpadStyleTag;
    struct VibrationDeviceHandle { u32 storage; };
    struct VibrationValue { float amplitudeLow, frequencyLow, amplitudeHigh, frequencyHigh; };
}
namespace nn::util {
    template<int N, typename Tag> struct BitFlagSet { u32 field[N / 32]; };
}
namespace nn::hid {
    int GetVibrationDeviceHandles(VibrationDeviceHandle* out, int count, u32 const& id, nn::util::BitFlagSet<32, NpadStyleTag> style);
    void InitializeVibrationDevice(VibrationDeviceHandle const& handle);
    void SendVibrationValue(VibrationDeviceHandle const& handle, VibrationValue const& value);
}

namespace mk8p::npad {

    /* Layout shared by every nn::hid::Npad*State in SDK 4.x. */
    struct StateRaw {
        s64 sampling;
        u64 buttons;
        s32 lx, ly, rx, ry;
        u32 attributes;
        u32 pad;
    };

    constexpr s32 StickMax = 0x7FFF;

    /* Reads controller `id` (0 = No1) in whatever style it is attached as; a single Joy-Con's state is turned to the
     * full controller's buttons and left stick (npad_layout.hpp). Returns true if connected. */
    bool Read(u32 id, u32& style, StateRaw& st);
}
