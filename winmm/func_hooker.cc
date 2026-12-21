// Copyright 2016 jeonghun

#include "func_hooker.h"

#pragma pack(push, 1)
struct template_64bit_opcode {
  uint8_t opcode[2];
  uint8_t reserve[4];
  uint64_t target_addr;
};

struct template_32bit_opcode {
  uint8_t opcode;
  uint32_t target_offset;
};
#pragma pack(pop)

func_hooker::~func_hooker() {
  release();
}

void func_hooker::release() {
  unhook();
  if (trampoline_mem_ != nullptr) {
    VirtualFree(trampoline_mem_, 0, MEM_RELEASE);
    trampoline_mem_ = nullptr;
  }
  func_ptr_ = nullptr;
  hook_ptr_ = nullptr;
  hookcode_length_ = 0;
}

bool func_hooker::install(FARPROC func_ptr, FARPROC hook_ptr) {
  bool ready_to_hook = false;

  if (func_ptr != nullptr && hook_ptr != nullptr && func_ptr != hook_ptr) {
    func_ptr_ = func_ptr;
    hook_ptr_ = hook_ptr;

    const addr_t offset = calc_offset(func_ptr_, hook_ptr_);
    const bool use_64bit_jump =
        sizeof(addr_t) > sizeof(int32_t) && need_64bit_jump(offset);
    hookcode_length_ =
        use_64bit_jump ? CODE_LENGTH_FOR_64BIT : CODE_LENGTH_FOR_32BIT;

    DWORD old_protect = 0;
    BOOL set_protect = VirtualProtect(
        reinterpret_cast<void*>(func_ptr_), hookcode_length_,
        PAGE_EXECUTE_READWRITE, &old_protect);

    if (set_protect != false) {
      memcpy(original_code_, reinterpret_cast<const void*>(func_ptr_), hookcode_length_);

      if (use_64bit_jump != false) {
        template_64bit_opcode op_jmp = { { 0xFF, 0x25 }, { 0 },
          conv_to_addr(hook_ptr_) };
        *reinterpret_cast<template_64bit_opcode*>(trampoline_code_) = op_jmp;
      } else {
        template_32bit_opcode op_jmp = { 0xE9,
          static_cast<uint32_t>(offset - CODE_LENGTH_FOR_32BIT) };
        *reinterpret_cast<template_32bit_opcode*>(trampoline_code_) = op_jmp;
      }

      hook();
      ready_to_hook = true;
    }
  }

  return ready_to_hook;
}

bool func_hooker::install_trampoline(FARPROC func_ptr, FARPROC hook_ptr,
                                     uint32_t steal_len, uint32_t rel32_offset) {
  if (func_ptr == nullptr || hook_ptr == nullptr || func_ptr == hook_ptr) {
    return false;
  }
  if (steal_len < CODE_LENGTH_FOR_32BIT || steal_len > 32) {
    return false;
  }
  if (rel32_offset > 0 && rel32_offset + 4 > steal_len) {
    return false;
  }
  if (trampoline_mem_ != nullptr) {
    release();
  }

  trampoline_mem_ = reinterpret_cast<uint8_t*>(VirtualAlloc(
      nullptr, steal_len + CODE_LENGTH_FOR_32BIT,
      MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (trampoline_mem_ == nullptr) {
    return false;
  }

  const uint8_t* src = reinterpret_cast<const uint8_t*>(func_ptr);
  memcpy(trampoline_mem_, src, steal_len);

  if (rel32_offset > 0) {
    int32_t orig_rel = 0;
    memcpy(&orig_rel, src + rel32_offset, sizeof(orig_rel));
    const uintptr_t orig_target =
        reinterpret_cast<uintptr_t>(src + rel32_offset + 4) +
        static_cast<intptr_t>(orig_rel);
    const int32_t new_rel = static_cast<int32_t>(
        orig_target - reinterpret_cast<uintptr_t>(trampoline_mem_ + rel32_offset + 4));
    memcpy(trampoline_mem_ + rel32_offset, &new_rel, sizeof(new_rel));
  }

  const uintptr_t resume_addr = reinterpret_cast<uintptr_t>(src + steal_len);
  const uintptr_t jmp_next = reinterpret_cast<uintptr_t>(
      trampoline_mem_ + steal_len + CODE_LENGTH_FOR_32BIT);
  template_32bit_opcode op_jmp = {
      0xE9, static_cast<uint32_t>(resume_addr - jmp_next) };
  *reinterpret_cast<template_32bit_opcode*>(trampoline_mem_ + steal_len) = op_jmp;

  FlushInstructionCache(GetCurrentProcess(), trampoline_mem_,
                        steal_len + CODE_LENGTH_FOR_32BIT);

  if (!install(func_ptr, hook_ptr)) {
    VirtualFree(trampoline_mem_, 0, MEM_RELEASE);
    trampoline_mem_ = nullptr;
    return false;
  }
  return true;
}

inline func_hooker::addr_t func_hooker::calc_offset(
    FARPROC src_ptr, FARPROC dst_ptr) const {
  const addr_t src_addr = conv_to_addr(src_ptr);
  const addr_t dst_addr = conv_to_addr(dst_ptr);
  return dst_addr - src_addr;
}
