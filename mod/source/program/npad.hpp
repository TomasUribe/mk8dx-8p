#pragma once

#include <common.hpp>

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

    /* nn::hid::NpadButton bits (SDK 4.x). */
    enum Button : u64 {
        A = 1ul << 0, B = 1ul << 1, X = 1ul << 2, Y = 1ul << 3,
        StickL = 1ul << 4, StickR = 1ul << 5, L = 1ul << 6, R = 1ul << 7,
        ZL = 1ul << 8, ZR = 1ul << 9, Plus = 1ul << 10, Minus = 1ul << 11,
        Left = 1ul << 12, Up = 1ul << 13, Right = 1ul << 14, Down = 1ul << 15,
        LeftSL = 1ul << 24, LeftSR = 1ul << 25, RightSL = 1ul << 26, RightSR = 1ul << 27,
    };

    constexpr s32 StickMax = 0x7FFF;

    /* Reads controller `id` (0 = No1) in whatever style it is attached as. Returns true if connected. */
    bool Read(u32 id, u32& style, StateRaw& st);
}
