// Copyright 2026 jeonghun

#include "kr_wheel.h"
#include "func_hooker.h"

namespace kr {

namespace {

constexpr int64_t kWheelDelta = WHEEL_DELTA;
constexpr int64_t kMaxAccDelta = kWheelDelta * 32;
constexpr int kMaxRootWalk = 64;
constexpr int kMaxChildWalk = 128;
constexpr int kMaxLinesPerStep = 8;

// Target VAs (San5WPK.exe / San5WPK.exe.unpacked.exe, ImageBase 0x00400000)
constexpr uintptr_t kVaModalLoop      = 0x0040EEF0;  // __cdecl() -> int
constexpr uintptr_t kVaWndProc        = 0x0049C050;  // __stdcall(HWND, UINT, WPARAM, LPARAM)
constexpr uintptr_t kVaGetEventStep   = 0x0049EB97;  // __thiscall(root, Event*) -> int
constexpr uintptr_t kVaSaveCtx        = 0x0049E478;  // __cdecl() -> void*
constexpr uintptr_t kVaSetOrigin      = 0x0049E227;  // __fastcall(view)
constexpr uintptr_t kVaRestoreCtx     = 0x0049E500;  // __cdecl(void*)
constexpr uintptr_t kVaPollMouse      = 0x0049E43F;  // __cdecl(int*, int*, uint32_t*, uint32_t*)
constexpr uintptr_t kVaTick           = 0x0041E2E0;  // __cdecl() -> uint32_t
constexpr uintptr_t kVaGetHScrollMax  = 0x00488B10;  // __thiscall(SelectWindow*) -> uint32_t

constexpr uintptr_t kVaGameHwnd       = 0x004DF5D4;
constexpr uintptr_t kVaOriginX        = 0x004DF6A0;
constexpr uintptr_t kVaOriginY        = 0x004DF6A4;
constexpr uintptr_t kVaModalDone      = 0x004BDE04;
constexpr uintptr_t kVaModalResult    = 0x004BDE08;

constexpr uintptr_t kVaVtVScrollBar   = 0x004AB870;
constexpr uintptr_t kVaVtHScrollBar   = 0x004AB848;
constexpr uintptr_t kVaVScrollNotify  = 0x00488990;
constexpr uintptr_t kVaHScrollNotify  = 0x004888B0;
constexpr uintptr_t kVaScrollerNotify = 0x00487BF0;

// Exact known scrollable Window vtables (only classes owning VScrollBar/HScrollBar)
constexpr uintptr_t kScrollableVtables[] = {
  // SelectWindow(0x004ABA24)는 vtbl[+0x38]이 _purecall인 추상 기반 클래스라 제외한다.
  0x004ABA7Cu,  // BSelectWindow
  0x004ABAD4u,  // HenseiWindow
  0x004AC2B4u,  // GSelectWindow
  0x004ACAD4u,  // ISelectWindow
  0x004ACCC4u,  // KSelectWindow
  0x004AEC2Cu,  // TSelectWindow
  0x004ABC80u,  // SubCmdWindow
  0x004AC524u,  // HexCmdWindow
};

// Event/command IDs used by ScrollBar::vtbl[+0x18]
constexpr int kCmdScrollDown  = 0xE001;
constexpr int kCmdScrollUp    = 0xE002;
constexpr int kCmdScrollRight = 0xE003;
constexpr int kCmdScrollLeft  = 0xE004;

// Expected exact instruction signatures
const uint8_t kSigModalLoop[28] = {
  0x83, 0xEC, 0x14, 0xB9, 0x98, 0xF6, 0x4D, 0x00,
  0xC7, 0x05, 0x04, 0xDE, 0x4B, 0x00, 0x00, 0x00,
  0x00, 0x00, 0xC7, 0x05, 0x08, 0xDE, 0x4B, 0x00,
  0xFF, 0xFF, 0x00, 0x00
};
const uint8_t kSigWndProc[15] = {
  0x53, 0x8B, 0x5C, 0x24, 0x10, 0x55, 0x8B, 0x6C,
  0x24, 0x0C, 0x56, 0x8B, 0x74, 0x24, 0x14
};
const uint8_t kSigGetEventStep[16] = {
  0x55, 0x8B, 0xEC, 0x56, 0x57, 0x8B, 0xF9, 0x83,
  0x79, 0x08, 0x00, 0x74, 0x05, 0xE8, 0x34, 0xDA
};
const uint8_t kSigSaveCtx[14] = {
  0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x56, 0x6A,
  0x20, 0xBE, 0x00, 0x00, 0x00, 0x00
};
const uint8_t kSigSetOrigin[14] = {
  0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10, 0x56, 0x57,
  0x8B, 0x79, 0x18, 0x8D, 0x41, 0x28
};
const uint8_t kSigRestoreCtx[12] = {
  0x55, 0x8B, 0xEC, 0x56, 0x8B, 0x75, 0x08, 0x85,
  0xF6, 0x74, 0x36, 0x56
};
const uint8_t kSigPollMouse[12] = {
  0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x04, 0x8D, 0x45,
  0xFC, 0x50, 0xFF, 0x75
};
const uint8_t kSigTick[14] = {
  0xFF, 0x15, 0x08, 0xB1, 0x4A, 0x00, 0x8B, 0xC8,
  0xB8, 0x1F, 0x85, 0xEB, 0x51, 0xF7
};
const uint8_t kSigGetHScrollMax[13] = {
  0x8B, 0x81, 0xD4, 0x05, 0x00, 0x00, 0x50, 0xE8,
  0xA4, 0xFF, 0xFF, 0xFF, 0xC3
};
const uint8_t kSigVScrollNotify[12] = {
  0x8B, 0x54, 0x24, 0x04, 0x8B, 0x42, 0x04, 0x3D,
  0x01, 0xE0, 0x00, 0x00
};
const uint8_t kSigHScrollNotify[12] = {
  0x8B, 0x54, 0x24, 0x04, 0x8B, 0x42, 0x04, 0x3D,
  0x03, 0xE0, 0x00, 0x00
};
const uint8_t kSigScrollerNotify[12] = {
  0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C, 0x8B, 0x47,
  0x04, 0x3D, 0xFF, 0xFF
};

struct UiEvent {
  int32_t type;
  int32_t id;
  uint32_t time;
  int32_t x;
  int32_t y;
  int32_t pad[3];
};

using ModalLoopFn = int(__cdecl*)();
using WndProcFn = LRESULT(__stdcall*)(HWND, UINT, WPARAM, LPARAM);
using GetEventStepFn = int(__thiscall*)(void* root, UiEvent* ev);
using SaveCtxFn = void*(__cdecl*)();
using SetOriginFn = void(__fastcall*)(void* view);
using RestoreCtxFn = void(__cdecl*)(void* ctx);
using PollMouseFn = int(__cdecl*)(int* x, int* y, uint32_t* lbtn, uint32_t* rbtn);
using TickFn = uint32_t(__cdecl*)();
using GetHScrollMaxColFn = uint32_t(__thiscall*)(void* win);
using NotifyFn = int(__thiscall*)(void* bar, UiEvent* ev);

func_hooker g_hook_modal_loop;
func_hooker g_hook_wndproc;
func_hooker g_hook_get_event_step;

bool g_installed = false;
bool g_busy = false;
std::atomic<bool> g_disabled{ false };
std::atomic<bool> g_pending{ false };
std::atomic<int32_t> g_modal_depth{ 0 };
std::atomic<uint32_t> g_modal_epoch{ 0 };
std::atomic<int64_t> g_acc_v{ 0 };
std::atomic<int64_t> g_acc_h{ 0 };
int64_t g_scaled_v = 0;
int64_t g_scaled_h = 0;

void ClearPendingDeltas() {
  g_pending.store(false, std::memory_order_release);
  g_acc_v.store(0, std::memory_order_relaxed);
  g_acc_h.store(0, std::memory_order_relaxed);
  g_scaled_v = 0;
  g_scaled_h = 0;
}

bool MatchBytes(uintptr_t addr, const uint8_t* sig, size_t len) {
  return memcmp(reinterpret_cast<const void*>(addr), sig, len) == 0;
}

bool VerifyWheelSignatures() {
  struct SigEntry {
    uintptr_t addr;
    const uint8_t* sig;
    size_t len;
  };
  const SigEntry kSigs[] = {
    { kVaModalLoop,      kSigModalLoop,      sizeof(kSigModalLoop) },
    { kVaWndProc,        kSigWndProc,        sizeof(kSigWndProc) },
    { kVaGetEventStep,   kSigGetEventStep,   sizeof(kSigGetEventStep) },
    { kVaSaveCtx,        kSigSaveCtx,        sizeof(kSigSaveCtx) },
    { kVaSetOrigin,      kSigSetOrigin,      sizeof(kSigSetOrigin) },
    { kVaRestoreCtx,     kSigRestoreCtx,     sizeof(kSigRestoreCtx) },
    { kVaPollMouse,      kSigPollMouse,      sizeof(kSigPollMouse) },
    { kVaTick,           kSigTick,           sizeof(kSigTick) },
    { kVaGetHScrollMax,  kSigGetHScrollMax,  sizeof(kSigGetHScrollMax) },
    { kVaVScrollNotify,  kSigVScrollNotify,  sizeof(kSigVScrollNotify) },
    { kVaHScrollNotify,  kSigHScrollNotify,  sizeof(kSigHScrollNotify) },
    { kVaScrollerNotify, kSigScrollerNotify, sizeof(kSigScrollerNotify) },
  };
  for (const auto& entry : kSigs) {
    if (!MatchBytes(entry.addr, entry.sig, entry.len)) {
      return false;
    }
  }
  const uint32_t vscroll_slot18 = *reinterpret_cast<const uint32_t*>(kVaVtVScrollBar + 0x18);
  const uint32_t hscroll_slot18 = *reinterpret_cast<const uint32_t*>(kVaVtHScrollBar + 0x18);
  return vscroll_slot18 == kVaVScrollNotify && hscroll_slot18 == kVaHScrollNotify;
}

int64_t ClampScaled(int64_t value, int64_t limit) {
  if (value > limit) return limit;
  if (value < -limit) return -limit;
  return value;
}

void AddClampedDelta(std::atomic<int64_t>& acc, int64_t delta) {
  const int64_t next = ClampScaled(acc.load(std::memory_order_relaxed) + delta, kMaxAccDelta);
  acc.store(next, std::memory_order_relaxed);
}

int GetSystemWheelLines() {
  UINT sys_lines = 3;
  if (!SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &sys_lines, 0)) {
    return 3;
  }
  if (sys_lines == WHEEL_PAGESCROLL) {
    return kMaxLinesPerStep;
  }
  if (sys_lines == 0) return 0;
  if (sys_lines > 32) return 32;
  return static_cast<int>(sys_lines);
}

bool IsModalActive() {
  return g_modal_depth.load(std::memory_order_relaxed) > 0 &&
         *reinterpret_cast<const int32_t*>(kVaModalDone) == 0 &&
         *reinterpret_cast<const uint32_t*>(kVaModalResult) == 0xFFFFu;
}

void* FindChildByVtable(void* win, uintptr_t target_vt) {
  if (!win) return nullptr;
  auto* child = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(win) + 0x48);
  for (int i = 0; child != nullptr && i < kMaxChildWalk; ++i) {
    const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(child);
    if (vt == target_vt) {
      return child;
    }
    child = *reinterpret_cast<uint8_t**>(child + 0x1C);
  }
  return nullptr;
}

