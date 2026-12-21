// Copyright 2026 jeonghun

#ifndef SAN5PK_KR_WINMM_KR_UI_STRINGS_H_
#define SAN5PK_KR_WINMM_KR_UI_STRINGS_H_

#include <cstdint>

namespace kr {

struct UiStringSite {
  uint32_t insn_va;
  uint8_t insn_len;
  uint8_t imm_offset;
  uint8_t str_idx;
  uint8_t expected[8];
};

struct UiDataPtrSite {
  uint32_t ptr_va;
  uint32_t orig_va;
  uint8_t str_idx;
};

struct ExtraUiTextSite {
  uint32_t insn_va;
  uint8_t insn_len;
  uint8_t imm_offset;
  uint16_t str_idx;
  uint8_t expected[12];
};

struct ExtraDataPtrSite {
  uint32_t ptr_va;
  uint32_t orig_va;
  uint16_t str_idx;
};

struct InPlaceRdataPatch {
  uint32_t va;
  uint8_t len;
  uint8_t orig[16];
  uint8_t patched[16];
};

extern const char* const kUiStrings16[16];
extern const UiStringSite kUiSites21[21];
extern const UiDataPtrSite kUiDataPtrSites[1];

extern const char* const kExtraUiStrings[663];
extern const ExtraUiTextSite kExtraUiTextSites[407];
extern const ExtraDataPtrSite kExtraDataPtrSites[519];
extern const InPlaceRdataPatch kInPlaceRdataPatches[10];

}  // namespace kr

#endif  // SAN5PK_KR_WINMM_KR_UI_STRINGS_H_
