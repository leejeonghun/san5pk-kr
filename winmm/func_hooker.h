// Copyright 2016 jeonghun

#ifndef SAN5PK_KR_WINMM_FUNC_HOOKER_H_
#define SAN5PK_KR_WINMM_FUNC_HOOKER_H_

#include <windows.h>
#include <cstdint>

#pragma intrinsic(memcpy)

class func_hooker final {
 public:
#ifdef _WIN64
  typedef uint64_t addr_t;
#else
  typedef uint32_t addr_t;
#endif

  enum {
    CODE_LENGTH_FOR_32BIT = 5,
    CODE_LENGTH_FOR_64BIT = 14,
  };

  class rehook_on_exit final {
   public:
    rehook_on_exit(const func_hooker& hooker) : hooker_(hooker) {
      hooker_.unhook();
    }
    ~rehook_on_exit() { if (!cancel_) hooker_.hook(); }
    void cancel() { cancel_ = true; }

   private:
    const func_hooker& hooker_;
    bool cancel_ = false;
  };

  func_hooker() = default;
  ~func_hooker();

  func_hooker(const func_hooker&) = delete;
  func_hooker& operator=(const func_hooker&) = delete;

  bool install(FARPROC func_ptr, FARPROC hook_ptr);
  bool install_trampoline(FARPROC func_ptr, FARPROC hook_ptr,
                          uint32_t steal_len, uint32_t rel32_offset = 0);
  void release();

  inline void hook() const {
    if (func_ptr_ != nullptr && hookcode_length_ > 0) {
      memcpy(reinterpret_cast<void*>(func_ptr_), trampoline_code_, hookcode_length_);
      FlushInstructionCache(
          GetCurrentProcess(), reinterpret_cast<const void*>(func_ptr_), hookcode_length_);
    }
  }
  inline void unhook() const {
    if (func_ptr_ != nullptr && hookcode_length_ > 0) {
      memcpy(reinterpret_cast<void*>(func_ptr_), original_code_, hookcode_length_);
      FlushInstructionCache(
          GetCurrentProcess(), reinterpret_cast<const void*>(func_ptr_), hookcode_length_);
    }
  }

  template <typename T = FARPROC>
  inline T trampoline() const {
    return reinterpret_cast<T>(trampoline_mem_);
  }

 private:
  inline addr_t calc_offset(FARPROC src_ptr, FARPROC dst_ptr) const;
  inline addr_t conv_to_addr(FARPROC func_ptr) const {
    return reinterpret_cast<addr_t>(func_ptr);
  }
  inline bool need_64bit_jump(addr_t offset) const {
    return offset > 0x7FFF0000;
  }

  FARPROC func_ptr_ = nullptr;
  FARPROC hook_ptr_ = nullptr;
  uint32_t hookcode_length_ = 0;
  uint8_t original_code_[CODE_LENGTH_FOR_64BIT] = { 0 };
  uint8_t trampoline_code_[CODE_LENGTH_FOR_64BIT] = { 0 };
  uint8_t* trampoline_mem_ = nullptr;
};

#endif  // SAN5PK_KR_WINMM_FUNC_HOOKER_H_
