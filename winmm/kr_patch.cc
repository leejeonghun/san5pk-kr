// Copyright 2026 jeonghun

#include "kr_patch.h"
#include "code_patcher.h"
#include "func_hooker.h"
#include "kr_font.h"
#include "kr_game_data.h"
#include "kr_josa.h"
#include "kr_moji_ui.h"
#include "kr_ui_strings.h"
#include "kr_wheel.h"

namespace kr {

namespace {

constexpr uintptr_t kExpectedImageBase = 0x00400000;

// Target VAs (San5WPK.exe / San5WPK.exe.unpacked.exe, fixed ImageBase 0x00400000)
constexpr uintptr_t kVaOep              = 0x004A059A;
constexpr uintptr_t kVaMemAllocAnchor   = 0x00491140;
constexpr uintptr_t kVaMemAllocImm      = 0x00491143;
constexpr uintptr_t kVaLoadChunkFn      = 0x00476210;
constexpr uintptr_t kVaLoadChunkImm     = 0x0047621B;
constexpr uintptr_t kVaFindMsgFn        = 0x00476240;
constexpr uintptr_t kVaFindMsgImmCount  = 0x004762BF;
constexpr uintptr_t kVaFindMsgImmTable  = 0x004762E2;
constexpr uintptr_t kVaFindMsgImmCur    = 0x004762F7;

constexpr uintptr_t kVaGetParamSub      = 0x00476A80;
constexpr uintptr_t kVaPrintU           = 0x004760E0;
constexpr uintptr_t kVaDoMessageMain    = 0x00477AE0;
constexpr uintptr_t kVaHan2ZenJcc       = 0x00477B19;
constexpr uintptr_t kVaLeadConsumeJcc   = 0x00477B4B;
constexpr uintptr_t kVaDoMessageDisp    = 0x00477B70;
constexpr uintptr_t kVaSpeechWin        = 0x0040F640;
constexpr uintptr_t kVaScreenLeftX      = 0x004DD204;

constexpr uintptr_t kVaIsMbbLead        = 0x0049C83B;
constexpr uintptr_t kVaSjisToJis        = 0x0049C869;
constexpr uintptr_t kVaGetKanjiFont     = 0x0041ED10;
constexpr uintptr_t kVaGetAnkFont       = 0x0041DF20;
constexpr uintptr_t kVaBoldFlagSet      = 0x00491B74;
constexpr uintptr_t kVaBoldFlagImm      = 0x00491B7A;
constexpr uintptr_t kVaBoldFlagVar      = 0x004CCD7C;
constexpr uintptr_t kVaTitleStr         = 0x004CCD10;

constexpr uintptr_t kVaSelectScenario   = 0x0048D4F0;
constexpr uintptr_t kVaScenarioStride   = 0x0048D537;
constexpr uintptr_t kVaWindowSizePtrs   = 0x004C5220;
constexpr uintptr_t kVaSoundModeStr     = 0x004ADEEC;
constexpr uintptr_t kVaSoundTrackPtrs   = 0x004C4E60;
constexpr uintptr_t kVaBattleOutcome    = 0x0043E810;
constexpr uintptr_t kVaRanksTable       = 0x004BE4C0;
constexpr uintptr_t kVaItemsTableLive   = 0x004BFA60;
constexpr uintptr_t kVaItemsTableInit   = 0x004C00A0;
constexpr uintptr_t kVaFormationsTable  = 0x004C0D88;
constexpr uintptr_t kVaGameDrawObj      = 0x004BE0A4;
constexpr uintptr_t kVaDrawPutS         = 0x0049F39B;
constexpr uintptr_t kVaFormatStr        = 0x0049CA40;

constexpr uintptr_t kVaSpecialPtrs401   = 0x004C2380;
constexpr uintptr_t kVaCluster1         = 0x004B90D8;
constexpr uintptr_t kVaCluster2         = 0x004C57B0;
constexpr uintptr_t kVaCluster3         = 0x004C5E50;

constexpr uintptr_t kVaSMemoryMsg       = 0x004DD110;
constexpr uintptr_t kVaReadCursor       = 0x004DA750;

// Expected exact instruction signatures
const uint8_t kSigOep[10] = {
  0xE8, 0xE1, 0x3B, 0x00, 0x00, 0xE9, 0x16, 0xFE, 0xFF, 0xFF
};
const uint8_t kSigMemAlloc[13] = {
  0x6A, 0x02, 0x68, 0x00, 0x40, 0x00, 0x00, 0xB9, 0x10, 0xD1, 0x4D, 0x00, 0xE8
};
const uint8_t kSigLoadChunk[39] = {
  0x8B, 0xC6, 0xF7, 0xD8, 0x6A, 0x04, 0x1B, 0xC0, 0x6A, 0x00, 0x25, 0x9E, 0x15,
  0x00, 0x00, 0x50, 0xB9, 0x10, 0xD1, 0x4D, 0x00, 0xE8, 0x87, 0x70, 0x02, 0x00,
  0x50, 0x56, 0xB9, 0x68, 0x46, 0x4C, 0x00, 0xE8, 0x0A, 0x4A, 0xFA, 0xFF, 0xC3
};
const uint8_t kSigFindMsgHead[10] = {
  0x51, 0x57, 0x8B, 0xF8, 0x81, 0xFF, 0xE8, 0x03, 0x00, 0x00
};
const uint8_t kSigFindMsgCount[5] = {
  0x68, 0x9E, 0x15, 0x00, 0x00
};
const uint8_t kSigFindMsgTable[7] = {
  0x8D, 0x84, 0x3F, 0xA0, 0x15, 0x00, 0x00
};
const uint8_t kSigFindMsgCur[10] = {
  0x81, 0x05, 0x50, 0xA7, 0x4D, 0x00, 0x9E, 0x15, 0x00, 0x00
};

const uint8_t kSigGetParamSub[10] = {
  0x51, 0xE8, 0xAA, 0xF5, 0xFF, 0xFF, 0x3C, 0x02, 0x88, 0x04
};
const uint8_t kSigPrintU[10] = {
  0x83, 0xEC, 0x10, 0xA1, 0xA0, 0xCD, 0x4C, 0x00, 0x33, 0xC4
};
const uint8_t kSigDoMsgMain[6] = {
  0x51, 0xE8, 0x4A, 0xE6, 0xFF, 0xFF
};
const uint8_t kSigHan2Zen[10] = {
  0x8A, 0xCA, 0x80, 0xC1, 0x5A, 0x80, 0xF9, 0x39, 0x77, 0x1B
};
const uint8_t kSigLeadConsume[12] = {
  0xE8, 0xF5, 0x4C, 0x02, 0x00, 0x83, 0xC4, 0x04, 0x85, 0xC0, 0x74, 0x0C
};
const uint8_t kSigIsMbbLead[12] = {
  0x55, 0x8B, 0x44, 0x24, 0x08, 0x8B, 0xEC, 0x3D, 0x81, 0x00, 0x00, 0x00
};
const uint8_t kSigSjisToJis[10] = {
  0x55, 0x8B, 0x4C, 0x24, 0x08, 0x8B, 0xEC, 0x8B, 0xC1, 0xC1
};
const uint8_t kSigGetKanjiFont[10] = {
  0x8B, 0x44, 0x24, 0x04, 0x8D, 0x88, 0xDF, 0x89, 0xFF, 0xFF
};
const uint8_t kSigGetAnkFont[10] = {
  0x83, 0xEC, 0x40, 0x33, 0xC0, 0x83, 0x7C, 0x24, 0x44, 0x20
};
const uint8_t kSigDoMsgDisp[8] = {
  0x8B, 0x44, 0x24, 0x08, 0x85, 0xC0, 0x74, 0x10
};
const uint8_t kSigBoldFlagSet[10] = {
  0xC7, 0x05, 0x7C, 0xCD, 0x4C, 0x00, 0x01, 0x00, 0x00, 0x00
};
const uint8_t kSigSelectScenarioHead[16] = {
  0x81, 0xEC, 0x30, 0x01, 0x00, 0x00, 0xA1, 0xA0, 0xCD, 0x4C, 0x00, 0x33, 0xC4, 0x89, 0x84, 0x24
};
const uint8_t kSigSelectScenarioStride[6] = {
  0x83, 0xC7, 0x17, 0x83, 0xFE, 0x0B
};
const uint8_t kSigBattleOutcome[9] = {
  0x56, 0x57, 0xE8, 0xA9, 0x55, 0x00, 0x00, 0x8B, 0xF0
};
const uint8_t kSigFormatStr[6] = {
  0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C
};
const uint8_t kSigSpeechWinHead[8] = {
  0x8B, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x57
};

struct DialogSizePatch {
  uintptr_t insn_va;
  uint8_t insn_len;
  uint8_t imm_offset;
  uint32_t patched_val;
  uint8_t expected[8];
};

const DialogSizePatch kDialogSizePatches[] = {
  { 0x0040F64D, 5, 1, 0x000001B0u, { 0x68, 0x70, 0x01, 0x00, 0x00 } },
  { 0x0040F68C, 5, 1, 0xFFFFFE50u, { 0x05, 0x90, 0xFE, 0xFF, 0xFF } },
  { 0x0040F6D0, 5, 1, 0x000001B0u, { 0x68, 0x70, 0x01, 0x00, 0x00 } },
  { 0x0040F6E3, 5, 1, 0x000001B0u, { 0x68, 0x70, 0x01, 0x00, 0x00 } },
  { 0x0040F70B, 6, 2, 0xFFFFFEA8u, { 0x81, 0xE2, 0xE8, 0xFE, 0xFF, 0xFF } },
  { 0x0040F713, 6, 2, 0x00000164u, { 0x81, 0xC2, 0x24, 0x01, 0x00, 0x00 } },
  { 0x0040F736, 5, 1, 0xFFFFFEA0u, { 0x25, 0xE0, 0xFE, 0xFF, 0xFF } },
  { 0x0040F73D, 5, 1, 0x00000168u, { 0x05, 0x28, 0x01, 0x00, 0x00 } },
  { 0x0040EE50, 5, 1, 0x0000015Cu, { 0x68, 0x1C, 0x01, 0x00, 0x00 } },
  { 0x0040EE72, 5, 1, 0x0000015Cu, { 0x68, 0x1C, 0x01, 0x00, 0x00 } },
  { 0x0040EEBB, 5, 1, 0x00000158u, { 0x68, 0x18, 0x01, 0x00, 0x00 } },
  { 0x004773C1, 5, 1, 0x00000158u, { 0x68, 0x18, 0x01, 0x00, 0x00 } },
  { 0x00477452, 5, 1, 0x00000158u, { 0x68, 0x18, 0x01, 0x00, 0x00 } },
  { 0x00475D2C, 6, 2, 0x00000190u, { 0x81, 0xF9, 0x50, 0x01, 0x00, 0x00 } },
  { 0x00475D38, 8, 4, 0x00000190u, { 0xC7, 0x44, 0x24, 0x10, 0x50, 0x01, 0x00, 0x00 } },
  { 0x00475E2D, 7, 3, 0x000000F8u, { 0xC7, 0x41, 0x08, 0xB8, 0x00, 0x00, 0x00 } },
  { 0x00475E43, 7, 3, 0x00000138u, { 0xC7, 0x41, 0x08, 0xF8, 0x00, 0x00, 0x00 } },
  { 0x00475E5C, 7, 3, 0x00000138u, { 0xC7, 0x41, 0x08, 0xF8, 0x00, 0x00, 0x00 } },
  { 0x0047499E, 5, 1, 0x00000138u, { 0x68, 0xF8, 0x00, 0x00, 0x00 } },
  { 0x0043078E, 5, 1, 0x00000140u, { 0x68, 0x20, 0x01, 0x00, 0x00 } },
  { 0x004307B0, 5, 1, 0x000000F0u, { 0xBF, 0x10, 0x01, 0x00, 0x00 } },
  { 0x004307BD, 5, 1, 0x00000140u, { 0x68, 0x20, 0x01, 0x00, 0x00 } },
  { 0x00430870, 5, 1, 0x00000140u, { 0x68, 0x20, 0x01, 0x00, 0x00 } },
};

struct ExtraDialogImmPatch {
  uintptr_t insn_va;
  uint8_t insn_len;
  uint8_t imm_offset;
  uint8_t imm_size;
  uint32_t patched_val;
  uint8_t expected[8];
};

constexpr uintptr_t kVaBFileDrawHead   = 0x00464EA0;
constexpr uintptr_t kVaBFileTitleSite  = 0x00464F33;
constexpr uintptr_t kVaMissionCenter   = 0x0047D090;
constexpr uintptr_t kVaSetSexHead      = 0x00497B00;
constexpr uintptr_t kVaSetSexLoop      = 0x00497BD0;
constexpr uintptr_t kVaIEMainDrawHead  = 0x0049A040;
constexpr uintptr_t kVaIEMainModeXSeq  = 0x0049A0F5;
constexpr uintptr_t kVaIEMainActSite   = 0x0049A105;
constexpr uintptr_t kVaTouMenuDrawHead = 0x00496B70;
constexpr uintptr_t kVaTouMenuOpenHead = 0x00498680;
constexpr uintptr_t kVaTouMenuWHSite   = 0x004986B4;
constexpr uintptr_t kVaTouMenuLoopEnd  = 0x004987D6;
constexpr uintptr_t kVaTouMenuLoopCmp  = 0x004987DC;
constexpr uintptr_t kVaIEInitDrawHead  = 0x0049A1C0;
constexpr uintptr_t kVaIEInitOpenHead  = 0x0049ABA0;
constexpr uintptr_t kVaIEInitWHSite    = 0x0049ABD4;
constexpr uintptr_t kVaIEInitLoopEnd   = 0x0049ACF6;
constexpr uintptr_t kVaIEInitLoopCmp   = 0x0049ACFC;
constexpr uintptr_t kVaINSelCellHead   = 0x00499410;
constexpr uintptr_t kVaINSelCellSite   = 0x00499432;
constexpr uintptr_t kVaINSelDrawHead   = 0x00499560;
constexpr uintptr_t kVaINSelOpenHead   = 0x00499620;
constexpr uintptr_t kVaNouSetTypeHead  = 0x00494E30;
constexpr uintptr_t kVaKunshuEditBoxCtx = 0x0041747B;
constexpr uintptr_t kVaKunshuEditValBr  = 0x004157D6;
constexpr uintptr_t kVaKunshuEditValCtx = 0x004157F0;
constexpr uintptr_t kVaBushouEditNullLoyalCtx = 0x004142A6;
constexpr uintptr_t kVaBushouEditStatBaseCtx  = 0x004142C0;
constexpr uintptr_t kVaBushouEditStatBonusPre = 0x004142E7;
constexpr uintptr_t kVaBushouEditStatBonusPost = 0x004142F4;
constexpr uintptr_t kVaBushouEditFaceBtnCtx   = 0x00416D2D;

const uint8_t kSigBFileDrawHead[8] = {
  0x83, 0xEC, 0x10, 0x53, 0x55, 0x56, 0x57, 0x8B
};
const uint8_t kSigBFileTitleSite[10] = {
  0x6A, 0x0C, 0x6A, 0x68, 0x56, 0xE8, 0xB3, 0xD6, 0xFA, 0xFF
};
const uint8_t kSigMissionCenter[12] = {
  0xA1, 0x04, 0xD2, 0x4D, 0x00, 0x83, 0xC0, 0x64, 0x99, 0x83, 0xE2, 0x07
};
const uint8_t kSigSetSexHead[8] = {
  0x6A, 0xFF, 0x68, 0xDB, 0x91, 0x4A, 0x00, 0x64
};
const uint8_t kSigSetSexLoop[15] = {
  0x83, 0xC6, 0x4C, 0x83, 0xC7, 0x01, 0x83, 0xC5, 0x04, 0x81, 0xFE, 0x9C, 0x00, 0x00, 0x00
};
const uint8_t kSigIEMainDrawHead[8] = {
  0x83, 0xEC, 0x10, 0x56, 0x57, 0x8B, 0xF9, 0x8D
};
const uint8_t kSigIEMainModeXSeq[11] = {
  0x50, 0x6A, 0x0A, 0x6A, 0x30, 0x56, 0xE8, 0xF0, 0x84, 0xF7, 0xFF
};
const uint8_t kSigIEMainActSite[10] = {
  0x6A, 0x0A, 0x6A, 0x70, 0x56, 0xE8, 0xE1, 0x84, 0xF7, 0xFF
};
const uint8_t kSigTouMenuDrawHead[8] = {
  0x83, 0xEC, 0x10, 0x56, 0x8B, 0xF1, 0x57, 0x8D
};
const uint8_t kSigTouMenuOpenHead[7] = {
  0x6A, 0xFF, 0x68, 0xC6, 0x92, 0x4A, 0x00
};
const uint8_t kSigTouMenuWHSite[7] = {
  0x6A, 0x70, 0x68, 0xF0, 0x00, 0x00, 0x00
};
const uint8_t kSigTouMenuLoopEnd[11] = {
  0x83, 0xC3, 0x01, 0x83, 0xC5, 0x04, 0x83, 0xFF, 0x6C, 0x72, 0xA7
};
const uint8_t kSigIEInitDrawHead[8] = {
  0x83, 0xEC, 0x10, 0x56, 0x8B, 0xF1, 0x57, 0x8D
};
const uint8_t kSigIEInitOpenHead[7] = {
  0x6A, 0xFF, 0x68, 0xE6, 0x94, 0x4A, 0x00
};
const uint8_t kSigIEInitWHSite[7] = {
  0x6A, 0x70, 0x68, 0xF0, 0x00, 0x00, 0x00
};
const uint8_t kSigIEInitLoopEnd[11] = {
  0x83, 0xC3, 0x01, 0x83, 0xC5, 0x04, 0x83, 0xFF, 0x6C, 0x72, 0xA7
};
const uint8_t kSigINSelCellHead[8] = {
  0x53, 0x8B, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x8B
};
const uint8_t kSigINSelCellSite[10] = {
  0x8D, 0x2C, 0xED, 0x08, 0x00, 0x00, 0x00, 0xC1, 0xE6, 0x05
};
const uint8_t kSigINSelDrawHead[8] = {
  0x83, 0xEC, 0x10, 0x56, 0x57, 0x8B, 0xF9, 0x8D
};
const uint8_t kSigINSelOpenHead[7] = {
  0x6A, 0xFF, 0x68, 0x06, 0x94, 0x4A, 0x00
};
const uint8_t kSigNouSetTypeHead[7] = {
  0x0F, 0xB6, 0x05, 0x4E, 0xEF, 0x4D, 0x00
};
const uint8_t kSigKunshuEditBoxCtx[20] = {
  0x6A, 0x0A, 0x6A, 0x18, 0x6A, 0x28, 0x6A, 0x38, 0x68, 0x54, 0x01, 0x00,
  0x00, 0x8B, 0xCE, 0xE8, 0xB1, 0xA5, 0xFF, 0xFF
};
const uint8_t kSigKunshuEditValBr[15] = {
  0x83, 0xFE, 0x02, 0x75, 0x26, 0x8B, 0xF7, 0xF7, 0xDE, 0x1B, 0xF6, 0x8B,
  0xCF, 0x23, 0xF3
};
const uint8_t kSigKunshuEditValCtx[14] = {
  0x6A, 0x20, 0x55, 0x68, 0x58, 0x01, 0x00, 0x00, 0x56, 0xE8, 0xC2, 0x99,
  0x06, 0x00
};
const uint8_t kSigBushouEditNullLoyalCtx[19] = {
  0x68, 0xCC, 0xB8, 0x4A, 0x00, 0x68, 0xA4, 0x00, 0x00, 0x00, 0x6A, 0x38,
  0x8B, 0xCF, 0xE8, 0xC7, 0xE2, 0xFF, 0xFF
};
const uint8_t kSigBushouEditStatBaseCtx[27] = {
  0x55, 0x68, 0x04, 0xBF, 0x4A, 0x00, 0x8D, 0x04, 0x76, 0x6A, 0x18, 0x8D,
  0x1C, 0xC5, 0x44, 0x00, 0x00, 0x00, 0x53, 0x6A, 0x38, 0x57, 0xE8, 0xE5,
  0xAE, 0x06, 0x00
};
const uint8_t kSigBushouEditStatBonusPre[9] = {
  0x8B, 0x14, 0xB5, 0x18, 0xFD, 0x4C, 0x00, 0x52, 0x68
};
const uint8_t kSigBushouEditStatBonusPost[11] = {
  0x6A, 0x18, 0x53, 0x6A, 0x50, 0x57, 0xE8, 0xC1, 0xAE, 0x06, 0x00
};
const uint8_t kSigBushouEditFaceBtnCtx[30] = {
  0x8B, 0x0D, 0x98, 0xE1, 0x4B, 0x00, 0x51, 0x6A, 0x18, 0x6A, 0x40, 0x68,
  0x88, 0x00, 0x00, 0x00, 0x68, 0x80, 0x01, 0x00, 0x00, 0x6A, 0x78, 0x8B,
  0xC8, 0xE8, 0xA5, 0xF4, 0xFE, 0xFF
};

// 1. BFileWindow (0x00468110, DrawWindow 0x00464EA0): 0x140x0x90 -> 0x1B0x0x90
const ExtraDialogImmPatch kBFileWindowPatches[] = {
  { 0x00468151, 5, 1, 4, 0xFFFFFE50u, { 0x05, 0xC0, 0xFE, 0xFF, 0xFF } },
  { 0x00468185, 5, 1, 4, 0x000001B0u, { 0x68, 0x40, 0x01, 0x00, 0x00 } },
  { 0x004681B7, 5, 1, 4, 0x00000194u, { 0x68, 0x24, 0x01, 0x00, 0x00 } },
};

// 2. JinkeiWindow (0x004062E0, 0x00404CD0, 0x004066C0, 0x00406830): 0x138x0xEC -> 0x148x0xEC
const ExtraDialogImmPatch kJinkeiWindowPatches[] = {
  { 0x00406356, 5, 1, 4, 0xFFFFFEB8u, { 0x05, 0xC8, 0xFE, 0xFF, 0xFF } },
  { 0x0040638C, 5, 1, 4, 0x00000148u, { 0x68, 0x38, 0x01, 0x00, 0x00 } },
  { 0x004063A4, 5, 1, 4, 0x000000F0u, { 0xBF, 0xE0, 0x00, 0x00, 0x00 } },
  { 0x00404CE8, 5, 1, 4, 0x00000090u, { 0x68, 0x80, 0x00, 0x00, 0x00 } },
  { 0x004067D4, 5, 1, 4, 0x00000110u, { 0x68, 0xF8, 0x00, 0x00, 0x00 } },
  { 0x004068F2, 5, 1, 4, 0x00000130u, { 0x68, 0x18, 0x01, 0x00, 0x00 } },
};

// 3a. ItemWindow (0x00468230): 0xF0x0xB8 -> 0x100x0xB8
const ExtraDialogImmPatch kItemWindowPatches[] = {
  { 0x0046827B, 5, 1, 4, 0xFFFFFF00u, { 0x05, 0x10, 0xFF, 0xFF, 0xFF } },
  { 0x004682AF, 5, 1, 4, 0x00000100u, { 0x68, 0xF0, 0x00, 0x00, 0x00 } },
  { 0x004682EB, 5, 1, 4, 0x000000E4u, { 0x68, 0xD4, 0x00, 0x00, 0x00 } },
};

// 3b. NewItemWindow (0x00468360): 0xE8x0x74 -> 0x100x0x74
const ExtraDialogImmPatch kNewItemWindowPatches[] = {
  { 0x004683AB, 5, 1, 4, 0xFFFFFF00u, { 0x05, 0x18, 0xFF, 0xFF, 0xFF } },
  { 0x004683D9, 5, 1, 4, 0x00000100u, { 0x68, 0xE8, 0x00, 0x00, 0x00 } },
  { 0x00468415, 5, 1, 4, 0x000000E4u, { 0x68, 0xCC, 0x00, 0x00, 0x00 } },
};

// 4. MissionInfoWindow (0x0047D050, 0x0047B6E0, 0x0047ABF0): 0x1B8xH -> 0x1C8xH
const ExtraDialogImmPatch kMissionInfoPatches[] = {
  { 0x0047D095, 3, 2, 1, 0x0000005Cu, { 0x83, 0xC0, 0x64 } },
  { 0x0047D0B8, 5, 1, 4, 0x000001C8u, { 0x68, 0xB8, 0x01, 0x00, 0x00 } },
  { 0x0047D0F2, 5, 1, 4, 0x00000190u, { 0x68, 0x80, 0x01, 0x00, 0x00 } },
  { 0x0047D161, 5, 1, 4, 0x0000018Eu, { 0x68, 0x7E, 0x01, 0x00, 0x00 } },
  { 0x0047B7A6, 5, 1, 4, 0x00000120u, { 0x68, 0x10, 0x01, 0x00, 0x00 } },
  { 0x0047AC17, 5, 1, 4, 0x00000138u, { 0x68, 0x28, 0x01, 0x00, 0x00 } },
  { 0x0047AC9C, 5, 1, 4, 0x00000138u, { 0x68, 0x28, 0x01, 0x00, 0x00 } },
};

// 5. SetSexWindow (0x00497B00): 0xA0x0x40 -> 0xC8x0x58
const ExtraDialogImmPatch kSetSexWindowPatches[] = {
  { 0x00497B34, 2, 1, 1, 0x00000058u, { 0x6A, 0x40 } },
  { 0x00497B36, 5, 1, 4, 0x000000C8u, { 0x68, 0xA0, 0x00, 0x00, 0x00 } },
  { 0x00497B3B, 5, 1, 4, 0x00000094u, { 0x05, 0xA8, 0x00, 0x00, 0x00 } },
  { 0x00497B40, 6, 2, 4, 0x000000DCu, { 0x81, 0xC1, 0xF0, 0x00, 0x00, 0x00 } },
  { 0x00497BA9, 2, 1, 1, 0x00000060u, { 0x6A, 0x4C } },
  { 0x00497BAB, 2, 1, 1, 0x0000001Cu, { 0x6A, 0x04 } },
  { 0x00497BD0, 3, 2, 1, 0x00000060u, { 0x83, 0xC6, 0x4C } },
  { 0x00497BD9, 6, 2, 4, 0x000000C4u, { 0x81, 0xFE, 0x9C, 0x00, 0x00, 0x00 } },
};

// 6. IEMainWindow (0x0049A8A0, 0x0049A040, 0x00499FD0): 0x130x0x98 -> 0x130x0xAC
const ExtraDialogImmPatch kIEMainWindowPatches[] = {
  { 0x0049A905, 6, 2, 4, 0xFFFFFF54u, { 0x81, 0xC1, 0x68, 0xFF, 0xFF, 0xFF } },
  { 0x0049A92F, 5, 1, 4, 0x000000ACu, { 0x68, 0x98, 0x00, 0x00, 0x00 } },
  { 0x0049A0F8, 2, 1, 1, 0x00000044u, { 0x6A, 0x30 } },
  { 0x0049A114, 5, 1, 4, 0x00000094u, { 0x68, 0x80, 0x00, 0x00, 0x00 } },
  { 0x00499FEE, 5, 1, 4, 0x00000094u, { 0x68, 0x80, 0x00, 0x00, 0x00 } },
  { 0x0049A01C, 5, 1, 4, 0x00000094u, { 0x68, 0x80, 0x00, 0x00, 0x00 } },
};

// 7. TouMenuWindow (0x00498680, 0x00496B70): 0xF0x0x70 -> 0xF0x0x8C, msg13047 below top buttons
const ExtraDialogImmPatch kTouMenuWindowPatches[] = {
  { 0x004986BB, 5, 1, 4, 0x00000074u, { 0x05, 0x90, 0x00, 0x00, 0x00 } },
  { 0x0049877D, 5, 1, 4, 0x00000040u, { 0xBF, 0x24, 0x00, 0x00, 0x00 } },
  { 0x00496BF8, 2, 1, 1, 0x00000026u, { 0x6A, 0x0A } },
  { 0x00496C07, 2, 1, 1, 0x00000042u, { 0x6A, 0x26 } },
};

// 8. IEInitWindow (0x0049ABA0, 0x0049A1C0): 0xF0x0x70 -> 0xF0x0x8C, msg13047 below top buttons
const ExtraDialogImmPatch kIEInitWindowPatches[] = {
  { 0x0049ABDB, 5, 1, 4, 0x00000074u, { 0x05, 0x90, 0x00, 0x00, 0x00 } },
  { 0x0049AC9D, 5, 1, 4, 0x00000040u, { 0xBF, 0x24, 0x00, 0x00, 0x00 } },
  { 0x0049A248, 2, 1, 1, 0x00000026u, { 0x6A, 0x0A } },
  { 0x0049A257, 2, 1, 1, 0x00000042u, { 0x6A, 0x26 } },
};

// 9. INSelWindow (0x00499620, 0x00499560, 0x00499410): 0x150x0xA8 -> 0x150x0xBC, msg13080 below top buttons
const ExtraDialogImmPatch kINSelWindowPatches[] = {
  { 0x00499669, 6, 2, 4, 0xFFFFFF44u, { 0x81, 0xC1, 0x58, 0xFF, 0xFF, 0xFF } },
  { 0x00499693, 5, 1, 4, 0x000000BCu, { 0x68, 0xA8, 0x00, 0x00, 0x00 } },
  { 0x0049974F, 2, 1, 1, 0x00000034u, { 0x6A, 0x20 } },
  { 0x004995E8, 2, 1, 1, 0x0000001Eu, { 0x6A, 0x0A } },
  { 0x004995F8, 2, 1, 1, 0x00000034u, { 0x6A, 0x20 } },
};

// 10. NouSetWindow (0x00494E30): type name X 0xB8 -> 0xC8 (avoid overlap with "type" label at 0x90..0xC0)
const ExtraDialogImmPatch kNouSetWindowPatches[] = {
  { 0x00494E44, 5, 1, 4, 0x000000C8u, { 0x68, 0xB8, 0x00, 0x00, 0x00 } },
};

// 11. KunshuEditWin (0x00417360 / 0x00415790): match Sam5.exe 1018:48FD / 1018:4671
//     Korean formula string at 0x004AC0E0 is 14B (0xF0..0x160) vs JP 12B (0xF0..0x150),
//     so shift fame total red box (0x154 -> 0x164) and "%4u" value (0x158 -> 0x168) to uncover '='.
const ExtraDialogImmPatch kKunshuEditWinPatches[] = {
  { 0x00417483, 5, 1, 4, 0x00000164u, { 0x68, 0x54, 0x01, 0x00, 0x00 } },
  { 0x004157F3, 5, 1, 4, 0x00000168u, { 0x68, 0x58, 0x01, 0x00, 0x00 } },
};

// 12. BushouEditWin (0x00414250 / 0x00416A30): match Sam5.exe 1018:20CC / 1018:2868
//     Korean bonus format at 0x004ABEFC uses fullwidth '+' ("\xA3\xAB%2u", 32px) vs JP "+%2u" (24px),
//     and face edit button at 0x004BE198 ("FaceEdit", 64px) vs JP (48px),
//     so shift base stats/loyalty X (0x38 -> 0x30), bonus X/W (0x50/0x18 -> 0x48/0x20),
//     and face edit button X/W (0x180/0x40 -> 0x178/0x50).
const ExtraDialogImmPatch kBushouEditWinPatches[] = {
  { 0x004142B0, 2, 1, 1, 0x00000030u, { 0x6A, 0x38 } },
  { 0x004142D3, 2, 1, 1, 0x00000030u, { 0x6A, 0x38 } },
  { 0x004142F4, 2, 1, 1, 0x00000020u, { 0x6A, 0x18 } },
  { 0x004142F7, 2, 1, 1, 0x00000048u, { 0x6A, 0x50 } },
  { 0x00416D36, 2, 1, 1, 0x00000050u, { 0x6A, 0x40 } },
  { 0x00416D3D, 5, 1, 4, 0x00000178u, { 0x68, 0x80, 0x01, 0x00, 0x00 } },
};

struct MsgJosaEntry {
  uint16_t msg_id;
  uint8_t op0;
  uint8_t op1;
};

// 56 message.s5 templates that replace Japanese bare %s/%u/%lu/%d with %...%s for Sam5 postposition handling.
const MsgJosaEntry kMsgJosaTable[] = {
  { 13073, 0x7B, 0x00 },
  { 13107, 0x7C, 0x00 },
  { 13108, 0x7C, 0x00 },
  { 13112, 0x7B, 0x00 },
  { 13114, 0x7C, 0x00 },
  { 13127, 0x7C, 0x00 },
  { 14039, 0x92, 0x00 },
  { 14040, 0x92, 0x00 },
  { 15008, 0x92, 0x00 },
  { 17006, 0x7C, 0x00 },
  { 17016, 0x7C, 0x00 },
  { 17023, 0x7C, 0x00 },
  { 17038, 0x7C, 0x00 },
  { 18043, 0x90, 0x00 },
  { 19050, 0x92, 0x00 },
  { 20075, 0x7A, 0x00 },
  { 21057, 0x90, 0x00 },
  { 21094, 0x7A, 0x00 },
  { 22017, 0x90, 0x00 },
  { 22071, 0x90, 0x00 },
  { 22077, 0x90, 0x00 },
  { 23007, 0x92, 0x00 },
  { 23008, 0x92, 0x00 },
  { 23010, 0x7C, 0x00 },
  { 23011, 0x92, 0x00 },
  { 23012, 0x7C, 0x00 },
  { 23013, 0x7C, 0x00 },
  { 26003, 0x7C, 0x00 },
  { 26040, 0x7C, 0x00 },
  { 26042, 0x7C, 0x9A },
  { 26046, 0x90, 0x00 },
  { 26047, 0x90, 0x00 },
  { 36018, 0x92, 0x00 },
  { 36019, 0x92, 0x00 },
  { 37001, 0x7A, 0x00 },
  { 38013, 0x92, 0x00 },
  { 38014, 0x92, 0x00 },
  { 38019, 0x92, 0x00 },
  { 38020, 0x92, 0x00 },
  { 44001, 0x7C, 0x00 },
  { 44032, 0x7C, 0x00 },
  { 44053, 0x7A, 0x00 },
  { 44054, 0x7A, 0x00 },
  { 44064, 0x7C, 0x00 },
  { 44070, 0x7C, 0x00 },
  { 52020, 0x7C, 0x00 },
  { 52021, 0x7A, 0x00 },
  { 52022, 0x7B, 0x00 },
  { 52023, 0x7D, 0x00 },
  { 52024, 0x7D, 0x7C },
  { 52026, 0x7D, 0x7C },
  { 52029, 0x7C, 0x00 },
  { 52031, 0x7C, 0x00 },
  { 52033, 0x7C, 0x00 },
  { 52034, 0x7B, 0x00 },
  { 52036, 0x7C, 0x00 },
};

enum class ApplyState : int {
  kNotInit = 0,
  kPendingUnpack = 1,
  kApplied = 2,
  kFailed = 3,
};

std::atomic<int> g_state{ static_cast<int>(ApplyState::kNotInit) };
std::mutex g_patch_mutex;
bool g_has_bind = false;
std::wstring g_dll_dir;

std::deque<code_patcher> g_patches;
std::vector<void*> g_code_stubs;
func_hooker g_hook_get_param_sub;
func_hooker g_hook_print_u;
func_hooker g_hook_ismbblead;
func_hooker g_hook_sjis_to_jis;
func_hooker g_hook_get_kanji_font;
func_hooker g_hook_get_ank_font;
func_hooker g_hook_select_scenario;
func_hooker g_hook_battle_outcome;
func_hooker g_hook_do_msg_disp;
func_hooker g_hook_format_str;
func_hooker g_hook_speech_win;

int g_josa_empty = 0;

using FnPutc = void(__cdecl*)(uint32_t ch);
struct FormatProxyState {
  FnPutc orig_putc = nullptr;
  uint8_t tail[3] = { 0, 0, 0 };
};
thread_local FormatProxyState* g_format_proxy = nullptr;

inline bool IsJosaMarkerPair(const uint8_t* p) {
  return p[0] == 0x02u &&
         ((p[1] >= 0x7Au && p[1] <= 0x8Au) || (p[1] >= 0x90u && p[1] <= 0xA0u));
}

void __cdecl Hook_FormatProxyPutc(uint32_t ch) {
  FormatProxyState* const st = g_format_proxy;
  if (st != nullptr) {
    const uint8_t b = static_cast<uint8_t>(ch & 0xFFu);
    st->tail[0] = st->tail[1];
    st->tail[1] = b;
    if (st->orig_putc != nullptr) {
      st->orig_putc(b);
    }
  }
}

int CountFormatArgSlots(const uint8_t* fmt) {
  int slots = 0;
  for (const uint8_t* p = fmt; *p != '\0';) {
    if (*p != '%') {
      ++p;
      continue;
    }
    ++p;
    if (*p == '%') {
      ++p;
      continue;
    }
    while (*p == ' ' || *p == '#' || *p == '+' || *p == '-' || *p == '0' || *p == '=') {
      ++p;
    }
    if (*p == '*') {
      ++slots;
      ++p;
    } else if (*p >= '0' && *p <= '9') {
      while (*p >= '0' && *p <= '9') {
        ++p;
      }
    }
    if (*p == '.') {
      ++p;
      if (*p == '*') {
        ++slots;
        ++p;
      } else if (*p >= '0' && *p <= '9') {
        while (*p >= '0' && *p <= '9') {
          ++p;
        }
      }
    }
    if (*p == 'F' || *p == 'N' || *p == 'h' || *p == 'l') {
      ++p;
    }
    if (*p == '\0') {
      break;
    }
    const uint8_t spec = *p++;
    if (spec == 'X' || spec == 'c' || spec == 'd' || spec == 'i' ||
        spec == 'o' || spec == 's' || spec == 'u' || spec == 'x') {
      ++slots;
    }
  }
  return slots;
}

bool MatchBytes(uintptr_t va, const uint8_t* expected, size_t len) {
  return memcmp(reinterpret_cast<const void*>(va), expected, len) == 0;
}

bool AddPatch(uintptr_t va, const void* data, uint32_t len) {
  g_patches.emplace_back();
  if (!g_patches.back().apply(reinterpret_cast<void*>(va), data, len)) {
    g_patches.pop_back();
    return false;
  }
  return true;
}

bool AddPatchU32(uintptr_t va, uint32_t val) {
  return AddPatch(va, &val, sizeof(val));
}

bool AddPatchU8(uintptr_t va, uint8_t val) {
  return AddPatch(va, &val, sizeof(val));
}

bool CheckExeImage(bool& out_has_bind) {
  out_has_bind = false;
  HMODULE hmod = GetModuleHandle(nullptr);
  if (reinterpret_cast<uintptr_t>(hmod) != kExpectedImageBase) {
    return false;
  }
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(hmod);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
      reinterpret_cast<const uint8_t*>(hmod) + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
  const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
  for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
    if (strncmp(reinterpret_cast<const char*>(sec[i].Name), ".bind", 5) == 0) {
      out_has_bind = true;
      break;
    }
  }
  return true;
}

bool VerifyCoreTextSignatures() {
  struct SigEntry {
    uintptr_t va;
    const uint8_t* bytes;
    size_t len;
  };
  const SigEntry kEntries[] = {
    { kVaMemAllocAnchor,   kSigMemAlloc,             sizeof(kSigMemAlloc) },
    { kVaLoadChunkFn,      kSigLoadChunk,            sizeof(kSigLoadChunk) },
    { kVaFindMsgFn,        kSigFindMsgHead,          sizeof(kSigFindMsgHead) },
    { 0x004762BE,          kSigFindMsgCount,         sizeof(kSigFindMsgCount) },
    { 0x004762DF,          kSigFindMsgTable,         sizeof(kSigFindMsgTable) },
    { 0x004762F1,          kSigFindMsgCur,           sizeof(kSigFindMsgCur) },
    { kVaGetParamSub,      kSigGetParamSub,          sizeof(kSigGetParamSub) },
    { kVaPrintU,           kSigPrintU,               sizeof(kSigPrintU) },
    { kVaDoMessageMain,    kSigDoMsgMain,            sizeof(kSigDoMsgMain) },
    { 0x00477B11,          kSigHan2Zen,              sizeof(kSigHan2Zen) },
    { 0x00477B41,          kSigLeadConsume,          sizeof(kSigLeadConsume) },
    { kVaIsMbbLead,        kSigIsMbbLead,            sizeof(kSigIsMbbLead) },
    { kVaSjisToJis,        kSigSjisToJis,            sizeof(kSigSjisToJis) },
    { kVaGetKanjiFont,     kSigGetKanjiFont,         sizeof(kSigGetKanjiFont) },
    { kVaBoldFlagSet,      kSigBoldFlagSet,          sizeof(kSigBoldFlagSet) },
    { kVaSelectScenario,   kSigSelectScenarioHead,   sizeof(kSigSelectScenarioHead) },
    { kVaScenarioStride,   kSigSelectScenarioStride, sizeof(kSigSelectScenarioStride) },
    { kVaDoMessageDisp,    kSigDoMsgDisp,            sizeof(kSigDoMsgDisp) },
    { kVaFormatStr,        kSigFormatStr,            sizeof(kSigFormatStr) },
  };
  for (const auto& e : kEntries) {
    if (!MatchBytes(e.va, e.bytes, e.len)) {
      return false;
    }
  }
  return true;
}

uint32_t ReadBe32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) |
         (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8)  |
         static_cast<uint32_t>(p[3]);
}