bool HitTestWindow(void* view, int cx, int cy) {
  auto save_ctx = reinterpret_cast<SaveCtxFn>(kVaSaveCtx);
  auto set_origin = reinterpret_cast<SetOriginFn>(kVaSetOrigin);
  auto restore_ctx = reinterpret_cast<RestoreCtxFn>(kVaRestoreCtx);

  const auto* bytes = reinterpret_cast<const uint8_t*>(view);
  const int32_t w = *reinterpret_cast<const int32_t*>(bytes + 0x10);
  const int32_t h = *reinterpret_cast<const int32_t*>(bytes + 0x14);
  if (w <= 0 || h <= 0) {
    return false;
  }

  void* ctx = save_ctx();
  if (!ctx) {
    return false;
  }
  set_origin(view);
  const int32_t ox = *reinterpret_cast<const int32_t*>(kVaOriginX);
  const int32_t oy = *reinterpret_cast<const int32_t*>(kVaOriginY);
  restore_ctx(ctx);

  const int32_t rx = cx - ox;
  const int32_t ry = cy - oy;
  return rx >= 0 && rx < w && ry >= 0 && ry < h;
}

bool IsScrollableWindowVtable(uintptr_t vtable) {
  for (uintptr_t known : kScrollableVtables) {
    if (known == vtable) return true;
  }
  return false;
}

