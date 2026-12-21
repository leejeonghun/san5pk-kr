// Copyright 2026 jeonghun

#include "kr_font.h"

namespace kr {

namespace {

constexpr uint32_t kAllFontRecords = 3478;
constexpr uint32_t kAllFontRecordSize = 30;
constexpr uint32_t kAllFontFileSize = kAllFontRecords * kAllFontRecordSize;

constexpr uint32_t kAnkFontRecords = 96;
constexpr uint32_t kAnkFontRecordSize = 16;
constexpr uint32_t kAnkFontFileSize = kAnkFontRecords * kAnkFontRecordSize;

std::vector<uint8_t> g_all_font;
std::vector<uint8_t> g_ank_font;
bool g_all_loaded = false;
bool g_ank_loaded = false;

bool ReadExactFile(const std::wstring& path, uint32_t expected_size,
                   std::vector<uint8_t>& out) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  LARGE_INTEGER sz = {};
  BOOL ok = GetFileSizeEx(h, &sz);
  if (ok == FALSE || sz.QuadPart != static_cast<LONGLONG>(expected_size)) {
    CloseHandle(h);
    return false;
  }
  out.resize(expected_size);
  DWORD total = 0;
  while (total < expected_size) {
    DWORD chunk = 0;
    if (ReadFile(h, out.data() + total, expected_size - total, &chunk, nullptr) == FALSE ||
        chunk == 0) {
      CloseHandle(h);
      out.clear();
      return false;
    }
    total += chunk;
  }
  CloseHandle(h);
  return true;
}

bool VerifyAllFontHeaders(const std::vector<uint8_t>& buf) {
  for (uint32_t i = 0; i < kAllFontRecords; ++i) {
    const uint32_t row = i / 94;
    const uint32_t col = i % 94;
    const uint8_t exp_lo = static_cast<uint8_t>(0xA1 + col);
    const uint8_t exp_hi = static_cast<uint8_t>((row < 12) ? (0xA1 + row) : (0xA4 + row));
    const uint8_t* rec = buf.data() + i * kAllFontRecordSize;
    if (rec[0] != exp_lo || rec[1] != exp_hi) {
      return false;
    }
  }
  return true;
}

}  // namespace

void LoadFonts(const std::wstring& dll_dir) {
  UnloadFonts();

  const std::wstring all_path = dll_dir + L"all_font.16p";
  if (ReadExactFile(all_path, kAllFontFileSize, g_all_font)) {
    if (VerifyAllFontHeaders(g_all_font)) {
      g_all_loaded = true;
    } else {
      g_all_font.clear();
    }
  }

  const std::wstring ank_path = dll_dir + L"ankfont.dat";
  if (ReadExactFile(ank_path, kAnkFontFileSize, g_ank_font)) {
    g_ank_loaded = true;
  }
}

void UnloadFonts() {
  g_all_loaded = false;
  g_ank_loaded = false;
  g_all_font.clear();
  g_ank_font.clear();
}

bool IsAnkFontLoaded() {
  return g_ank_loaded;
}

int ToKS(uint16_t code) {
  const uint8_t hi = static_cast<uint8_t>(code >> 8);
  const uint8_t lo = static_cast<uint8_t>(code & 0xFF);
  int row = 0;
  if (hi >= 0xA1 && hi <= 0xAC) {
    row = hi - 0xA1;
  } else if (hi >= 0xB0 && hi <= 0xC8) {
    row = hi - 0xA4;
  } else {
    return 0x3B;
  }
  if (lo < 0xA1 || lo > 0xFE) {
    return 0x3B;
  }
  const int idx = row * 0x5E + (lo - 0xA1);
  return (idx >= 0 && idx < static_cast<int>(kAllFontRecords)) ? idx : 0x3B;
}

void GetKanjiGlyph(uint32_t ks_idx, uint8_t* out32) {
  if (out32 == nullptr) return;
  memset(out32, 0, 32);
  if (ks_idx >= kAllFontRecords) {
    ks_idx = 0x3B;
  }
  if (g_all_loaded) {
    memcpy(out32, g_all_font.data() + ks_idx * kAllFontRecordSize + 2, 28);
  } else {
    memset(out32, 0xAA, 28);
  }
}

bool GetAnkGlyph(uint32_t ch, uint8_t* out16) {
  if (!g_ank_loaded || out16 == nullptr || ch < 0x20 || ch > 0x7E) {
    return false;
  }
  memcpy(out16, g_ank_font.data() + (ch - 0x20) * kAnkFontRecordSize, kAnkFontRecordSize);
  return true;
}

}  // namespace kr
