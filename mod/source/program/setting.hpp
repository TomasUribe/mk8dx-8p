#pragma once

#include "common.hpp"

#define EXL_MODULE_NAME "mk8dx-8p"

#define EXL_DEBUG
#define EXL_USE_FAKEHEAP

/*
#define EXL_SUPPORTS_REBOOTPAYLOAD
*/

namespace exl::setting {
    /* How large the fake .bss heap will be. */
    constexpr size_t HeapSize = 0x5000;

    /* How large the JIT area will be for hooks. One trampoline per trampoline/inline hook, 200 bytes
     * each: 0x1000 held 20 and run 9 (0.5.3, 23 hooks) aborted at boot; 0x2000 holds 40, 0x4000 81 (0.9.0:
     * 41 install sites with hud58), 0x8000 163 (0.13.0-beta.9: full with the test words on). */
    constexpr size_t JitSize = 0xC000;

    /* How large the area will be inline hook pool. */
    constexpr size_t InlinePoolSize = 0x1000;

    /* How large the formatting buffer should be for logging. The buffer will be on the stack. */
    constexpr size_t LogBufferSize = 512;

    /* Sanity checks. */
    static_assert(ALIGN_UP(JitSize, PAGE_SIZE) == JitSize, "");
    static_assert(ALIGN_UP(InlinePoolSize, PAGE_SIZE) == InlinePoolSize, "");
}
