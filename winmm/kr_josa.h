// Copyright 2026 jeonghun

#ifndef SAN5PK_KR_WINMM_KR_JOSA_H_
#define SAN5PK_KR_WINMM_KR_JOSA_H_

#include <cstdint>

namespace kr {

// Derives the last 2 output bytes from (DAT_004da754 .. DAT_004da758).
void GetOutputTail(uint8_t tail[3]);

// Returns the CP949 postposition string for 0x02 0x7A..0x8A (idx = 0..16).
const char* GetPaCP949(const uint8_t tail[3], uint32_t idx, bool digit_fallback);

}  // namespace kr

#endif  // SAN5PK_KR_WINMM_KR_JOSA_H_
