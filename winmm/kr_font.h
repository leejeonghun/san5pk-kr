// Copyright 2026 jeonghun

#ifndef SAN5PK_KR_WINMM_KR_FONT_H_
#define SAN5PK_KR_WINMM_KR_FONT_H_

#include <string>
#include <cstdint>

namespace kr {

void LoadFonts(const std::wstring& dll_dir);
void UnloadFonts();

bool IsAnkFontLoaded();

// Sam5 1070:82C0 ToKS with trailing-byte range guard.
int ToKS(uint16_t code);

// Fills 32-byte 16x16 buffer from all_font.16p (2B header skipped, 28B copied, 4B zero-padded).
void GetKanjiGlyph(uint32_t ks_idx, uint8_t* out32);

// Fills 16-byte 8x16 buffer from ankfont.dat for 0x20..0x7E. Returns false to fall back.
bool GetAnkGlyph(uint32_t ch, uint8_t* out16);

}  // namespace kr

#endif  // SAN5PK_KR_WINMM_KR_FONT_H_