// scaled_acc 단위: 1/120 줄 (raw_delta * 줄 수)
int ComputeWheelStepScaled(int64_t& scaled_acc, bool& out_more) {
  out_more = false;
  if (scaled_acc == 0) {
    return 0;
  }

  const int64_t total_lines = scaled_acc / kWheelDelta;
  if (total_lines == 0) {
    return 0;
  }

  int64_t step = total_lines;
  if (step > kMaxLinesPerStep) {
    step = kMaxLinesPerStep;
    out_more = true;
  } else if (step < -kMaxLinesPerStep) {
    step = -kMaxLinesPerStep;
    out_more = true;
  }

  scaled_acc -= step * kWheelDelta;
  return static_cast<int>(step);
}

bool IsVScrollAtLimit(int32_t pos, int32_t min_val,
                      int32_t max_val, int32_t step, bool down) {
  if (down) {
    return static_cast<int64_t>(pos) >=
           static_cast<int64_t>(max_val) - static_cast<int64_t>(step);
  }
  return pos <= min_val;
}

bool IsHScrollAtLimit(uint32_t cur_col, uint32_t max_col, bool right) {
  if (right) {
    return cur_col >= max_col;
  }
  return cur_col <= 1u;
}

bool FindTarget(void* root, bool horiz, void** out_win, void** out_bar,
                uintptr_t* out_bar_vt) {
  *out_win = nullptr;
  *out_bar = nullptr;
  *out_bar_vt = 0;
  if (!root) return false;

  auto poll_mouse = reinterpret_cast<PollMouseFn>(kVaPollMouse);
  int cx = 0;
  int cy = 0;
  uint32_t lbtn = 0;
  uint32_t rbtn = 0;
  poll_mouse(&cx, &cy, &lbtn, &rbtn);
  if ((lbtn | rbtn) != 0) {
    return false;
  }

  const uintptr_t bar_vt = horiz ? kVaVtHScrollBar : kVaVtVScrollBar;
  void* fallback_win = nullptr;
  void* fallback_bar = nullptr;

  auto* v = *reinterpret_cast<uint8_t**>(root);
  for (int i = 0; v != nullptr && i < kMaxRootWalk; ++i) {
    const uintptr_t vt = *reinterpret_cast<const uintptr_t*>(v);
    void* bar = IsScrollableWindowVtable(vt) ? FindChildByVtable(v, bar_vt) : nullptr;
    const bool usable = (bar != nullptr) &&
                        (*reinterpret_cast<const int32_t*>(
                             reinterpret_cast<const uint8_t*>(bar) + 0x60) != 0);

    if (HitTestWindow(v, cx, cy)) {
      if (usable) {
        *out_win = v;
        *out_bar = bar;
        *out_bar_vt = bar_vt;
        return true;
      }
      // 커서 아래 최상단 뷰에 사용 가능한 스크롤바가 없으면 하위 창으로 넘기지 않는다.
      break;
    }

    if (usable && !fallback_win) {
      fallback_win = v;
      fallback_bar = bar;
    }

    // 모달 경계 플래그(view+0x25 bit 0x20): 게임 본체(0x0049EBEA)와 동일하게 중단한다.
    if ((v[0x25] & 0x20u) != 0) {
      break;
    }
    v = *reinterpret_cast<uint8_t**>(v + 0x20);
  }

  if (fallback_win != nullptr) {
    *out_win = fallback_win;
    *out_bar = fallback_bar;
    *out_bar_vt = bar_vt;
    return true;
  }
  return false;
}