void DetermineChunkConstants(uint32_t& out_chunk0, uint32_t& out_alloc) {
  out_chunk0 = 0x187E;
  out_alloc  = 0x8012;

  const std::wstring msg_path = g_dll_dir + L"MESSAGE.S5";
  HANDLE h = CreateFileW(msg_path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return;
  }

  uint8_t hdr[0x3B4] = { 0 };
  DWORD read_bytes = 0;
  BOOL ok = ReadFile(h, hdr, sizeof(hdr), &read_bytes, nullptr);
  CloseHandle(h);
  if (ok == FALSE || read_bytes < sizeof(hdr) || memcmp(hdr, "LS11", 4) != 0) {
    return;
  }

  uint32_t chunk0 = ReadBe32(hdr + 0x114);
  uint32_t max_chunk = chunk0;
  for (uint32_t i = 0; i < 56; ++i) {
    uint32_t unc = ReadBe32(hdr + 0x110 + i * 12 + 4);
    if (unc > max_chunk) {
      max_chunk = unc;
    }
  }

  if (chunk0 >= 4 && chunk0 < 0x10000 && max_chunk >= 4 &&
      chunk0 + max_chunk < 0x100000) {
    out_chunk0 = chunk0;
    out_alloc = (std::max)(0x8012u, chunk0 + max_chunk);
  }
}

