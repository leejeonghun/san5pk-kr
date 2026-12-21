// Copyright 2024 jeonghun

#include "api_hook.h"
#include "codepage.h"
#include "iat_hooker.h"
#include "kr_patch.h"

namespace api_hook {

iat_hooker createfilea;
HANDLE WINAPI hook_createfilea(LPCSTR lpFileName, DWORD dwDesiredAccess,
    DWORD dwShareMode, LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile) {
  kr::EnsureTextApplied();

  if (lpFileName == nullptr) {
    return createfilea.call_origin<decltype(&CreateFileA)>(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
  }

  return CreateFileW(codepage<932>(lpFileName), dwDesiredAccess, dwShareMode,
      lpSecurityAttributes, dwCreationDisposition, dwFlagsAndAttributes,
      hTemplateFile);
}

iat_hooker createdirectorya;
BOOL WINAPI hook_createdirectorya(
    LPCSTR lpPathName, LPSECURITY_ATTRIBUTES lpSecurityAttributes) {
  if (lpPathName == nullptr) {
    return createdirectorya.call_origin<decltype(&CreateDirectoryA)>(
        lpPathName, lpSecurityAttributes);
  }
  return CreateDirectoryW(codepage<932>(lpPathName), lpSecurityAttributes);
}

iat_hooker findwindowa;
HWND WINAPI hook_findwindowa(LPCSTR lpClassName, LPCSTR lpWindowName) {
  kr::EnsureTextApplied();
  return findwindowa.call_origin<decltype(&FindWindowA)>(
      lpClassName, lpWindowName);
}

iat_hooker createwindowexa;
HWND WINAPI hook_createwindowexa(DWORD dwExStyle, LPCSTR lpClassName,
    LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight,
    HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam) {
  HWND hwnd = createwindowexa.call_origin<decltype(&CreateWindowExA)>(
      dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight,
      hWndParent, hMenu, hInstance, lpParam);
  if (hwnd != nullptr && hWndParent == nullptr) {
    HMENU menu = GetMenu(hwnd);
    if (menu != nullptr) {
      MENUITEMINFOW mii = {};
      mii.cbSize = sizeof(mii);
      mii.fMask = MIIM_STRING;

      // APPMENU_SAN_30TH: 1=exit, 2=game info dialog
      static constexpr wchar_t kMenuExit[] = L"\uC885\uB8CC(&X)";  // Á¾·á(&X)
      mii.dwTypeData = const_cast<LPWSTR>(kMenuExit);
      const BOOL ok_exit = SetMenuItemInfoW(menu, 1, FALSE, &mii);

      static constexpr wchar_t kMenuAbout[] = L"\uAC8C\uC784 \uC815\uBCF4(&A)...";  // °ÔÀÓ Á¤º¸(&A)...
      mii.dwTypeData = const_cast<LPWSTR>(kMenuAbout);
      const BOOL ok_about = SetMenuItemInfoW(menu, 2, FALSE, &mii);

      if (ok_exit || ok_about) {
        DrawMenuBar(hwnd);
      }
    }
  }
  return hwnd;
}

thread_local DLGPROC g_orig_dlg_proc = nullptr;

INT_PTR CALLBACK HookAppVersionDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam,
    LPARAM lParam) {
  DLGPROC orig = g_orig_dlg_proc;
  if (uMsg == WM_INITDIALOG) {
    static constexpr wchar_t kDlgTitle[] =  // ß²ÏÐò¤¥´ with ÆÄ¿ö¾÷Å°Æ® °ÔÀÓ Á¤º¸
        L"\u4E09\u570B\u5FD7\u2164 with \uD30C\uC6CC\uC5C5\uD0A4\uD2B8 \uAC8C\uC784 \uC815\uBCF4";
    static constexpr wchar_t kDlgProduct[] =  // ß²ÏÐò¤¥´ with ÆÄ¿ö¾÷Å°Æ®
        L"\u4E09\u570B\u5FD7\u2164 with \uD30C\uC6CC\uC5C5\uD0A4\uD2B8";
    SetWindowTextW(hDlg, kDlgTitle);
    bool patched_ctrl = false;
    HWND child = nullptr;
    while ((child = FindWindowExW(hDlg, child, L"Static", nullptr)) != nullptr) {
      wchar_t buf[64] = {};
      const int len = GetWindowTextW(child, buf, _countof(buf));
      for (int i = 0; i < len; ++i) {
        if (buf[i] == L'\u30FC') {  // ÀåÀ½ºÎ(U+30FC)
          SetWindowTextW(child, kDlgProduct);
          patched_ctrl = true;
          break;
        }
      }
      if (patched_ctrl) break;
    }
  }
  return (orig != nullptr) ? orig(hDlg, uMsg, wParam, lParam) : FALSE;
}

iat_hooker dialogboxparama;
INT_PTR WINAPI hook_dialogboxparama(HINSTANCE hInstance, LPCSTR lpTemplateName,
    HWND hWndParent, DLGPROC lpDialogFunc, LPARAM dwInitParam) {
  if (IS_INTRESOURCE(lpTemplateName)) {
    return DialogBoxParamW(hInstance,
        reinterpret_cast<LPCWSTR>(lpTemplateName),
        hWndParent, lpDialogFunc, dwInitParam);
  }
  if (_stricmp(lpTemplateName, "AppVersion") == 0) {
    DLGPROC prev_proc = g_orig_dlg_proc;
    g_orig_dlg_proc = lpDialogFunc;
    const INT_PTR ret = DialogBoxParamW(hInstance,
        codepage<932>(lpTemplateName), hWndParent,
        HookAppVersionDlgProc, dwInitParam);
    g_orig_dlg_proc = prev_proc;
    return ret;
  }
  return DialogBoxParamW(hInstance, codepage<932>(lpTemplateName),
      hWndParent, lpDialogFunc, dwInitParam);
}

bool apply(HMODULE hDLL) {
  kr::InitPatches(hDLL);

  HINSTANCE hinst = GetModuleHandle(nullptr);
  return 
    findwindowa.hook(hinst, "user32.dll", "FindWindowA", hook_findwindowa) &&
    createwindowexa.hook(hinst, "user32.dll", "CreateWindowExA", hook_createwindowexa) &&
    dialogboxparama.hook(hinst, "user32.dll", "DialogBoxParamA", hook_dialogboxparama) &&
    createfilea.hook(hinst, "kernel32.dll", "CreateFileA", hook_createfilea) &&
    createdirectorya.hook(hinst, "kernel32.dll", "CreateDirectoryA", hook_createdirectorya);
}

void undo() {
  kr::UndoPatches();
  findwindowa.unhook();
  createwindowexa.unhook();
  dialogboxparama.unhook();
  createfilea.unhook();
  createdirectorya.unhook();
}

}  // namespace api_hook