bool StillValid(void* root, void* win, void* bar, uintptr_t bar_vt) {
  if (!root || !win || !bar) return false;
  auto* v = *reinterpret_cast<uint8_t**>(root);
  bool found_in_root = false;
  for (int i = 0; v != nullptr && i < kMaxRootWalk; ++i) {
    if (v == win) {
      found_in_root = true;
      break;
    }
    // 모달 경계 플래그(view+0x25 bit 0x20) 뒤의 창은 유효 대상에서 제외한다.
    if ((v[0x25] & 0x20u) != 0) {
      break;
    }
    v = *reinterpret_cast<uint8_t**>(v + 0x20);
  }
  if (!found_in_root) return false;

  const auto* win_bytes = reinterpret_cast<const uint8_t*>(win);
  if ((win_bytes[0x24] & 0x02u) == 0) return false;
  if (FindChildByVtable(win, bar_vt) != bar) return false;
  return *reinterpret_cast<const int32_t*>(
             reinterpret_cast<const uint8_t*>(bar) + 0x60) != 0;
}

bool DispatchAxis(void* root, bool horiz, std::atomic<int64_t>& acc_ref,
                  int64_t& scaled_ref, bool& out_more) {
  out_more = false;
  const int64_t raw_acc = acc_ref.exchange(0, std::memory_order_relaxed);
  if (raw_acc == 0 && scaled_ref == 0) {
    return false;
  }

  // SelectWindow 가로 스크롤(E003/E004)은 호출 1회당 1열 전체를 이동하므로 기본 1열/노치로 처리한다.
  const int lpn = horiz ? 1 : GetSystemWheelLines();
  if (lpn <= 0) {
    acc_ref.store(0, std::memory_order_relaxed);
    scaled_ref = 0;
    return false;
  }

  // raw_delta * 줄 수 단위로 누적해 정수 나눗셈 버림에 따른 누적 오차를 제거한다.
  const int64_t max_scaled = kMaxAccDelta * lpn;
  const int64_t total_scaled = ClampScaled(scaled_ref + raw_acc * lpn, max_scaled);
  int64_t next_scaled = total_scaled;
  const int step = ComputeWheelStepScaled(next_scaled, out_more);
  if (step == 0) {
    scaled_ref = total_scaled;
    return false;
  }

  const uint32_t start_epoch = g_modal_epoch.load(std::memory_order_relaxed);

  void* win = nullptr;
  void* bar = nullptr;
  uintptr_t bar_vt = 0;
  if (!FindTarget(root, horiz, &win, &bar, &bar_vt)) {
    acc_ref.store(0, std::memory_order_relaxed);
    scaled_ref = 0;
    out_more = false;
    return false;
  }

  // PollMouse 내부 메시지 펌프 중 모달이 전환되거나 창이 닫혔는지 SetOrigin 전에 재확인한다.
  if (g_modal_epoch.load(std::memory_order_relaxed) != start_epoch ||
      !IsModalActive() || !StillValid(root, win, bar, bar_vt)) {
    acc_ref.store(0, std::memory_order_relaxed);
    scaled_ref = 0;
    out_more = false;
    return false;
  }

  // 정확한 잔여량(1/120줄 단위)만 유지하고, 펌프 중 새 raw delta가 들어왔으면 acc_ref에 그대로 남는다.
  scaled_ref = next_scaled;

  const int cmd_id = horiz ? (step > 0 ? kCmdScrollRight : kCmdScrollLeft)
                           : (step > 0 ? kCmdScrollDown : kCmdScrollUp);
  const int count = (step > 0) ? step : -step;
  const bool positive_dir = (step > 0);

  auto save_ctx = reinterpret_cast<SaveCtxFn>(kVaSaveCtx);
  auto set_origin = reinterpret_cast<SetOriginFn>(kVaSetOrigin);
  auto restore_ctx = reinterpret_cast<RestoreCtxFn>(kVaRestoreCtx);
  auto tick_fn = reinterpret_cast<TickFn>(kVaTick);
  auto get_hscroll_max = reinterpret_cast<GetHScrollMaxColFn>(kVaGetHScrollMax);

  void* ctx = save_ctx();
  if (!ctx) {
    acc_ref.store(0, std::memory_order_relaxed);
    scaled_ref = 0;
    out_more = false;
    return false;
  }
  set_origin(win);

  int sent = 0;
  bool hit_limit = false;
  for (int i = 0; i < count; ++i) {
    if (g_modal_epoch.load(std::memory_order_relaxed) != start_epoch ||
        !IsModalActive() || !StillValid(root, win, bar, bar_vt)) {
      hit_limit = true;
      break;
    }

    auto* bar_bytes = reinterpret_cast<uint8_t*>(bar);
    if (!horiz) {
      const int32_t pos = *reinterpret_cast<const int32_t*>(bar_bytes + 0x40);
      const int32_t step_v = *reinterpret_cast<const int32_t*>(bar_bytes + 0x48);
      const int32_t min_v = *reinterpret_cast<const int32_t*>(bar_bytes + 0x50);
      const int32_t max_v = *reinterpret_cast<const int32_t*>(bar_bytes + 0x58);
      if (IsVScrollAtLimit(pos, min_v, max_v, step_v, positive_dir)) {
        hit_limit = true;
        break;
      }
    } else {
      const auto* win_bytes = reinterpret_cast<const uint8_t*>(win);
      const uint32_t col_count = *reinterpret_cast<const uint32_t*>(win_bytes + 0x5D4);
      const uint32_t cur_col = *reinterpret_cast<const uint32_t*>(win_bytes + 0x5C4);
      if (col_count <= 1u ||
          IsHScrollAtLimit(cur_col, get_hscroll_max(win), positive_dir)) {
        hit_limit = true;
        break;
      }
    }

    // 이전 화살표 길게 누르기의 가속 카운터 잔류로 줄 수가 튀지 않도록 0으로 초기화한다.
    *reinterpret_cast<uint32_t*>(bar_bytes + 0x98) = 0;
    *reinterpret_cast<uint32_t*>(bar_bytes + 0xD0) = 0;
    *reinterpret_cast<uint32_t*>(bar_bytes + 0x124) = 0;

    UiEvent ev = { 1, cmd_id, tick_fn(), 0, 0, { 0, 0, 0 } };
    auto** vt = *reinterpret_cast<NotifyFn**>(bar);
    vt[0x18 / 4](bar, &ev);
    ++sent;
  }

  restore_ctx(ctx);

  if (hit_limit) {
    const int64_t pending_acc = acc_ref.load(std::memory_order_relaxed);
    const bool same_dir = positive_dir ? (pending_acc > 0) : (pending_acc < 0);
    if (same_dir) {
      acc_ref.store(0, std::memory_order_relaxed);
    }
    scaled_ref = 0;
    out_more = false;
  }

  return sent > 0;
}

