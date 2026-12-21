// Copyright 2026 jeonghun

#include "kr_moji_ui.h"
#include "code_patcher.h"
#include "func_hooker.h"
#include "kr_moji_logic.h"
#include "kr_moji_tables.h"

namespace kr {

namespace {

int PaletteCellAt(int x, int y) {
  constexpr int kOriginX = 0xA0;
  constexpr int kOriginY = 0xA0;
  constexpr int kCellW = 0x40;
  constexpr int kCellH = 0x14;
  constexpr int kCols = 5;
  constexpr int kRows = 8;
  if (x < kOriginX || x >= kOriginX + kCols * kCellW ||
      y < kOriginY || y >= kOriginY + kRows * kCellH) {
    return -1;
  }
  return ((y - kOriginY) / kCellH) * kCols + ((x - kOriginX) / kCellW);
}

int TabAt(int x, int y) {
  constexpr int kTabX = 0x1EA;
  constexpr int kTabW = 0x28;
  constexpr int kTabH = 0x14;
  if (x < kTabX || x >= kTabX + kTabW) {
    return -1;
  }
  if (y >= 0xA0 && y < 0xA0 + kTabH) return moji::kTabJamo;
  if (y >= 0xBE && y < 0xBE + kTabH) return moji::kTabAlnum;
  if (y >= 0xDC && y < 0xDC + kTabH) return moji::kTabSymbol;
  return -1;
}

uint16_t CellCode(int tab, int cell) {
  if (cell < 0 || cell >= 40) return 0;
  if (tab == moji::kTabJamo) {
    if (cell < 19) return moji::kTbl_cho[cell];
    return static_cast<uint16_t>(0xA4BFu + static_cast<uint16_t>(cell - 19));
  }
  if (tab == moji::kTabAlnum) return moji::kTbl_alnum[cell];
  if (tab == moji::kTabSymbol) return moji::kTbl_sym[cell];
  return 0;
}

bool IsWin31EmptyName(const uint16_t* name, int slots) {
  if (!name || slots <= 0) return true;
  for (int i = 0; i < slots; ++i) {
    if (name[i] != 0 && name[i] != 0xA1A1u) {
      return false;
    }
  }
  return true;
}

// MojiWindow hook targets (San5WPK.exe / San5WPK.exe.unpacked.exe, ImageBase 0x00400000)
constexpr uintptr_t kVaMojiOpen      = 0x00494220;
constexpr uintptr_t kVaMojiShowCtx   = 0x004943E8;
constexpr uintptr_t kVaMojiShowCall  = 0x00494401;
constexpr uintptr_t kVaMojiDrawCats  = 0x004944F0;
constexpr uintptr_t kVaMojiDrawGrid  = 0x00497220;
constexpr uintptr_t kVaMojiDrawWin   = 0x00497470;
constexpr uintptr_t kVaMojiEvent     = 0x00497830;
constexpr uintptr_t kVaMojiHover     = 0x00497AD0;

// New officer creation step table (0x00498BF0 -> 0x004CC960[0..5])
constexpr uintptr_t kVaOfficerCreate = 0x00498BF0;
constexpr uintptr_t kVaStepYomi0     = 0x004CC968;  // [2] -> 0x00496DE0
constexpr uintptr_t kVaStepYomi1     = 0x004CC974;  // [5] -> 0x00496DE0
constexpr uint32_t  kVaMojiMode1Wrap = 0x00496DE0u;

// Globals & drawing primitives
constexpr uintptr_t kVaNameBuf       = 0x004DEFE4;  // DWORD x 6
constexpr uintptr_t kVaScreenLockMgr = 0x004DF698;
constexpr uintptr_t kVaBgColor1      = 0x004C4600;
constexpr uintptr_t kVaBgColor2      = 0x004C45FC;

constexpr uintptr_t kVaWindowShow    = 0x0040D2D0;  // __thiscall(win)
constexpr uintptr_t kVaRemoveChild   = 0x0049DF4D;  // __thiscall(win, child)
constexpr uintptr_t kVaFillRect      = 0x00412650;  // __thiscall(canvas, x, y, w, h, bg1, bg2, flag)
constexpr uintptr_t kVaDrawFrame     = 0x00412770;  // __thiscall(canvas, x, y, w, h, style)
constexpr uintptr_t kVaDrawLine      = 0x00411DB0;  // __thiscall(canvas, x1, y1, x2, y2, color)
constexpr uintptr_t kVaSetColor      = 0x00411960;  // __thiscall(canvas, fg, bg)
constexpr uintptr_t kVaGetMessage    = 0x00477C60;  // __cdecl(msg_id)
constexpr uintptr_t kVaDrawGlyph     = 0x00493DD0;  // __cdecl(canvas, x, y, code, color)
constexpr uintptr_t kVaDrawPrintf    = 0x004125F0;  // __cdecl(canvas, x, y, fmt, ...)
constexpr uintptr_t kVaDrawTextBtn   = 0x00485680;  // __cdecl(x, y, w, h, text, bg, pressed, fg)
constexpr uintptr_t kVaLock          = 0x0049E2CC;  // __thiscall(mgr)
constexpr uintptr_t kVaUnlock        = 0x0049E2B5;  // __thiscall(mgr)
constexpr uintptr_t kVaGetMouse      = 0x0049E2E1;  // __thiscall(mgr, &x, &y, &lbtn, &rbtn)

constexpr int kOffCanvas    = 0x4C;
constexpr int kOffCursor    = 0x84;
constexpr int kOffMode      = 0x88;
constexpr int kOffInputOn   = 0x98;
constexpr int kOffBtnOk     = 0xA0;  // ID 200
constexpr int kOffBtnCancel = 0xA4;  // ID 201
constexpr int kOffBtnDel    = 0xA8;  // ID 100
constexpr int kOffBtnPrev   = 0xAC;  // ID 101
constexpr int kOffBtnNext   = 0xB0;  // ID 102

constexpr int kCtrlOffX       = 0x08;
constexpr int kCtrlOffY       = 0x0C;
constexpr int kCtrlOffW       = 0x10;
constexpr int kCtrlOffH       = 0x14;
constexpr int kCtrlOffFlags   = 0x24;
constexpr int kCtrlOffEnabled = 0x34;
constexpr uint32_t kCtrlFlagVisible = 0x02u;

const uint8_t kSigMojiOpen[7] = {
  0x6A, 0xFF, 0x68, 0x66, 0x91, 0x4A, 0x00
};
const uint8_t kSigMojiShowCtx[30] = {
  0x89, 0x57, 0x7C, 0xC7, 0x87, 0x80, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x89, 0x87, 0x94, 0x00, 0x00, 0x00, 0x89,
  0x87, 0x90, 0x00, 0x00, 0x00, 0xE8, 0xCA, 0x8E, 0xF7, 0xFF
};
const uint8_t kSigMojiDrawCats[6] = {
  0x56, 0x57, 0x8B, 0xF9, 0x33, 0xF6
};
const uint8_t kSigMojiDrawGrid[5] = {
  0x51, 0x56, 0x57, 0x8B, 0xF9
};
const uint8_t kSigMojiDrawWin[6] = {
  0x51, 0x53, 0x56, 0x57, 0x8B, 0xF9
};
const uint8_t kSigMojiEvent[8] = {
  0x53, 0x56, 0x8B, 0xF1, 0x8B, 0x4C, 0x24, 0x0C
};
const uint8_t kSigMojiHover[10] = {
  0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x98, 0x00, 0x00, 0x00, 0x00
};
const uint8_t kSigMojiGetMouse[16] = {
  0x55, 0x8B, 0xEC, 0x56, 0x57, 0x8B, 0x75, 0x0C,
  0xFF, 0x75, 0x14, 0xFF, 0x75, 0x10, 0x56, 0x8B
};
const uint8_t kSigOfficerCreate[8] = {
  0x83, 0xEC, 0x30, 0xE8, 0x58, 0x45, 0xFF, 0xFF
};

struct TabSpec {
  int y;
  uint32_t bg;
  const char* label;
};

// Win3.1 Sam5.exe FUN_1050_a5fe / 1070:72ec..72f8
const TabSpec kTabs[3] = {
  { 0xA0, 0x86u, "한글" },
  { 0xBE, 0x80u, "영수" },
  { 0xDC, 0x87u, "기호" },
};

using FnOpen        = void(__fastcall*)(void* self, void*, int mode);
using FnShowWindow  = void(__fastcall*)(void* self, void*);
using FnRemoveChild = void(__fastcall*)(void* self, void*, void* child);
using FnDrawCats    = void(__fastcall*)(void* self, void*);
using FnDrawGrid    = void(__fastcall*)(void* self, void*);
using FnDrawWin     = void(__fastcall*)(void* self, void*);
using FnEvent       = void(__fastcall*)(void* self, void*, int* ev);
using FnHover       = void(__fastcall*)(void* self, void*, int param);

using FnFillRect    = void(__fastcall*)(void* canvas, void*, int x, int y, int w, int h,
                                        uint32_t bg1, uint32_t bg2, int flag);
using FnDrawFrame   = void(__fastcall*)(void* canvas, void*, int x, int y, int w, int h,
                                        int style);
using FnDrawLine    = void(__fastcall*)(void* canvas, void*, int x1, int y1, int x2, int y2,
                                        uint32_t color);
using FnSetColor    = void(__fastcall*)(void* canvas, void*, uint32_t fg, uint32_t bg);
using FnGetMessage  = const char*(__cdecl*)(uint32_t msg_id);
using FnDrawGlyph   = void(__cdecl*)(void* canvas, int x, int y, uint32_t code, uint32_t color);
using FnDrawPrintf  = void(__cdecl*)(void* canvas, int x, int y, const char* fmt, ...);
using FnDrawTextBtn = void(__cdecl*)(int x, int y, int w, int h, const char* text,
                                     uint32_t bg_color, int pressed, uint32_t fg_color);
using FnLockUnlock  = void(__fastcall*)(void* mgr);
using FnGetMouse    = void(__fastcall*)(void* mgr, void*, int* x, int* y,
                                        uint32_t* lbtn, uint32_t* rbtn);

func_hooker g_hook_open;
func_hooker g_hook_draw_cats;
func_hooker g_hook_draw_grid;
func_hooker g_hook_draw_win;
func_hooker g_hook_event;
func_hooker g_hook_hover;
code_patcher g_patch_show_call;
code_patcher g_patch_yomi0;
code_patcher g_patch_yomi1;
bool g_patched_show_call = false;
bool g_patched_yomi0 = false;
bool g_patched_yomi1 = false;
bool g_installed = false;

moji::Composer g_composer(moji::kDefaultTables);

inline bool MatchBytes(uintptr_t va, const uint8_t* expected, size_t len) {
  return memcmp(reinterpret_cast<const void*>(va), expected, len) == 0;
}

inline int GetMode(void* self) {
  return *reinterpret_cast<const int*>(static_cast<const uint8_t*>(self) + kOffMode);
}

inline void* GetCanvas(void* self) {
  return static_cast<uint8_t*>(self) + kOffCanvas;
}

inline uint8_t* GetChildPtr(void* self, int offset) {
  return *reinterpret_cast<uint8_t* const*>(static_cast<const uint8_t*>(self) + offset);
}

inline void SetButtonRect(uint8_t* btn, int x, int y, int w, int h) {
  if (!btn) return;
  *reinterpret_cast<int*>(btn + kCtrlOffX) = x;
  *reinterpret_cast<int*>(btn + kCtrlOffY) = y;
  *reinterpret_cast<int*>(btn + kCtrlOffW) = w;
  *reinterpret_cast<int*>(btn + kCtrlOffH) = h;
}

inline void DetachAndHideButton(void* self, uint8_t* btn) {
  if (!btn) return;
  reinterpret_cast<FnRemoveChild>(kVaRemoveChild)(self, nullptr, btn);
  *reinterpret_cast<uint32_t*>(btn + kCtrlOffFlags) &= ~kCtrlFlagVisible;
  *reinterpret_cast<uint32_t*>(btn + kCtrlOffEnabled) = 0u;
}

inline bool IsActive(void* self) {
  return g_installed && GetMode(self) != 1;
}

inline uint32_t BgColor1() {
  return *reinterpret_cast<const uint32_t*>(kVaBgColor1);
}

inline uint32_t BgColor2() {
  return *reinterpret_cast<const uint32_t*>(kVaBgColor2);
}

inline void LockScreen() {
  reinterpret_cast<FnLockUnlock>(kVaLock)(reinterpret_cast<void*>(kVaScreenLockMgr));
}

inline void UnlockScreen() {
  reinterpret_cast<FnLockUnlock>(kVaUnlock)(reinterpret_cast<void*>(kVaScreenLockMgr));
}

uint32_t PaletteCellBg(int tab, int cell) {
  if (tab == moji::kTabJamo) {
    return (cell < 19) ? 0x86u : 0x88u;
  }
  if (tab == moji::kTabAlnum) {
    return 0x80u;
  }
  return 0x87u;
}

void DrawPaletteCellUnlocked(int tab, int cell, int pressed) {
  if (cell < 0 || cell >= 40) return;
  auto draw_btn = reinterpret_cast<FnDrawTextBtn>(kVaDrawTextBtn);
  const uint16_t code = CellCode(tab, cell);
  char text[3] = {
    static_cast<char>((code >> 8) & 0xFFu),
    static_cast<char>(code & 0xFFu),
    '\0',
  };
  const int x = 0xA0 + (cell % 5) * 0x40;
  const int y = 0xA0 + (cell / 5) * 0x14;
  draw_btn(x, y, 0x40, 0x14, text, PaletteCellBg(tab, cell), pressed, 0x0Fu);
}

void DrawTabButtonUnlocked(int t, int pressed, uint32_t fg) {
  if (t < 0 || t >= 3) return;
  auto draw_btn = reinterpret_cast<FnDrawTextBtn>(kVaDrawTextBtn);
  draw_btn(0x1EA, kTabs[t].y, 0x28, 0x14, kTabs[t].label, kTabs[t].bg, pressed, fg);
}

void DrawPaletteUnlocked() {
  const int tab = g_composer.tab();
  for (int cell = 0; cell < 40; ++cell) {
    DrawPaletteCellUnlocked(tab, cell, 0);
  }
  for (int t = 0; t < 3; ++t) {
    const int pressed = (tab == t) ? 1 : 0;
    const uint32_t fg = (tab == t) ? 0x0Fu : 0x0Eu;
    DrawTabButtonUnlocked(t, pressed, fg);
  }
}

void SyncAndRedrawUnlocked(void* self) {
  auto fill_rect = reinterpret_cast<FnFillRect>(kVaFillRect);
  auto draw_glyph = reinterpret_cast<FnDrawGlyph>(kVaDrawGlyph);
  auto draw_line = reinterpret_cast<FnDrawLine>(kVaDrawLine);

  const int slots = g_composer.slots();
  auto* name_buf = reinterpret_cast<uint32_t*>(kVaNameBuf);
  for (int i = 0; i < slots; ++i) {
    name_buf[i] = g_composer.name(i);
  }
  *reinterpret_cast<int*>(static_cast<uint8_t*>(self) + kOffCursor) = g_composer.cursor();

  void* canvas = GetCanvas(self);
  const uint32_t bg1 = BgColor1();
  const uint32_t bg2 = BgColor2();
  const int x0 = (GetMode(self) == 2) ? 0xB4 : 0xD4;

  for (int i = 0; i < slots; ++i) {
    const int x = x0 + i * 0x10;
    fill_rect(canvas, nullptr, x, 0x60, 0x10, 0x10, bg1, bg2, 0);
    const uint16_t code = g_composer.disp(i);
    if (code != 0) {
      draw_glyph(canvas, x, 0x60, code, 0x40Fu);
    }
    fill_rect(canvas, nullptr, x, 0x74, 0x10, 1, bg1, bg2, 0);
  }

  const int cur = g_composer.cursor();
  if (cur >= 0 && cur < slots) {
    const int cx = x0 + cur * 0x10;
    draw_line(canvas, nullptr, cx, 0x74, cx + 0x0F, 0x74, 0x0Fu);
  }
}

void SyncAndRedraw(void* self) {
  LockScreen();
  SyncAndRedrawUnlocked(self);
  UnlockScreen();
}

int __cdecl Stub_SkipYomi() {
  return 1;
}

void __fastcall Hook_MojiShowWindow(void* self, void*) {
  if (IsActive(self)) {
    // Win3.1 Sam5.exe FUN_1050_a5fe button layout:
    //   ID 100 (지움) -> (0x6E, 0xA0), ID 200 (결정) -> (0x1A8, 0x5E), ID 201 (중지) -> (0x1D0, 0x5E)
    //   ID 101/102 (앞장/다음) are hidden and detached until Close deletes them.
    SetButtonRect(GetChildPtr(self, kOffBtnDel), 0x6E, 0xA0, 0x28, 0x14);
    SetButtonRect(GetChildPtr(self, kOffBtnOk), 0x1A8, 0x5E, 0x28, 0x14);
    SetButtonRect(GetChildPtr(self, kOffBtnCancel), 0x1D0, 0x5E, 0x28, 0x14);
    DetachAndHideButton(self, GetChildPtr(self, kOffBtnPrev));
    DetachAndHideButton(self, GetChildPtr(self, kOffBtnNext));
  }
  reinterpret_cast<FnShowWindow>(kVaWindowShow)(self, nullptr);
}

void __fastcall Hook_MojiOpen(void* self, void*, int mode) {
  if (g_installed && mode != 1) {
    const int slots = (mode == 2) ? 6 : 4;
    uint16_t init[moji::Composer::kMaxSlots] = {};
    const auto* name_buf = reinterpret_cast<const uint32_t*>(kVaNameBuf);
    for (int i = 0; i < slots; ++i) {
      init[i] = static_cast<uint16_t>(name_buf[i] & 0xFFFFu);
    }
    g_composer.Reset(slots, init);
  }
  g_hook_open.trampoline<FnOpen>()(self, nullptr, mode);
}

void __fastcall Hook_MojiDrawCats(void* self, void*) {
  if (!IsActive(self)) {
    g_hook_draw_cats.trampoline<FnDrawCats>()(self, nullptr);
    return;
  }
  DrawPaletteUnlocked();
}

void __fastcall Hook_MojiDrawGrid(void* self, void*) {
  if (!IsActive(self)) {
    g_hook_draw_grid.trampoline<FnDrawGrid>()(self, nullptr);
    return;
  }
  // Win3.1 레이아웃에는 우측 문자 그리드 및 안내 패널이 없음
}

void __fastcall Hook_MojiDrawWin(void* self, void*) {
  if (!IsActive(self)) {
    g_hook_draw_win.trampoline<FnDrawWin>()(self, nullptr);
    return;
  }

  void* canvas = GetCanvas(self);
  auto fill_rect = reinterpret_cast<FnFillRect>(kVaFillRect);
  auto draw_frame = reinterpret_cast<FnDrawFrame>(kVaDrawFrame);
  auto set_color = reinterpret_cast<FnSetColor>(kVaSetColor);
  auto get_message = reinterpret_cast<FnGetMessage>(kVaGetMessage);
  auto draw_printf = reinterpret_cast<FnDrawPrintf>(kVaDrawPrintf);

  const uint32_t bg1 = BgColor1();
  const uint32_t bg2 = BgColor2();

  // Win3.1 Sam5.exe FUN_1050_a3d2 3영역 레이아웃
  fill_rect(canvas, nullptr, 0x60, 0x40, 0x124, 0x50, bg1, bg2, 0);
  draw_frame(canvas, nullptr, 0x60, 0x40, 0x124, 0x50, 0);
  fill_rect(canvas, nullptr, 0x180, 0x40, 0xA0, 0x50, bg1, bg2, 0);
  draw_frame(canvas, nullptr, 0x180, 0x40, 0xA0, 0x50, 0);
  fill_rect(canvas, nullptr, 0x60, 0x8C, 0x1C0, 0xC4, bg1, bg2, 0);
  draw_frame(canvas, nullptr, 0x60, 0x8C, 0x1C0, 0xC4, 0);

  DrawPaletteUnlocked();

  set_color(canvas, nullptr, 0x0Fu, bg2);
  const char* prompt = get_message(0x32F5u);
  if (prompt) {
    draw_printf(canvas, 0x6C, 0x4C, "%s", prompt);
  }
  SyncAndRedrawUnlocked(self);
}

// Win3.1 Sam5.exe(1070:d3ac + 1050:b12c)와 동일하게 마우스를 뗄 때까지 추적한다.
// 0x0049EBEA 이벤트 루프는 좌클릭이 눌려 있는 동안 매 프레임 EventHandle(ev[0]==1)을 호출한다.
void TrackPaletteClick(void* self, int cell0) {
  auto get_mouse = reinterpret_cast<FnGetMouse>(kVaGetMouse);
  void* mgr = reinterpret_cast<void*>(kVaScreenLockMgr);
  const int tab = g_composer.tab();
  bool is_pressed = false;
  int mx = 0;
  int my = 0;
  uint32_t lbtn = 0;
  uint32_t rbtn = 0;

  for (;;) {
    get_mouse(mgr, nullptr, &mx, &my, &lbtn, &rbtn);
    if (lbtn == 0) {
      break;
    }
    const bool inside = (PaletteCellAt(mx, my) == cell0);
    if (inside != is_pressed) {
      is_pressed = inside;
      LockScreen();
      DrawPaletteCellUnlocked(tab, cell0, is_pressed ? 1 : 0);
      UnlockScreen();
    }
  }

  if (is_pressed) {
    LockScreen();
    DrawPaletteCellUnlocked(tab, cell0, 0);
    UnlockScreen();
  }

  const int rel_cell = PaletteCellAt(mx, my);
  if (rel_cell >= 0) {
    g_composer.Click(rel_cell);
    SyncAndRedraw(self);
  }
}

void TrackTabClick(int tab0) {
  auto get_mouse = reinterpret_cast<FnGetMouse>(kVaGetMouse);
  void* mgr = reinterpret_cast<void*>(kVaScreenLockMgr);
  const int old_tab = g_composer.tab();
  bool is_pressed = false;
  int mx = 0;
  int my = 0;
  uint32_t lbtn = 0;
  uint32_t rbtn = 0;

  for (;;) {
    get_mouse(mgr, nullptr, &mx, &my, &lbtn, &rbtn);
    if (lbtn == 0) {
      break;
    }
    if (tab0 != old_tab) {
      const bool inside = (TabAt(mx, my) == tab0);
      if (inside != is_pressed) {
        is_pressed = inside;
        LockScreen();
        DrawTabButtonUnlocked(tab0, is_pressed ? 1 : 0, 0x0Eu);
        UnlockScreen();
      }
    }
  }

  if (tab0 != old_tab && TabAt(mx, my) == tab0) {
    g_composer.SetTab(tab0);
    LockScreen();
    DrawPaletteUnlocked();
    UnlockScreen();
  } else if (tab0 != old_tab && is_pressed) {
    LockScreen();
    DrawTabButtonUnlocked(tab0, 0, 0x0Eu);
    UnlockScreen();
  }
}

void __fastcall Hook_MojiEvent(void* self, void*, int* ev) {
  if (!IsActive(self)) {
    g_hook_event.trampoline<FnEvent>()(self, nullptr, ev);
    return;
  }
  if (!ev || *reinterpret_cast<const int*>(static_cast<const uint8_t*>(self) + kOffInputOn) == 0) {
    return;
  }
  if (ev[0] == 2) {
    // 우클릭 -> 취소 위임
    g_hook_event.trampoline<FnEvent>()(self, nullptr, ev);
    return;
  }
  if (ev[0] != 1) {
    g_hook_event.trampoline<FnEvent>()(self, nullptr, ev);
    return;
  }

  switch (ev[1]) {
    case 100:  // 지움
      g_composer.Backspace();
      SyncAndRedraw(self);
      return;
    case 0x65:  // 이전쪽 무시
    case 0x66:  // 다음쪽 무시
      return;
    case 200: {  // 확인 (Win3.1과 동일하게 전부 0 또는 0xA1A1이면 빈 이름)
      const int slots = g_composer.slots();
      auto* name_buf = reinterpret_cast<uint32_t*>(kVaNameBuf);
      uint16_t cur_name[moji::Composer::kMaxSlots] = {};
      uint32_t saved_tail[moji::Composer::kMaxSlots] = {};
      bool all_zero = true;
      for (int i = 0; i < slots; ++i) {
        cur_name[i] = g_composer.name(i);
        name_buf[i] = cur_name[i];
        if (cur_name[i] != 0) all_zero = false;
      }
      for (int i = slots; i < moji::Composer::kMaxSlots; ++i) {
        saved_tail[i] = name_buf[i];
        name_buf[i] = 0;
      }
      const bool win31_empty = IsWin31EmptyName(cur_name, slots);
      if (win31_empty && !all_zero) {
        uint32_t saved[moji::Composer::kMaxSlots] = {};
        for (int i = 0; i < slots; ++i) {
          saved[i] = name_buf[i];
          name_buf[i] = 0;
        }
        g_hook_event.trampoline<FnEvent>()(self, nullptr, ev);
        for (int i = 0; i < slots; ++i) {
          name_buf[i] = saved[i];
        }
        for (int i = slots; i < moji::Composer::kMaxSlots; ++i) {
          name_buf[i] = saved_tail[i];
        }
        SyncAndRedraw(self);
        return;
      }
      g_hook_event.trampoline<FnEvent>()(self, nullptr, ev);
      for (int i = slots; i < moji::Composer::kMaxSlots; ++i) {
        name_buf[i] = saved_tail[i];
      }
      if (all_zero) {
        SyncAndRedraw(self);
      }
      return;
    }
    case 201:  // 취소 위임
      g_hook_event.trampoline<FnEvent>()(self, nullptr, ev);
      return;
    default:
      break;
  }

  const int x = ev[3];
  const int y = ev[4];
  const int cell = PaletteCellAt(x, y);
  if (cell >= 0) {
    TrackPaletteClick(self, cell);
    return;
  }
  const int tab = TabAt(x, y);
  if (tab >= 0) {
    TrackTabClick(tab);
    return;
  }
}

void __fastcall Hook_MojiHover(void* self, void*, int param) {
  if (!IsActive(self)) {
    g_hook_hover.trampoline<FnHover>()(self, nullptr, param);
    return;
  }
  // 숨겨진 일본어 문자 그리드 하이라이트 방지
}

bool VerifyMojiSignatures() {
  struct Sig {
    uintptr_t va;
    const uint8_t* bytes;
    size_t len;
  };
  const Sig kSigs[] = {
    { kVaMojiOpen,     kSigMojiOpen,     sizeof(kSigMojiOpen) },
    { kVaMojiShowCtx,  kSigMojiShowCtx,  sizeof(kSigMojiShowCtx) },
    { kVaMojiDrawCats, kSigMojiDrawCats, sizeof(kSigMojiDrawCats) },
    { kVaMojiDrawGrid, kSigMojiDrawGrid, sizeof(kSigMojiDrawGrid) },
    { kVaMojiDrawWin,  kSigMojiDrawWin, sizeof(kSigMojiDrawWin) },
    { kVaMojiEvent,    kSigMojiEvent,   sizeof(kSigMojiEvent) },
    { kVaMojiHover,    kSigMojiHover,   sizeof(kSigMojiHover) },
    { kVaGetMouse,     kSigMojiGetMouse, sizeof(kSigMojiGetMouse) },
  };
  for (size_t i = 0; i < _countof(kSigs); ++i) {
    if (!MatchBytes(kSigs[i].va, kSigs[i].bytes, kSigs[i].len)) {
      return false;
    }
  }
  return true;
}

}  // namespace

void ApplyMojiPatches() {
  if (g_installed) {
    return;
  }

  if (!VerifyMojiSignatures()) {
    return;
  }

  uint8_t call_show[5] = { 0xE8, 0, 0, 0, 0 };
  const uint32_t rel_show = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(&Hook_MojiShowWindow) - (kVaMojiShowCall + 5));
  memcpy(call_show + 1, &rel_show, sizeof(rel_show));