// Postposition parameter hook: FUN_00476a80 (__cdecl(uint8_t* out))
using FnGetParamSub = uint32_t(__cdecl*)(uint8_t* out);
uint32_t __cdecl Hook_GetParamSub(uint8_t* out) {
  const uint8_t mode = *reinterpret_cast<const uint8_t*>(kVaSMemoryMsg + 0x10);
  const uint8_t* mem = *reinterpret_cast<const uint8_t* const*>(kVaSMemoryMsg + 0x0C);
  const uint32_t size = *reinterpret_cast<const uint32_t*>(kVaSMemoryMsg + 0x04);
  const uint32_t cur  = *reinterpret_cast<const uint32_t*>(kVaReadCursor);

  if ((mode == 1 || mode == 4) && mem != nullptr && cur < size && size - cur >= 2 &&
      mem[cur] == 0x02 && mem[cur + 1] >= 0x7A && mem[cur + 1] <= 0x8A) {
    const uint8_t op = mem[cur + 1];
    *reinterpret_cast<uint32_t*>(kVaReadCursor) = cur + 2;
    g_josa_empty = 0;

    if (out == nullptr) {
      return 0;
    }

    uint8_t tail[3] = { 0 };
    GetOutputTail(tail);

    const char* pa = GetPaCP949(tail, static_cast<uint32_t>(op - 0x7A), false);
    size_t len = strlen(pa);
    if (len > 18) len = 18;
    memcpy(out, pa, len);
    if (op == 0x8A) {
      out[len] = '\0';
      if (out[0] == '\0') {
        g_josa_empty = 1;
      }
    } else {
      out[len] = ' ';
      out[len + 1] = '\0';
    }
    return 0;
  }

  return g_hook_get_param_sub.trampoline<FnGetParamSub>()(out);
}