void ApplyWheelInner(void* root) {
  g_busy = true;
  g_pending.store(false, std::memory_order_release);

  if (!root || !IsModalActive()) {
    ClearPendingDeltas();
    g_busy = false;
    return;
  }

  bool more_v = false;
  bool more_h = false;
  DispatchAxis(root, false, g_acc_v, g_scaled_v, more_v);
  DispatchAxis(root, true, g_acc_h, g_scaled_h, more_h);

  if (more_v || more_h ||
      g_acc_v.load(std::memory_order_relaxed) != 0 ||
      g_acc_h.load(std::memory_order_relaxed) != 0) {
    g_pending.store(true, std::memory_order_release);
  }
  g_busy = false;
}

void SafeApplyWheel(void* root) {
#ifdef _MSC_VER
  __try {
#endif
    ApplyWheelInner(root);
#ifdef _MSC_VER
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    g_busy = false;
    ClearPendingDeltas();
    g_disabled.store(true, std::memory_order_relaxed);
  }
#endif
}

int __cdecl Hook_ModalLoop() {
  ClearPendingDeltas();
  g_modal_depth.fetch_add(1, std::memory_order_relaxed);
  g_modal_epoch.fetch_add(1, std::memory_order_relaxed);
  int ret = 0xFFFF;
#ifdef _MSC_VER
  __try {
#endif
    ret = g_hook_modal_loop.trampoline<ModalLoopFn>()();
#ifdef _MSC_VER
  } __finally {
    g_modal_depth.fetch_sub(1, std::memory_order_relaxed);
    g_modal_epoch.fetch_add(1, std::memory_order_relaxed);
    ClearPendingDeltas();
  }
#else
  g_modal_depth.fetch_sub(1, std::memory_order_relaxed);
  g_modal_epoch.fetch_add(1, std::memory_order_relaxed);
  ClearPendingDeltas();
#endif
  return ret;
}