  if (!g_patch_show_call.apply(reinterpret_cast<void*>(kVaMojiShowCall),
                               call_show, sizeof(call_show))) {
    return;
  }
  g_patched_show_call = true;

  if (!g_hook_open.install_trampoline(
          reinterpret_cast<FARPROC>(kVaMojiOpen),
          reinterpret_cast<FARPROC>(Hook_MojiOpen), 7, 0) ||
      !g_hook_draw_cats.install_trampoline(
          reinterpret_cast<FARPROC>(kVaMojiDrawCats),
          reinterpret_cast<FARPROC>(Hook_MojiDrawCats), 6, 0) ||
      !g_hook_draw_grid.install_trampoline(
          reinterpret_cast<FARPROC>(kVaMojiDrawGrid),
          reinterpret_cast<FARPROC>(Hook_MojiDrawGrid), 5, 0) ||
      !g_hook_draw_win.install_trampoline(
          reinterpret_cast<FARPROC>(kVaMojiDrawWin),
          reinterpret_cast<FARPROC>(Hook_MojiDrawWin), 6, 0) ||
      !g_hook_event.install_trampoline(
          reinterpret_cast<FARPROC>(kVaMojiEvent),
          reinterpret_cast<FARPROC>(Hook_MojiEvent), 8, 0) ||
      !g_hook_hover.install_trampoline(
          reinterpret_cast<FARPROC>(kVaMojiHover),
          reinterpret_cast<FARPROC>(Hook_MojiHover), 10, 0)) {
    UndoMojiPatches();
    return;
  }
  g_installed = true;