// Empty-postposition %u suppression hook: FUN_004760e0 (__cdecl(uint32_t v))
using FnPrintU = void(__cdecl*)(uint32_t v);
void __cdecl Hook_PrintU(uint32_t v) {
  if (g_josa_empty != 0) {
    g_josa_empty = 0;
    return;
  }
  g_hook_print_u.trampoline<FnPrintU>()(v);
}

// EUC-KR lead byte hook: _ismbblead (0x0049c83b, __cdecl(uint32_t c))
int __cdecl Hook_IsLead(uint32_t c) {
  return ((c >= 0xA1 && c <= 0xC8) ||
          (c >= 0x81 && c <= 0x9F) ||
          (c >= 0xE0 && c <= 0xFC)) ? 1 : 0;
}

// SJIS-to-JIS / KS index hook: FUN_0049c869 (__cdecl(uint32_t code))
using FnSjisToJis = uint32_t(__cdecl*)(uint32_t code);
uint32_t __cdecl Hook_SjisToJis(uint32_t code) {
  const uint8_t hi = static_cast<uint8_t>((code >> 8) & 0xFF);
  if (hi >= 0xA1 && hi <= 0xC8) {
    return 0x8000u | static_cast<uint32_t>(ToKS(static_cast<uint16_t>(code & 0xFFFFu)));
  }
  return g_hook_sjis_to_jis.trampoline<FnSjisToJis>()(code);
}

// Kanji glyph lookup hook: FUN_0041ed10 (__cdecl(uint32_t jis, uint8_t* out32))
using FnGetKanjiFont = void(__cdecl*)(uint32_t jis, uint8_t* out32);
void __cdecl Hook_GetKanjiFont(uint32_t jis, uint8_t* out32) {
  if (((jis & 0xFFFFu) & 0x8000u) != 0) {
    GetKanjiGlyph(jis & 0x7FFFu, out32);
    return;
  }
  g_hook_get_kanji_font.trampoline<FnGetKanjiFont>()(jis, out32);
}

// ankfont.dat hook: FUN_0041df20 (__cdecl(uint32_t ch, uint8_t* out16))
using FnGetAnkFont = void(__cdecl*)(uint32_t ch, uint8_t* out16);
void __cdecl Hook_GetAnkFont(uint32_t ch, uint8_t* out16) {
  if (GetAnkGlyph(ch, out16)) {
    return;
  }
  g_hook_get_ank_font.trampoline<FnGetAnkFont>()(ch, out16);
}

// Format hook: 0x0049CA40 (__cdecl(void* putc_fn, const uint8_t* fmt, const uint32_t* args))
using FnFormatStr = int(__cdecl*)(void* putc_fn, const uint8_t* fmt, const uint32_t* args);
int __cdecl Hook_Format(void* putc_fn, const uint8_t* fmt, const uint32_t* args) {
  const auto orig_format = g_hook_format_str.trampoline<FnFormatStr>();
  if (fmt == nullptr || putc_fn == nullptr) {
    return orig_format(putc_fn, fmt, args);
  }

  bool has_marker = false;
  for (const uint8_t* p = fmt; *p != '\0'; ++p) {
    if (IsJosaMarkerPair(p)) {
      has_marker = true;
      break;
    }
  }
  if (!has_marker) {
    return orig_format(putc_fn, fmt, args);
  }

  FormatProxyState state;
  state.orig_putc = reinterpret_cast<FnPutc>(putc_fn);
  FormatProxyState* const prev_state = g_format_proxy;
  g_format_proxy = &state;

  int total_written = 0;
  int arg_offset = 0;
  const uint8_t* seg_start = fmt;
  const uint8_t* p = fmt;

  auto flush_segment = [&](const uint8_t* end) {
    const size_t seg_len = static_cast<size_t>(end - seg_start);
    if (seg_len == 0) {
      return;
    }
    char stack_buf[512];
    std::string heap_buf;
    const uint8_t* seg_fmt = nullptr;
    if (seg_len < sizeof(stack_buf)) {
      memcpy(stack_buf, seg_start, seg_len);
      stack_buf[seg_len] = '\0';
      seg_fmt = reinterpret_cast<const uint8_t*>(stack_buf);
    } else {
      heap_buf.assign(reinterpret_cast<const char*>(seg_start), seg_len);
      seg_fmt = reinterpret_cast<const uint8_t*>(heap_buf.c_str());
    }
    const uint32_t* seg_args = (args != nullptr) ? (args + arg_offset) : nullptr;
    total_written += orig_format(
        reinterpret_cast<void*>(Hook_FormatProxyPutc), seg_fmt, seg_args);
    if (args != nullptr) {
      arg_offset += CountFormatArgSlots(seg_fmt);
    }
  };

  while (*p != '\0') {
    if (IsJosaMarkerPair(p)) {
      flush_segment(p);
      const uint8_t op = p[1];
      const bool is_num = (op >= 0x90u);
      const uint32_t idx = static_cast<uint32_t>(op - (is_num ? 0x90u : 0x7Au));
      const char* pa = GetPaCP949(state.tail, idx, is_num);
      for (const uint8_t* q = reinterpret_cast<const uint8_t*>(pa); *q != '\0'; ++q) {
        Hook_FormatProxyPutc(*q);
        ++total_written;
      }
      p += 2;
      seg_start = p;
    } else {
      ++p;
    }
  }
  flush_segment(p);

  g_format_proxy = prev_state;
  return total_written;
}