LRESULT __stdcall Hook_WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  if (g_installed && !g_disabled.load(std::memory_order_relaxed) &&
      (msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL)) {
    HWND game_hwnd = *reinterpret_cast<HWND*>(kVaGameHwnd);
    if (game_hwnd != nullptr && hwnd == game_hwnd) {
      if (!IsModalActive()) {
        // 모달 루프 밖에서 들어온 휠 입력이 나중에 열린 목록 창을 스크롤하지 않도록 무시한다.
        if (!g_busy) {
          ClearPendingDeltas();
        }
        return g_hook_wndproc.trampoline<WndProcFn>()(hwnd, msg, wparam, lparam);
      }

      const int delta = static_cast<int>(GET_WHEEL_DELTA_WPARAM(wparam));
      if (delta != 0) {
        if (msg == WM_MOUSEWHEEL) {
          const bool shift = (LOWORD(wparam) & MK_SHIFT) != 0;
          AddClampedDelta(shift ? g_acc_h : g_acc_v, -delta);
        } else {
          AddClampedDelta(g_acc_h, delta);
        }
        g_pending.store(true, std::memory_order_release);
      }
      return 0;
    }
  }
  return g_hook_wndproc.trampoline<WndProcFn>()(hwnd, msg, wparam, lparam);
}

