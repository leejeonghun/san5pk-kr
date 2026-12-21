// Copyright 2026 jeonghun

#ifndef SAN5PK_KR_WINMM_KR_GAME_DATA_H_
#define SAN5PK_KR_WINMM_KR_GAME_DATA_H_

#include <cstdint>

namespace kr {

extern const char kSpecialNames401[14][9];
extern const uint32_t kOrigSpecialPtrs401[14];

extern const char* const kWindowSizeStrings2[2];
extern const uint32_t kOrigWindowSizePtrs2[2];

extern const uint8_t kOrigSoundModeStr15[15];
extern const char kSoundModeStr15[15];

extern const char* const kSoundTrackNames20[20];
extern const uint32_t kOrigSoundTrackPtrs20[20];

extern const char kCluster1Names[148][9];
extern const uint8_t kCluster1OrigFirst20[20];
extern const uint8_t kCluster1OrigLast20[20];

extern const char kCluster2Names[47][5];
extern const uint8_t kCluster2OrigFirst12[12];
extern const uint8_t kCluster2OrigLast12[12];

extern const char kCluster3Names[352][9];
extern const uint8_t kCluster3OrigFirst20[20];
extern const uint8_t kCluster3OrigLast20[20];

extern const char kRankNames55[55][5];
extern const uint8_t kRanksOrigFirst5[5];
extern const uint8_t kRanksOrigLast5[5];

extern const char kItemNames32[32][13];
extern const uint8_t kItemsOrigFirst16[16];
extern const uint8_t kItemsOrigLast16[16];

extern const char kFormationNames13[13][5];
extern const uint8_t kFormationsOrigFirst5[5];
extern const uint8_t kFormationsOrigLast5[5];

}  // namespace kr

#endif  // SAN5PK_KR_WINMM_KR_GAME_DATA_H_