// Battle outcome popup replacement: FUN_0043e810 (__cdecl void(void))
void __cdecl Hook_BattleOutcome() {
  using FnGetLoserSide = uint32_t(__cdecl*)();
  using FnGetSlot = uint32_t(__cdecl*)(uint32_t side);
  using FnIsPlayerSide = uint32_t(__cdecl*)(uint32_t slot);
  using FnGetRulerId = uint16_t(__cdecl*)(uint32_t slot);
  using FnGetName = const char*(__cdecl*)(uint32_t id);
  using FnGetOutcomeType = uint32_t(__cdecl*)();
  using FnGetMessage = const char*(__cdecl*)(uint32_t msg_id);
  using FnShowPopup = void(__cdecl*)(const char* text, uint32_t a, uint32_t b, uint32_t c);

  const uint32_t side = reinterpret_cast<FnGetLoserSide>(0x00443DC0)();
  const uint32_t slot_main = reinterpret_cast<FnGetSlot>(0x00443340)(side);
  const uint32_t flag = reinterpret_cast<FnIsPlayerSide>(0x0044DEB0)(slot_main);
  const uint32_t slot_other = reinterpret_cast<FnGetSlot>(0x00443340)(side ^ 1u);
  const uint16_t ruler_id = reinterpret_cast<FnGetRulerId>(0x0044D520)(slot_other);
  const char* ruler_name = reinterpret_cast<FnGetName>(0x004025C0)(ruler_id);
  const uint32_t outcome = reinterpret_cast<FnGetOutcomeType>(0x00443DE0)();

  char* dst = reinterpret_cast<char*>(0x004DCEE8);
  const char* name = (ruler_name != nullptr) ? ruler_name : "";
  const char* msg = dst;
  switch (outcome) {
    case 0:
      snprintf(dst, 256, "%s\xB1\xBA\xC0\xC7 \xB1\xBA\xC1\xD6%s", name,
               (flag != 0)
                   ? "\xB8\xA6 \xBE\xB2\xB7\xAF\xB6\xDF\xB7\xC8\xBD\xC0\xB4\xCF\xB4\xD9."
                   : "\xB0\xA1 \xBE\xB2\xB7\xAF\xC1\xB3\xBD\xC0\xB4\xCF\xB4\xD9.");
      break;
    case 1:
      snprintf(dst, 256, "%s\xB1\xBA%s", name,
               (flag != 0)
                   ? "\xC0\xBB \xC0\xFC\xB8\xEA\xBD\xC3\xC4\xD7\xBD\xC0\xB4\xCF\xB4\xD9."
                   : "\xC0\xCC \xC0\xFC\xB8\xEA\xB5\xC7\xBE\xFA\xBD\xC0\xB4\xCF\xB4\xD9.");
      break;
    case 2:
      snprintf(dst, 256,
               "%s\xB1\xBA\xC0\xBA \xC0\xFC\xC0\xE5\xC0\xB8\xB7\xCE\xBA\xCE\xC5\xCD "
               "\xC5\xF0\xB0\xA2\xC7\xDF\xBD\xC0\xB4\xCF\xB4\xD9.",
               name);
      break;
    case 3:
      snprintf(dst, 256, "%s\xB1\xBA\xC0\xBA \xC7\xD7\xBA\xB9\xC7\xDF\xBD\xC0\xB4\xCF\xB4\xD9.",
               name);
      break;
    case 4:
      snprintf(dst, 256, "%s",
               (flag != 0)
                   ? "\xB8\xF0\xB5\xE7 \xBC\xBA\xC0\xBB \xC7\xD4\xB6\xF4\xBD\xC3\xC4\xD7\xBD\xC0\xB4\xCF\xB4\xD9."
                   : "\xB8\xF0\xB5\xE7 \xBC\xBA\xC0\xCC \xC7\xD4\xB6\xF4\xB5\xC7\xBE\xFA\xBD\xC0\xB4\xCF\xB4\xD9.");
      break;
    case 6:
      if (flag == 0) {
        msg = reinterpret_cast<FnGetMessage>(0x00477C60)(0x5217);
        reinterpret_cast<FnShowPopup>(0x0040DD50)(msg, 0xFFFFu, 2u, 0xFFFFu);
        return;
      }
      snprintf(dst, 256, "\xBC\xBA\xC0\xBB \xC1\xF6\xC4\xD1\xB3\xC2\xBD\xC0\xB4\xCF\xB4\xD9.");
      break;
    default:
      snprintf(dst, 256, "%s\xB1\xBA\xBD\xC0\xB4\xCF\xB4\xD9.", name);
      break;
  }
  reinterpret_cast<FnShowPopup>(0x0040DD50)(msg, 0xFFFFu, 2u, 0xFFFFu);
}

// Scenario selection fix: FUN_0048d4f0 (__cdecl int(void))
// Original stack buffer uses 0x17-byte stride (23B), which overflows on 28B Korean titles.
int __cdecl Hook_SelectScenario() {
  using FnBgmPush = void(__cdecl*)(uint32_t);
  using FnGetScenarioStr = const char*(__cdecl*)(int);
  using FnShowMenu = uint32_t(__cdecl*)(uint32_t, const char* const*, uint32_t, uint32_t, uint32_t);
  using FnBgmPop = void(__cdecl*)();

  reinterpret_cast<FnBgmPush>(0x0049BD90)(0x19A);
  char items[11][64] = {};
  const char* ptrs[11] = {};
  for (int i = 0; i < 11; ++i) {
    const char* s = reinterpret_cast<FnGetScenarioStr>(0x0048D310)(i);
    if (s != nullptr) {
      size_t len = strlen(s);
      if (len >= sizeof(items[i])) {
        len = sizeof(items[i]) - 1;
      }
      memcpy(items[i], s, len);
      items[i][len] = '\0';
    }
    ptrs[i] = items[i];
  }
  const uint32_t sel = reinterpret_cast<FnShowMenu>(0x0040F290)(
      11, ptrs, 1, 11, 0);
  reinterpret_cast<FnBgmPop>(0x0049BDB0)();
  if (sel == 0xFFFFu || sel >= 11u) {
    return 0;
  }
  return static_cast<int>(sel) + 1;
}

// Speech dialog positioning hook: FUN_0040f640 (__thiscall(void* self, int x, int y, ...))
using FnSpeechWin = void(__fastcall*)(
    void* self, void* edx,
    int32_t x, int32_t y, uint32_t portrait_id,
    const char* text, const uint8_t* name, uint32_t is_right);
void __fastcall Hook_SpeechWin(
    void* self, void* edx,
    int32_t x, int32_t y, uint32_t portrait_id,
    const char* text, const uint8_t* name, uint32_t is_right) {
  if (x != 0xFFFF) {
    const int32_t screen_left = *reinterpret_cast<const int32_t*>(kVaScreenLeftX);
    if (x - screen_left >= 0xD0) {
      x -= 0x40;
    }
  }
  g_hook_speech_win.trampoline<FnSpeechWin>()(
      self, edx, x, y, portrait_id, text, name, is_right);
}

// Menu item / button text helper: 0x004855E0 originally called Draw::Printf(&DAT_004DF700, str),
// bypassing 0x004BE0A4 -> 0x00411490 (built-in bold digits 0x004C17F8).
// Sam5.exe FUN_1020_448b calls Draw::PutS(0x1248:0000, 0x7FFF, str) instead.
void __cdecl Hook_MenuDrawPutS(void* draw_obj, const char* str) {
  using FnDrawPutSThis = void(__fastcall*)(void* self, void* edx, const char* s, int max_len);
  reinterpret_cast<FnDrawPutSThis>(kVaDrawPutS)(draw_obj, nullptr, str, 0x7FFF);
}

const MsgJosaEntry* FindMsgJosaEntry(uint32_t msg_id) {
  if (msg_id > 0xFFFFu) {
    return nullptr;
  }
  const uint16_t id16 = static_cast<uint16_t>(msg_id);
  const auto* begin = kMsgJosaTable;
  const auto* end = kMsgJosaTable + _countof(kMsgJosaTable);
  const auto* it = std::lower_bound(
      begin, end, id16,
      [](const MsgJosaEntry& e, uint16_t val) { return e.msg_id < val; });
  if (it != end && it->msg_id == id16) {
    return it;
  }
  return nullptr;
}

void RewriteFmtJosaPlaceholders(uint32_t msg_id, uint8_t* buf) {
  if (buf == nullptr) {
    return;
  }
  const MsgJosaEntry* entry = FindMsgJosaEntry(msg_id);
  if (entry == nullptr) {
    return;
  }

  const uint8_t ops[2] = { entry->op0, entry->op1 };
  size_t op_idx = 0;
  for (uint8_t* p = buf; *p != '\0' && op_idx < 2 && ops[op_idx] != 0;) {
    if (*p >= 0x80u) {
      if (p[1] != '\0') {
        p += 2;
      } else {
        ++p;
      }
      continue;
    }
    const uint8_t op = ops[op_idx];
    if (op < 0x90u) {
      if (p[0] == '%' && p[1] == 's' && p[2] == '%' && p[3] == 's') {
        p[2] = 0x02u;
        p[3] = op;
        ++op_idx;
        p += 4;
        continue;
      }
    } else {
      if (p[0] == '%' && (p[1] == 'u' || p[1] == 'd') &&
          p[2] == '%' && p[3] == 's') {
        p[2] = 0x02u;
        p[3] = op;
        ++op_idx;
        p += 4;
        continue;
      }
      if (p[0] == '%' && p[1] == 'l' && p[2] == 'u' &&
          p[3] == '%' && p[4] == 's') {
        p[3] = 0x02u;
        p[4] = op;
        ++op_idx;
        p += 5;
        continue;
      }
    }
    ++p;
  }
}

// Message dispatch hook: FUN_00477b70 (__cdecl, 7 args)
using FnDoMessageDispatch = uint32_t(__cdecl*)(
    uint32_t msg_id, uint32_t a2, uint32_t a3, uint32_t a4,
    uint32_t a5, uint32_t a6, uint32_t a7);
uint32_t __cdecl Hook_DoMessageDispatch(
    uint32_t msg_id, uint32_t a2, uint32_t a3, uint32_t a4,
    uint32_t a5, uint32_t a6, uint32_t a7) {
  const uint32_t ret = g_hook_do_msg_disp.trampoline<FnDoMessageDispatch>()(
      msg_id, a2, a3, a4, a5, a6, a7);
  if (ret != 0) {
    RewriteFmtJosaPlaceholders(msg_id, reinterpret_cast<uint8_t*>(ret));
  }
  return ret;
}

