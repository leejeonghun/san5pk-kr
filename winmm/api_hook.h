// Copyright 2024 jeonghun

#ifndef SAN5PK_KR_WINMM_API_HOOK_H_
#define SAN5PK_KR_WINMM_API_HOOK_H_

namespace api_hook {

bool apply(HMODULE hDLL);
void undo();

}  // namespace api_hook

#endif  // SAN5PK_KR_WINMM_API_HOOK_H_
