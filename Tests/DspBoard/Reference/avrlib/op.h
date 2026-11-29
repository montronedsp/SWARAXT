// Independent legacy host reference, not the new BoardArithmetic implementation.
#pragma once
#include "Engine/ShruthiPort/include_first/avrlib/op.h"
namespace avrlib {
// Preserve the historic host multiply and narrowing in this oracle.
static inline int16_t S16U16MulShift16(int16_t a, uint16_t b)
{
    return static_cast<int16_t>((static_cast<int32_t>(a) * static_cast<uint32_t>(b)) >> 16);
}

static inline int16_t S16U8MulShift8(int16_t a, uint8_t b)
{
    return static_cast<int16_t>((static_cast<int32_t>(a) * static_cast<uint32_t>(b)) >> 8);
}

static inline int16_t S16S8MulShift8(int16_t a, int8_t b)
{
    return static_cast<int16_t>((static_cast<int32_t>(a) * b) >> 8);
}
}