void ApplyDataPatches() {
  const uint8_t kSigTitle[8] = { 0x8E, 0x4F, 0x9A, 0xA0, 0x8E, 0x75, 0x87, 0x58 };
  if (MatchBytes(kVaTitleStr, kSigTitle, sizeof(kSigTitle))) {
    static constexpr char kTitleKor[] = "ß²ÏÐò¤¥´ with ÆÄ¿ö¾÷Å°Æ®";
    AddPatch(kVaTitleStr, kTitleKor, sizeof(kTitleKor));
  }

  if (MatchBytes(kVaSpecialPtrs401,
                 reinterpret_cast<const uint8_t*>(kOrigSpecialPtrs401),
                 sizeof(kOrigSpecialPtrs401))) {
    uint32_t special_ptrs[14] = {};
    for (size_t i = 0; i < 14; ++i) {
      special_ptrs[i] = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kSpecialNames401[i]));
    }
    AddPatch(kVaSpecialPtrs401, special_ptrs, sizeof(special_ptrs));
  }

  // Cluster 1: 148 officers (stride 38, name+yomi 20B)
  constexpr uint32_t kC1Stride = 38;
  constexpr uint32_t kC1Count = 148;
  constexpr uint32_t kC1Bytes = kC1Stride * kC1Count;
  if (MatchBytes(kVaCluster1, kCluster1OrigFirst20, 20) &&
      MatchBytes(kVaCluster1 + (kC1Count - 1) * kC1Stride, kCluster1OrigLast20, 20)) {
    std::vector<uint8_t> buf(kC1Bytes);
    memcpy(buf.data(), reinterpret_cast<const void*>(kVaCluster1), kC1Bytes);
    for (uint32_t i = 0; i < kC1Count; ++i) {
      uint8_t* rec = buf.data() + i * kC1Stride;
      memset(rec, 0, 20);
      memcpy(rec, kCluster1Names[i], 9);
    }
    AddPatch(kVaCluster1, buf.data(), kC1Bytes);
  }

  // Cluster 2: 47 cities (stride 32, name+yomi 12B; [12..31] preserved)
  constexpr uint32_t kC2Stride = 32;
  constexpr uint32_t kC2Count = 47;
  constexpr uint32_t kC2Bytes = kC2Stride * kC2Count;
  if (MatchBytes(kVaCluster2, kCluster2OrigFirst12, 12) &&
      MatchBytes(kVaCluster2 + (kC2Count - 1) * kC2Stride, kCluster2OrigLast12, 12)) {
    std::vector<uint8_t> buf(kC2Bytes);
    memcpy(buf.data(), reinterpret_cast<const void*>(kVaCluster2), kC2Bytes);
    for (uint32_t i = 0; i < kC2Count; ++i) {
      uint8_t* rec = buf.data() + i * kC2Stride;
      memset(rec, 0, 12);
      memcpy(rec, kCluster2Names[i], 5);
    }
    AddPatch(kVaCluster2, buf.data(), kC2Bytes);
  }

  // Cluster 3: 352 officers (stride 38, name+yomi 20B)
  constexpr uint32_t kC3Stride = 38;
  constexpr uint32_t kC3Count = 352;
  constexpr uint32_t kC3Bytes = kC3Stride * kC3Count;
  if (MatchBytes(kVaCluster3, kCluster3OrigFirst20, 20) &&
      MatchBytes(kVaCluster3 + (kC3Count - 1) * kC3Stride, kCluster3OrigLast20, 20)) {
    std::vector<uint8_t> buf(kC3Bytes);
    memcpy(buf.data(), reinterpret_cast<const void*>(kVaCluster3), kC3Bytes);
    for (uint32_t i = 0; i < kC3Count; ++i) {
      uint8_t* rec = buf.data() + i * kC3Stride;
      memset(rec, 0, 20);
      memcpy(rec, kCluster3Names[i], 9);
    }
    AddPatch(kVaCluster3, buf.data(), kC3Bytes);
  }

  if (MatchBytes(kVaWindowSizePtrs,
                 reinterpret_cast<const uint8_t*>(kOrigWindowSizePtrs2),
                 sizeof(kOrigWindowSizePtrs2))) {
    uint32_t window_size_ptrs[2] = {};
    for (size_t i = 0; i < 2; ++i) {
      window_size_ptrs[i] = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kWindowSizeStrings2[i]));
    }
    AddPatch(kVaWindowSizePtrs, window_size_ptrs, sizeof(window_size_ptrs));
  }

  if (MatchBytes(kVaSoundModeStr, kOrigSoundModeStr15, sizeof(kOrigSoundModeStr15))) {
    AddPatch(kVaSoundModeStr, kSoundModeStr15, sizeof(kSoundModeStr15));
  }

  if (MatchBytes(kVaSoundTrackPtrs,
                 reinterpret_cast<const uint8_t*>(kOrigSoundTrackPtrs20),
                 sizeof(kOrigSoundTrackPtrs20))) {
    uint32_t sound_track_ptrs[20] = {};
    for (size_t i = 0; i < 20; ++i) {
      sound_track_ptrs[i] = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kSoundTrackNames20[i]));
    }
    AddPatch(kVaSoundTrackPtrs, sound_track_ptrs, sizeof(sound_track_ptrs));
  }

  bool hwk_ptrs_ok = true;
  for (size_t i = 0; i < _countof(kUiDataPtrSites); ++i) {
    const auto& s = kUiDataPtrSites[i];
    if (*reinterpret_cast<const uint32_t*>(s.ptr_va) != s.orig_va) {
      hwk_ptrs_ok = false;
      break;
    }
  }
  if (hwk_ptrs_ok) {
    for (size_t i = 0; i < _countof(kUiDataPtrSites); ++i) {
      const auto& s = kUiDataPtrSites[i];
      const uint32_t new_ptr = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kUiStrings16[s.str_idx]));
      AddPatchU32(s.ptr_va, new_ptr);
    }
  }

  // 55 general ranks (0x004BE4C0, stride 8, bytes [0..4])
  constexpr uint32_t kRankStride = 8;
  constexpr uint32_t kRankCount = 55;
  constexpr uint32_t kRankBytes = kRankStride * kRankCount;
  if (MatchBytes(kVaRanksTable, kRanksOrigFirst5, 5) &&
      MatchBytes(kVaRanksTable + (kRankCount - 1) * kRankStride, kRanksOrigLast5, 5)) {
    std::vector<uint8_t> buf(kRankBytes);
    memcpy(buf.data(), reinterpret_cast<const void*>(kVaRanksTable), kRankBytes);
    for (uint32_t i = 0; i < kRankCount; ++i) {
      uint8_t* rec = buf.data() + i * kRankStride;
      memset(rec, 0, 5);
      memcpy(rec, kRankNames55[i], 5);
    }
    AddPatch(kVaRanksTable, buf.data(), kRankBytes);
  }

  // 32 canonical items x 2 tables (0x004BFA60 live & 0x004C00A0 init, stride 16, bytes [3..15])
  constexpr uint32_t kItemStride = 16;
  constexpr uint32_t kItemCount = 32;
  constexpr uint32_t kItemBytes = kItemStride * kItemCount;
  for (const uintptr_t tbl_va : { kVaItemsTableLive, kVaItemsTableInit }) {
    if (MatchBytes(tbl_va, kItemsOrigFirst16, 16) &&
        MatchBytes(tbl_va + (kItemCount - 1) * kItemStride, kItemsOrigLast16, 16)) {
      std::vector<uint8_t> buf(kItemBytes);
      memcpy(buf.data(), reinterpret_cast<const void*>(tbl_va), kItemBytes);
      for (uint32_t i = 0; i < kItemCount; ++i) {
        uint8_t* rec = buf.data() + i * kItemStride;
        memset(rec + 3, 0, 13);
        memcpy(rec + 3, kItemNames32[i], 13);
      }
      AddPatch(tbl_va, buf.data(), kItemBytes);
    }
  }

  // 13 formations (0x004C0D88, stride 10, bytes [0..4])
  constexpr uint32_t kFormStride = 10;
  constexpr uint32_t kFormCount = 13;
  constexpr uint32_t kFormBytes = kFormStride * kFormCount;
  if (MatchBytes(kVaFormationsTable, kFormationsOrigFirst5, 5) &&
      MatchBytes(kVaFormationsTable + (kFormCount - 1) * kFormStride, kFormationsOrigLast5, 5)) {
    std::vector<uint8_t> buf(kFormBytes);
    memcpy(buf.data(), reinterpret_cast<const void*>(kVaFormationsTable), kFormBytes);
    for (uint32_t i = 0; i < kFormCount; ++i) {
      uint8_t* rec = buf.data() + i * kFormStride;
      memset(rec, 0, 5);
      memcpy(rec, kFormationNames13[i], 5);
    }
    AddPatch(kVaFormationsTable, buf.data(), kFormBytes);
  }

  // .data pointer tables
  bool data_ptrs_ok = true;
  for (size_t i = 0; i < _countof(kExtraDataPtrSites); ++i) {
    const auto& s = kExtraDataPtrSites[i];
    if (*reinterpret_cast<const uint32_t*>(s.ptr_va) != s.orig_va) {
      data_ptrs_ok = false;
      break;
    }
  }
  if (data_ptrs_ok) {
    for (size_t i = 0; i < _countof(kExtraDataPtrSites); ++i) {
      const auto& s = kExtraDataPtrSites[i];
      const uint32_t new_ptr = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kExtraUiStrings[s.str_idx]));
      AddPatchU32(s.ptr_va, new_ptr);
    }
  }
}

void ApplyUiStringPatches() {
  bool hwk_ok = true;
  for (size_t i = 0; i < _countof(kUiSites21); ++i) {
    const auto& s = kUiSites21[i];
    if (!MatchBytes(s.insn_va, s.expected, s.insn_len)) {
      hwk_ok = false;
      break;
    }
  }
  if (hwk_ok) {
    for (size_t i = 0; i < _countof(kUiSites21); ++i) {
      const auto& s = kUiSites21[i];
      const uint32_t new_ptr = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kUiStrings16[s.str_idx]));
      AddPatchU32(s.insn_va + s.imm_offset, new_ptr);
    }
  }

  bool inplace_ok = true;
  for (size_t i = 0; i < _countof(kInPlaceRdataPatches); ++i) {
    const auto& r = kInPlaceRdataPatches[i];
    if (!MatchBytes(r.va, r.orig, r.len)) {
      inplace_ok = false;
      break;
    }
  }
  if (inplace_ok) {
    for (size_t i = 0; i < _countof(kInPlaceRdataPatches); ++i) {
      const auto& r = kInPlaceRdataPatches[i];
      AddPatch(r.va, r.patched, r.len);
    }
  }

  bool text_ok = true;
  for (size_t i = 0; i < _countof(kExtraUiTextSites); ++i) {
    const auto& s = kExtraUiTextSites[i];
    if (!MatchBytes(s.insn_va, s.expected, s.insn_len)) {
      text_ok = false;
      break;
    }
  }
  if (text_ok) {
    for (size_t i = 0; i < _countof(kExtraUiTextSites); ++i) {
      const auto& s = kExtraUiTextSites[i];
      const uint32_t new_ptr = static_cast<uint32_t>(
          reinterpret_cast<uintptr_t>(kExtraUiStrings[s.str_idx]));
      AddPatchU32(s.insn_va + s.imm_offset, new_ptr);
    }
  }
}

void RollbackPatchesAndStubs(size_t patch_mark, size_t stub_mark) {
  while (g_patches.size() > patch_mark) {
    g_patches.back().undo();
    g_patches.pop_back();
  }
  while (g_code_stubs.size() > stub_mark) {
    VirtualFree(g_code_stubs.back(), 0, MEM_RELEASE);
    g_code_stubs.pop_back();
  }
}

void ApplyDialogSizePatches() {
  if (!MatchBytes(kVaSpeechWin, kSigSpeechWinHead, sizeof(kSigSpeechWinHead))) {
    return;
  }
  for (size_t i = 0; i < _countof(kDialogSizePatches); ++i) {
    const auto& d = kDialogSizePatches[i];
    if (!MatchBytes(d.insn_va, d.expected, d.insn_len)) {
      return;
    }
  }
  const size_t pm = g_patches.size();
  const size_t sm = g_code_stubs.size();
  for (size_t i = 0; i < _countof(kDialogSizePatches); ++i) {
    const auto& d = kDialogSizePatches[i];
    if (!AddPatchU32(d.insn_va + d.imm_offset, d.patched_val)) {
      RollbackPatchesAndStubs(pm, sm);
      return;
    }
  }
  if (!g_hook_speech_win.install_trampoline(
          reinterpret_cast<FARPROC>(kVaSpeechWin),
          reinterpret_cast<FARPROC>(Hook_SpeechWin), 8, 0)) {
    RollbackPatchesAndStubs(pm, sm);
  }
}

bool VerifyExtraImmPatchGroup(const ExtraDialogImmPatch* patches, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const auto& d = patches[i];
    if (!MatchBytes(d.insn_va, d.expected, d.insn_len)) {
      return false;
    }
  }
  return true;
}