  // Win3.1 한국어판(FUN_1050_f73c)과 동일하게 신무장 생성 시 요미(모드 1) 단계를 건너뛴다.
  if (MatchBytes(kVaOfficerCreate, kSigOfficerCreate, sizeof(kSigOfficerCreate)) &&
      *reinterpret_cast<const uint32_t*>(kVaStepYomi0) == kVaMojiMode1Wrap &&
      *reinterpret_cast<const uint32_t*>(kVaStepYomi1) == kVaMojiMode1Wrap) {
    const uint32_t stub_addr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&Stub_SkipYomi));
    if (g_patch_yomi0.apply(reinterpret_cast<void*>(kVaStepYomi0), &stub_addr, sizeof(stub_addr))) {
      g_patched_yomi0 = true;
    }
    if (g_patch_yomi1.apply(reinterpret_cast<void*>(kVaStepYomi1), &stub_addr, sizeof(stub_addr))) {
      g_patched_yomi1 = true;
    }
  }
}

void UndoMojiPatches() {
  if (g_patched_yomi1) {
    g_patch_yomi1.undo();
    g_patched_yomi1 = false;
  }
  if (g_patched_yomi0) {
    g_patch_yomi0.undo();
    g_patched_yomi0 = false;
  }
  g_hook_hover.release();
  g_hook_event.release();
  g_hook_draw_win.release();
  g_hook_draw_grid.release();
  g_hook_draw_cats.release();
  g_hook_open.release();
  if (g_patched_show_call) {
    g_patch_show_call.undo();
    g_patched_show_call = false;
  }
  g_installed = false;
}

}  // namespace kr