int __fastcall Hook_GetEventStep(void* root, void* /*edx*/, UiEvent* ev) {
  if (g_pending.load(std::memory_order_acquire) &&
      !g_busy && !g_disabled.load(std::memory_order_relaxed)) {
    SafeApplyWheel(root);
  }
  return g_hook_get_event_step.trampoline<GetEventStepFn>()(root, ev);
}
}  // namespace

void ApplyWheelPatches() {
  if (g_installed) {
    return;
  }

  if (!VerifyWheelSignatures()) {
    return;
  }

  g_busy = false;
  g_disabled.store(false, std::memory_order_relaxed);
  g_modal_depth.store(0, std::memory_order_relaxed);
  g_modal_epoch.store(0, std::memory_order_relaxed);
  ClearPendingDeltas();

  if (!g_hook_modal_loop.install_trampoline(
          reinterpret_cast<FARPROC>(kVaModalLoop),
          reinterpret_cast<FARPROC>(Hook_ModalLoop), 8, 0) ||
      !g_hook_wndproc.install_trampoline(
          reinterpret_cast<FARPROC>(kVaWndProc),
          reinterpret_cast<FARPROC>(Hook_WndProc), 5, 0) ||
      !g_hook_get_event_step.install_trampoline(
          reinterpret_cast<FARPROC>(kVaGetEventStep),
          reinterpret_cast<FARPROC>(Hook_GetEventStep), 5, 0)) {
    UndoWheelPatches();
    return;
  }

  g_installed = true;
}

void UndoWheelPatches() {
  g_installed = false;
  g_pending.store(false, std::memory_order_release);
  g_hook_get_event_step.release();
  g_hook_wndproc.release();
  g_hook_modal_loop.release();
  g_busy = false;
  g_disabled.store(false, std::memory_order_relaxed);
  g_modal_depth.store(0, std::memory_order_relaxed);
  g_modal_epoch.store(0, std::memory_order_relaxed);
  ClearPendingDeltas();
}

}  // namespace kr
