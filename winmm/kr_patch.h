// Copyright 2026 jeonghun

#ifndef SAN5PK_KR_WINMM_KR_PATCH_H_
#define SAN5PK_KR_WINMM_KR_PATCH_H_

#include <windows.h>

namespace kr {

void InitPatches(HMODULE dll_module);
void EnsureTextApplied();
void UndoPatches();

}  // namespace kr

#endif  // SAN5PK_KR_WINMM_KR_PATCH_H_