bool ApplyExtraImmPatchGroup(const ExtraDialogImmPatch* patches, size_t count) {
  for (size_t i = 0; i < count; ++i) {
    const auto& d = patches[i];
    const bool ok = (d.imm_size == 1)
                        ? AddPatchU8(d.insn_va + d.imm_offset,
                                     static_cast<uint8_t>(d.patched_val))
                        : AddPatchU32(d.insn_va + d.imm_offset, d.patched_val);
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool InstallPushXYDetour(uintptr_t site_va, uint8_t push_y, uint32_t new_x,
                         uintptr_t resume_va) {
  uint8_t* stub = reinterpret_cast<uint8_t*>(VirtualAlloc(
      nullptr, 13, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (stub == nullptr) {
    return false;
  }

  stub[0] = 0x6A;
  stub[1] = push_y;
  stub[2] = 0x68;
  memcpy(stub + 3, &new_x, sizeof(new_x));
  stub[7] = 0x56;
  stub[8] = 0xE9;
  const uint32_t rel_back = static_cast<uint32_t>(
      resume_va - reinterpret_cast<uintptr_t>(stub + 13));
  memcpy(stub + 9, &rel_back, sizeof(rel_back));
  FlushInstructionCache(GetCurrentProcess(), stub, 13);

  uint8_t jmp_to_stub[5] = { 0xE9, 0, 0, 0, 0 };
  const uint32_t rel_stub = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(stub) - (site_va + 5));
  memcpy(jmp_to_stub + 1, &rel_stub, sizeof(rel_stub));
  if (!AddPatch(site_va, jmp_to_stub, sizeof(jmp_to_stub))) {
    VirtualFree(stub, 0, MEM_RELEASE);
    return false;
  }
  g_code_stubs.push_back(stub);
  return true;
}

bool InstallPushU32PairDetour(uintptr_t site_va, uint32_t first_push,
                              uint32_t second_push, uintptr_t resume_va) {
  uint8_t* stub = reinterpret_cast<uint8_t*>(VirtualAlloc(
      nullptr, 15, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (stub == nullptr) {
    return false;
  }

  stub[0] = 0x68;
  memcpy(stub + 1, &first_push, sizeof(first_push));
  stub[5] = 0x68;
  memcpy(stub + 6, &second_push, sizeof(second_push));
  stub[10] = 0xE9;
  const uint32_t rel_back = static_cast<uint32_t>(
      resume_va - reinterpret_cast<uintptr_t>(stub + 15));
  memcpy(stub + 11, &rel_back, sizeof(rel_back));
  FlushInstructionCache(GetCurrentProcess(), stub, 15);

  uint8_t jmp_to_stub[7] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90 };
  const uint32_t rel_stub = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(stub) - (site_va + 5));
  memcpy(jmp_to_stub + 1, &rel_stub, sizeof(rel_stub));
  if (!AddPatch(site_va, jmp_to_stub, sizeof(jmp_to_stub))) {
    VirtualFree(stub, 0, MEM_RELEASE);
    return false;
  }
  g_code_stubs.push_back(stub);
  return true;
}

bool InstallCmpEdiU32JbDetour(uintptr_t site_va, uint32_t cmp_val,
                              uintptr_t jb_target_va, uintptr_t fallthrough_va) {
  uint8_t* stub = reinterpret_cast<uint8_t*>(VirtualAlloc(
      nullptr, 17, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (stub == nullptr) {
    return false;
  }

  stub[0] = 0x81;
  stub[1] = 0xFF;
  memcpy(stub + 2, &cmp_val, sizeof(cmp_val));
  stub[6] = 0x0F;
  stub[7] = 0x82;
  const uint32_t rel_jb = static_cast<uint32_t>(
      jb_target_va - reinterpret_cast<uintptr_t>(stub + 12));
  memcpy(stub + 8, &rel_jb, sizeof(rel_jb));
  stub[12] = 0xE9;
  const uint32_t rel_next = static_cast<uint32_t>(
      fallthrough_va - reinterpret_cast<uintptr_t>(stub + 17));
  memcpy(stub + 13, &rel_next, sizeof(rel_next));
  FlushInstructionCache(GetCurrentProcess(), stub, 17);

  uint8_t jmp_to_stub[5] = { 0xE9, 0, 0, 0, 0 };
  const uint32_t rel_stub = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(stub) - (site_va + 5));
  memcpy(jmp_to_stub + 1, &rel_stub, sizeof(rel_stub));
  if (!AddPatch(site_va, jmp_to_stub, sizeof(jmp_to_stub))) {
    VirtualFree(stub, 0, MEM_RELEASE);
    return false;
  }
  g_code_stubs.push_back(stub);
  return true;
}

bool InstallINSelCellDetour(uintptr_t site_va, uintptr_t resume_va) {
  uint8_t* stub = reinterpret_cast<uint8_t*>(VirtualAlloc(
      nullptr, 18, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (stub == nullptr) {
    return false;
  }

  const uint8_t body[13] = {
    0x8D, 0x2C, 0xED, 0x08, 0x00, 0x00, 0x00,  // lea ebp, [ebp*8 + 0x8]
    0xC1, 0xE6, 0x05,                          // shl esi, 5
    0x83, 0xC6, 0x14,                          // add esi, 0x14
  };
  memcpy(stub, body, sizeof(body));
  stub[13] = 0xE9;
  const uint32_t rel_back = static_cast<uint32_t>(
      resume_va - reinterpret_cast<uintptr_t>(stub + 18));
  memcpy(stub + 14, &rel_back, sizeof(rel_back));
  FlushInstructionCache(GetCurrentProcess(), stub, 18);

  uint8_t jmp_to_stub[10] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90 };
  const uint32_t rel_stub = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(stub) - (site_va + 5));
  memcpy(jmp_to_stub + 1, &rel_stub, sizeof(rel_stub));
  if (!AddPatch(site_va, jmp_to_stub, sizeof(jmp_to_stub))) {
    VirtualFree(stub, 0, MEM_RELEASE);
    return false;
  }
  g_code_stubs.push_back(stub);
  return true;
}

bool InstallNouSetBonusXDetour(uintptr_t site_va, uintptr_t resume_va) {
  // Replace `push 0xF0` (5 bytes at 0x00497F88) inside NouSetWindow::DrawWindow loop:
  //   if (ebx == 0x10) push 0xB8 ("bonus point", matching Sam5.exe FUN_1050_dded)
  //   else             push 0xF0
  //   jmp resume_va
  uint8_t* stub = reinterpret_cast<uint8_t*>(VirtualAlloc(
      nullptr, 22, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (stub == nullptr) {
    return false;
  }

  const uint32_t x_bonus = 0x000000B8u;
  const uint32_t x_stat = 0x000000F0u;
  stub[0] = 0x83;  // cmp ebx, 0x10
  stub[1] = 0xFB;
  stub[2] = 0x10;
  stub[3] = 0x75;  // jne +7 -> stub[12]
  stub[4] = 0x07;
  stub[5] = 0x68;  // push 0xB8
  memcpy(stub + 6, &x_bonus, sizeof(x_bonus));
  stub[10] = 0xEB;  // jmp +5 -> stub[17]
  stub[11] = 0x05;
  stub[12] = 0x68;  // push 0xF0
  memcpy(stub + 13, &x_stat, sizeof(x_stat));
  stub[17] = 0xE9;  // jmp resume_va
  const uint32_t rel_back = static_cast<uint32_t>(
      resume_va - reinterpret_cast<uintptr_t>(stub + 22));
  memcpy(stub + 18, &rel_back, sizeof(rel_back));
  FlushInstructionCache(GetCurrentProcess(), stub, 22);

  uint8_t jmp_to_stub[5] = { 0xE9, 0, 0, 0, 0 };
  const uint32_t rel_stub = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(stub) - (site_va + 5));
  memcpy(jmp_to_stub + 1, &rel_stub, sizeof(rel_stub));
  if (!AddPatch(site_va, jmp_to_stub, sizeof(jmp_to_stub))) {
    VirtualFree(stub, 0, MEM_RELEASE);
    return false;
  }
  g_code_stubs.push_back(stub);
  return true;
}

void ApplyExtraDialogPatches() {
  // 1. BFileWindow
  if (MatchBytes(kVaBFileDrawHead, kSigBFileDrawHead, sizeof(kSigBFileDrawHead)) &&
      MatchBytes(kVaBFileTitleSite, kSigBFileTitleSite, sizeof(kSigBFileTitleSite)) &&
      VerifyExtraImmPatchGroup(kBFileWindowPatches, _countof(kBFileWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kBFileWindowPatches, _countof(kBFileWindowPatches)) ||
        !InstallPushXYDetour(kVaBFileTitleSite, 0x0Cu, 0x000000A0u, 0x00464F38)) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 2. JinkeiWindow
  if (VerifyExtraImmPatchGroup(kJinkeiWindowPatches, _countof(kJinkeiWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kJinkeiWindowPatches, _countof(kJinkeiWindowPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 3. ItemWindow / NewItemWindow
  if (VerifyExtraImmPatchGroup(kItemWindowPatches, _countof(kItemWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kItemWindowPatches, _countof(kItemWindowPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }
  if (VerifyExtraImmPatchGroup(kNewItemWindowPatches, _countof(kNewItemWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kNewItemWindowPatches, _countof(kNewItemWindowPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 4. MissionInfoWindow
  if (MatchBytes(kVaMissionCenter, kSigMissionCenter, sizeof(kSigMissionCenter)) &&
      VerifyExtraImmPatchGroup(kMissionInfoPatches, _countof(kMissionInfoPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kMissionInfoPatches, _countof(kMissionInfoPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 5. SetSexWindow
  if (MatchBytes(kVaSetSexHead, kSigSetSexHead, sizeof(kSigSetSexHead)) &&
      MatchBytes(kVaSetSexLoop, kSigSetSexLoop, sizeof(kSigSetSexLoop)) &&
      VerifyExtraImmPatchGroup(kSetSexWindowPatches, _countof(kSetSexWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kSetSexWindowPatches, _countof(kSetSexWindowPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 6. IEMainWindow
  if (MatchBytes(kVaIEMainDrawHead, kSigIEMainDrawHead, sizeof(kSigIEMainDrawHead)) &&
      MatchBytes(kVaIEMainModeXSeq, kSigIEMainModeXSeq, sizeof(kSigIEMainModeXSeq)) &&
      MatchBytes(kVaIEMainActSite, kSigIEMainActSite, sizeof(kSigIEMainActSite)) &&
      VerifyExtraImmPatchGroup(kIEMainWindowPatches, _countof(kIEMainWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kIEMainWindowPatches, _countof(kIEMainWindowPatches)) ||
        !InstallPushXYDetour(kVaIEMainActSite, 0x0Au, 0x00000084u, 0x0049A10A)) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 7. TouMenuWindow (0x00498680 / 0x00496B70)
  if (MatchBytes(kVaTouMenuDrawHead, kSigTouMenuDrawHead, sizeof(kSigTouMenuDrawHead)) &&
      MatchBytes(kVaTouMenuOpenHead, kSigTouMenuOpenHead, sizeof(kSigTouMenuOpenHead)) &&
      MatchBytes(kVaTouMenuWHSite, kSigTouMenuWHSite, sizeof(kSigTouMenuWHSite)) &&
      MatchBytes(kVaTouMenuLoopEnd, kSigTouMenuLoopEnd, sizeof(kSigTouMenuLoopEnd)) &&
      VerifyExtraImmPatchGroup(kTouMenuWindowPatches, _countof(kTouMenuWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kTouMenuWindowPatches, _countof(kTouMenuWindowPatches)) ||
        !InstallPushU32PairDetour(kVaTouMenuWHSite, 0x0000008Cu, 0x000000F0u, 0x004986BBu) ||
        !InstallCmpEdiU32JbDetour(kVaTouMenuLoopCmp, 0x00000088u, 0x00498788u, 0x004987E1u)) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 8. IEInitWindow (0x0049ABA0 / 0x0049A1C0)
  if (MatchBytes(kVaIEInitDrawHead, kSigIEInitDrawHead, sizeof(kSigIEInitDrawHead)) &&
      MatchBytes(kVaIEInitOpenHead, kSigIEInitOpenHead, sizeof(kSigIEInitOpenHead)) &&
      MatchBytes(kVaIEInitWHSite, kSigIEInitWHSite, sizeof(kSigIEInitWHSite)) &&
      MatchBytes(kVaIEInitLoopEnd, kSigIEInitLoopEnd, sizeof(kSigIEInitLoopEnd)) &&
      VerifyExtraImmPatchGroup(kIEInitWindowPatches, _countof(kIEInitWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kIEInitWindowPatches, _countof(kIEInitWindowPatches)) ||
        !InstallPushU32PairDetour(kVaIEInitWHSite, 0x0000008Cu, 0x000000F0u, 0x0049ABDBu) ||
        !InstallCmpEdiU32JbDetour(kVaIEInitLoopCmp, 0x00000088u, 0x0049ACA8u, 0x0049AD01u)) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 9. INSelWindow (0x00499620 / 0x00499560 / 0x00499410)
  if (MatchBytes(kVaINSelCellHead, kSigINSelCellHead, sizeof(kSigINSelCellHead)) &&
      MatchBytes(kVaINSelCellSite, kSigINSelCellSite, sizeof(kSigINSelCellSite)) &&
      MatchBytes(kVaINSelDrawHead, kSigINSelDrawHead, sizeof(kSigINSelDrawHead)) &&
      MatchBytes(kVaINSelOpenHead, kSigINSelOpenHead, sizeof(kSigINSelOpenHead)) &&
      VerifyExtraImmPatchGroup(kINSelWindowPatches, _countof(kINSelWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kINSelWindowPatches, _countof(kINSelWindowPatches)) ||
        !InstallINSelCellDetour(kVaINSelCellSite, 0x0049943Cu)) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 10. NouSetWindow (0x00494E30 / 0x00497EB0)
  if (MatchBytes(kVaNouSetTypeHead, kSigNouSetTypeHead, sizeof(kSigNouSetTypeHead)) &&
      VerifyExtraImmPatchGroup(kNouSetWindowPatches, _countof(kNouSetWindowPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kNouSetWindowPatches, _countof(kNouSetWindowPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  constexpr uintptr_t kVaNouSetLblSeq = 0x00497F74u;
  constexpr uintptr_t kVaNouSetLblXSite = 0x00497F88u;
  constexpr uintptr_t kVaNouSetLblResume = 0x00497F8Du;
  const uint8_t kSigNouSetLblSeq[45] = {
    0xBD, 0x38, 0x00, 0x00, 0x00, 0x33, 0xDB, 0xEB, 0x03, 0x8D, 0x49, 0x00,
    0x8B, 0x93, 0xC0, 0xC4, 0x4C, 0x00, 0x52, 0x55, 0x68, 0xF0, 0x00, 0x00,
    0x00, 0x56, 0xE8, 0x5D, 0xA6, 0xF7, 0xFF, 0x83, 0xC3, 0x04, 0x83, 0xC4,
    0x10, 0x83, 0xC5, 0x14, 0x83, 0xFB, 0x14, 0x72, 0xDF
  };
  if (MatchBytes(kVaNouSetLblSeq, kSigNouSetLblSeq, sizeof(kSigNouSetLblSeq))) {
    InstallNouSetBonusXDetour(kVaNouSetLblXSite, kVaNouSetLblResume);
  }

  // 11. KunshuEditWin (0x00417360 / 0x00415790)
  if (MatchBytes(kVaKunshuEditBoxCtx, kSigKunshuEditBoxCtx, sizeof(kSigKunshuEditBoxCtx)) &&
      MatchBytes(kVaKunshuEditValBr, kSigKunshuEditValBr, sizeof(kSigKunshuEditValBr)) &&
      MatchBytes(kVaKunshuEditValCtx, kSigKunshuEditValCtx, sizeof(kSigKunshuEditValCtx)) &&
      VerifyExtraImmPatchGroup(kKunshuEditWinPatches, _countof(kKunshuEditWinPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kKunshuEditWinPatches, _countof(kKunshuEditWinPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }

  // 12. BushouEditWin (0x00414250 / 0x00416A30)
  if (MatchBytes(kVaBushouEditNullLoyalCtx, kSigBushouEditNullLoyalCtx,
                 sizeof(kSigBushouEditNullLoyalCtx)) &&
      MatchBytes(kVaBushouEditStatBaseCtx, kSigBushouEditStatBaseCtx,
                 sizeof(kSigBushouEditStatBaseCtx)) &&
      MatchBytes(kVaBushouEditStatBonusPre, kSigBushouEditStatBonusPre,
                 sizeof(kSigBushouEditStatBonusPre)) &&
      MatchBytes(kVaBushouEditStatBonusPost, kSigBushouEditStatBonusPost,
                 sizeof(kSigBushouEditStatBonusPost)) &&
      MatchBytes(kVaBushouEditFaceBtnCtx, kSigBushouEditFaceBtnCtx,
                 sizeof(kSigBushouEditFaceBtnCtx)) &&
      VerifyExtraImmPatchGroup(kBushouEditWinPatches, _countof(kBushouEditWinPatches))) {
    const size_t pm = g_patches.size();
    const size_t sm = g_code_stubs.size();
    if (!ApplyExtraImmPatchGroup(kBushouEditWinPatches, _countof(kBushouEditWinPatches))) {
      RollbackPatchesAndStubs(pm, sm);
    }
  }
}

void ApplyEndCondButtonPatches() {
  // Match Sam5.exe FUN_1048_5ccb for the End Condition setup dialog (FUN_0047cae0):
  //   x = (i & 1) * 0x30 + 0xD8, w = 0x30 (original Steam: (i & 1) * 0x40 + 0xB0, w = 0x40).
  constexpr uintptr_t kVaEndCondPosSeq = 0x0047CBDC;
  constexpr uintptr_t kVaEndCondArgSeq = 0x0047CC0B;
  const uint8_t kSigEndCondPos[21] = {
    0x89, 0x5C, 0x24, 0x18, 0xC1, 0xE3, 0x06, 0xC1, 0xE7, 0x05, 0x6A, 0x38,
    0x81, 0xC3, 0xB0, 0x00, 0x00, 0x00, 0x83, 0xC7, 0x2C
  };
  const uint8_t kSigEndCondArg[26] = {
    0x8B, 0x54, 0x24, 0x18, 0x8B, 0x04, 0x95, 0xAC, 0x41, 0x4C, 0x00, 0x50,
    0x8B, 0x44, 0x24, 0x18, 0x6A, 0x14, 0x6A, 0x40, 0x57, 0x53, 0x83, 0xC0,
    0x64, 0x50
  };
  if (!MatchBytes(kVaEndCondPosSeq, kSigEndCondPos, sizeof(kSigEndCondPos)) ||
      !MatchBytes(kVaEndCondArgSeq, kSigEndCondArg, sizeof(kSigEndCondArg))) {
    return;
  }
  const uint8_t kImulEbx30[3] = { 0x6B, 0xDB, 0x30 };  // imul ebx, ebx, 0x30
  const size_t pm = g_patches.size();
  const size_t sm = g_code_stubs.size();
  if (!AddPatch(0x0047CBE0, kImulEbx30, sizeof(kImulEbx30)) ||
      !AddPatchU32(0x0047CBEA, 0x000000D8u) ||
      !AddPatchU8(0x0047CC1E, 0x30u)) {
    RollbackPatchesAndStubs(pm, sm);
  }
}

void ApplyMenuDrawPatches() {
  // Match Sam5.exe FUN_1020_448b in FUN_004855e0 (menu / list / palette item text):
  //   Use &PTR_PTR_004BE0A4 (0x00411570 -> 0x00411490 -> DAT_004C17F8 built-in digits)
  //   and Draw::PutS(..., 0x7FFF) instead of Draw::Printf(&DAT_004DF700, ...).
  constexpr uintptr_t kVaMenuDrawSeq = 0x0048562Bu;
  const uint8_t kSigMenuDraw[73] = {
    0xB9, 0x00, 0xF7, 0x4D, 0x00,
    0xE8, 0xF7, 0x9A, 0x01, 0x00,
    0x8B, 0x44, 0x24, 0x18,
    0x83, 0xC0, 0xF0,
    0x99,
    0x2B, 0xC2,
    0x2B, 0xF7,
    0xD1, 0xF8,
    0xD1, 0xEE,
    0x03, 0xC5,
    0x03, 0x44, 0x24, 0x14,
    0x03, 0xF5,
    0x03, 0x74, 0x24, 0x10,
    0x53,
    0x68, 0x00, 0xF7, 0x4D, 0x00,
    0x89, 0x35, 0x80, 0xCD, 0x4C, 0x00,
    0x89, 0x35, 0xE0, 0xF6, 0x4D, 0x00,
    0xA3, 0xE4, 0xF6, 0x4D, 0x00,
    0xE8, 0x7D, 0x9D, 0x01, 0x00,
    0x83, 0xC4, 0x08,
    0x5D, 0x5F, 0x5E, 0xC3
  };
  if (!MatchBytes(kVaMenuDrawSeq, kSigMenuDraw, sizeof(kSigMenuDraw)) ||
      *reinterpret_cast<const uint32_t*>(kVaGameDrawObj) != 0x004ABDA4u) {
    return;
  }
  const uintptr_t call_next_ip = 0x0048566Du;
  const uint32_t rel_puts = static_cast<uint32_t>(
      reinterpret_cast<uintptr_t>(&Hook_MenuDrawPutS) - call_next_ip);
  const size_t pm = g_patches.size();
  const size_t sm = g_code_stubs.size();
  if (!AddPatchU32(0x0048562Cu, static_cast<uint32_t>(kVaGameDrawObj)) ||
      !AddPatchU32(0x00485653u, static_cast<uint32_t>(kVaGameDrawObj)) ||
      !AddPatchU32(0x00485669u, rel_puts)) {
    RollbackPatchesAndStubs(pm, sm);
  }
}

bool ApplyTextPatchesLocked() {
  // MessageMem alloc & chunk 0 constants (5 imm32 patches)
  uint32_t chunk0_size = 0x187E;
  uint32_t alloc_size = 0x8012;
  DetermineChunkConstants(chunk0_size, alloc_size);

  if (!AddPatchU32(kVaMemAllocImm, alloc_size) ||
      !AddPatchU32(kVaLoadChunkImm, chunk0_size) ||
      !AddPatchU32(kVaFindMsgImmCount, chunk0_size) ||
      !AddPatchU32(kVaFindMsgImmTable, chunk0_size + 2) ||
      !AddPatchU32(kVaFindMsgImmCur, chunk0_size)) {
    return false;
  }

  // Postposition hooks (get_param_sub, PrintU) & byte-by-byte message loop
  if (!g_hook_get_param_sub.install_trampoline(
          reinterpret_cast<FARPROC>(kVaGetParamSub),
          reinterpret_cast<FARPROC>(Hook_GetParamSub), 6, 2)) {
    return false;
  }
  if (!g_hook_print_u.install_trampoline(
          reinterpret_cast<FARPROC>(kVaPrintU),
          reinterpret_cast<FARPROC>(Hook_PrintU), 8, 0)) {
    return false;
  }
  if (!AddPatchU8(kVaHan2ZenJcc, 0xEB) ||
      !AddPatchU8(kVaLeadConsumeJcc, 0xEB)) {
    return false;
  }

  // Fonts, EUC-KR lead byte (_ismbblead), glyph lookup (SjisToJis, GetKanjiFont), & ankfont
  LoadFonts(g_dll_dir);

  if (!g_hook_ismbblead.install(
          reinterpret_cast<FARPROC>(kVaIsMbbLead),
          reinterpret_cast<FARPROC>(Hook_IsLead))) {
    return false;
  }
  if (!g_hook_sjis_to_jis.install_trampoline(
          reinterpret_cast<FARPROC>(kVaSjisToJis),
          reinterpret_cast<FARPROC>(Hook_SjisToJis), 7, 0)) {
    return false;
  }
  if (!g_hook_get_kanji_font.install_trampoline(
          reinterpret_cast<FARPROC>(kVaGetKanjiFont),
          reinterpret_cast<FARPROC>(Hook_GetKanjiFont), 10, 0)) {
    return false;
  }
  if (IsAnkFontLoaded() &&
      MatchBytes(kVaGetAnkFont, kSigGetAnkFont, sizeof(kSigGetAnkFont))) {
    g_hook_get_ank_font.install_trampoline(
        reinterpret_cast<FARPROC>(kVaGetAnkFont),
        reinterpret_cast<FARPROC>(Hook_GetAnkFont), 5, 0);
  }

  if (!AddPatchU32(kVaBoldFlagImm, 0)) {
    return false;
  }
  if (*reinterpret_cast<const uint32_t*>(kVaBoldFlagVar) != 0) {
    AddPatchU32(kVaBoldFlagVar, 0);
  }

  if (!g_hook_select_scenario.install(
          reinterpret_cast<FARPROC>(kVaSelectScenario),
          reinterpret_cast<FARPROC>(Hook_SelectScenario))) {
    return false;
  }

  // UI strings, dialog layouts, MojiWindow, wheel scroll, & battle outcome
  ApplyUiStringPatches();
  ApplyDialogSizePatches();
  ApplyExtraDialogPatches();
  ApplyEndCondButtonPatches();
  ApplyMenuDrawPatches();
  ApplyMojiPatches();
  ApplyWheelPatches();
  if (MatchBytes(kVaBattleOutcome, kSigBattleOutcome, sizeof(kSigBattleOutcome))) {
    g_hook_battle_outcome.install(
        reinterpret_cast<FARPROC>(kVaBattleOutcome),
        reinterpret_cast<FARPROC>(Hook_BattleOutcome));
  }

  // Message dispatch & Format hooks (C-formatted Korean postpositions)
  if (!g_hook_do_msg_disp.install_trampoline(
          reinterpret_cast<FARPROC>(kVaDoMessageDisp),
          reinterpret_cast<FARPROC>(Hook_DoMessageDispatch), 6, 0)) {
    return false;
  }
  if (!g_hook_format_str.install_trampoline(
          reinterpret_cast<FARPROC>(kVaFormatStr),
          reinterpret_cast<FARPROC>(Hook_Format), 6, 0)) {
    return false;
  }

  return true;
}

void CleanupAllLocked() {
  UndoWheelPatches();
  UndoMojiPatches();
  g_hook_speech_win.release();
  g_hook_format_str.release();
  g_hook_do_msg_disp.release();
  g_hook_battle_outcome.release();
  g_hook_select_scenario.release();
  g_hook_get_ank_font.release();
  g_hook_get_kanji_font.release();
  g_hook_sjis_to_jis.release();
  g_hook_ismbblead.release();
  g_hook_print_u.release();
  g_hook_get_param_sub.release();

  while (!g_patches.empty()) {
    g_patches.back().undo();
    g_patches.pop_back();
  }
  for (void* stub : g_code_stubs) {
    VirtualFree(stub, 0, MEM_RELEASE);
  }
  g_code_stubs.clear();
  UnloadFonts();
}

std::wstring GetDllDirectory(HMODULE dll_module) {
  wchar_t mod_path[MAX_PATH] = { 0 };
  GetModuleFileNameW(dll_module, mod_path, _countof(mod_path));
  std::wstring dir(mod_path);
  const size_t slash = dir.find_last_of(L"\\/");
  if (slash != std::wstring::npos) {
    dir.resize(slash + 1);
  } else {
    dir.clear();
  }
  return dir;
}

}  // namespace

void InitPatches(HMODULE dll_module) {
  std::lock_guard<std::mutex> lock(g_patch_mutex);
  g_dll_dir = GetDllDirectory(dll_module);
  g_has_bind = false;
  if (!CheckExeImage(g_has_bind)) {
    g_state.store(static_cast<int>(ApplyState::kFailed));
    return;
  }

  // .data is unencrypted even in packed SteamStub San5WPK.exe.
  ApplyDataPatches();

  if (VerifyCoreTextSignatures()) {
    if (ApplyTextPatchesLocked()) {
      g_state.store(static_cast<int>(ApplyState::kApplied));
    } else {
      CleanupAllLocked();
      g_state.store(static_cast<int>(ApplyState::kFailed));
    }
  } else if (g_has_bind) {
    g_state.store(static_cast<int>(ApplyState::kPendingUnpack));
  } else {
    CleanupAllLocked();
    g_state.store(static_cast<int>(ApplyState::kFailed));
  }
}

void EnsureTextApplied() {
  if (g_state.load(std::memory_order_acquire) != static_cast<int>(ApplyState::kPendingUnpack)) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_patch_mutex);
  if (g_state.load(std::memory_order_relaxed) != static_cast<int>(ApplyState::kPendingUnpack)) {
    return;
  }

  if (g_has_bind && !MatchBytes(kVaOep, kSigOep, sizeof(kSigOep))) {
    // SteamStub .bind has not decrypted .text yet.
    return;
  }

  if (!VerifyCoreTextSignatures()) {
    CleanupAllLocked();
    g_state.store(static_cast<int>(ApplyState::kFailed), std::memory_order_release);
    return;
  }

  if (ApplyTextPatchesLocked()) {
    g_state.store(static_cast<int>(ApplyState::kApplied), std::memory_order_release);
  } else {
    CleanupAllLocked();
    g_state.store(static_cast<int>(ApplyState::kFailed), std::memory_order_release);
  }
}

void UndoPatches() {
  std::lock_guard<std::mutex> lock(g_patch_mutex);
  CleanupAllLocked();
  g_dll_dir.clear();
  g_state.store(static_cast<int>(ApplyState::kNotInit));
}

}  // namespace kr
