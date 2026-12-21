// Copyright 2026 jeonghun
// Win3.1 Sam5.exe MojiWindow(1050:*) 한글 조합 상태기계 (Windows/Steam 비의존)

#ifndef SAN5PK_KR_WINMM_KR_MOJI_LOGIC_H_
#define SAN5PK_KR_WINMM_KR_MOJI_LOGIC_H_

#include <cstdint>

namespace kr {
namespace moji {

// Sam5.exe NE 세그먼트 17(1080) 테이블에 대응한다. 모든 코드는 KS X 1001 2바이트 값(hi<<8|lo), 0 = 없음.
struct Tables {
  const uint16_t* cho;       // [19]        초성 호환 자모 (Sam5 DS17:0x4590)
  const uint16_t* alnum;     // [40]        탭1 영문/숫자 (0x45B6)
  const uint16_t* sym;       // [40]        탭2 기호      (0x4606)
  const uint16_t* cv;        // [19*21]     CV 음절       (0x4656)
  const uint16_t* cv_row;    // [19*21]     CV -> 행 번호 (0x4974), 0..349 (349 = 빈 행)
  const uint16_t* cvc;       // [350*19]    CVC 음절      (0x4C92)
  const uint16_t* cvc_row2;  // [349*19]    CVC 2차 행    (0x8086), 0..84
  const uint16_t* cvcc;      // [85*19]     겹받침 음절   (0xB454)
};

enum Tab { kTabJamo = 0, kTabAlnum = 1, kTabSymbol = 2 };
enum State { kIdle = 1, kCho = 2, kCv = 3 };

class Composer {
 public:
  static constexpr int kMaxSlots = 6;
  explicit Composer(const Tables& t) : t_(t) { Reset(4, nullptr); }

  // Open 직후 상태. initial: 기존 이름 슬롯 값(slots개, nullptr 허용).
  void Reset(int slots, const uint16_t* initial);
  void SetTab(int tab) {
    if (tab >= kTabJamo && tab <= kTabSymbol) {
      tab_ = tab;
    }
  }
  void Click(int cell);  // 팔레트 셀 0..39
  void Backspace();

  int slots() const { return len_; }
  int cursor() const { return cur_; }
  int tab() const { return tab_; }
  uint16_t name(int i) const { return (i >= 0 && i < kMaxSlots) ? name_[i] : 0; }
  uint16_t disp(int i) const { return (i >= 0 && i < kMaxSlots) ? disp_[i] : 0; }

 private:
  void DspName();            // 1050:a1d5
  void AdvanceCursor() { if (cur_ < len_ - 1) ++cur_; }
  void PlusConsnt();         // 1050:ac95
  void ConsntPlusVowel();    // 1050:ad05
  void PlusPattim();         // 1050:ad7c
  void PattimPlusConsnt();   // 1050:ae17
  void PattimPlusVowel();    // 1050:ab3d
  void PattimPlusWPattim();  // 1050:ac05
  void PlusMark();           // 1050:ae93
  void GetKSCode();          // 1050:af34

  Tables t_;
  uint16_t name_[kMaxSlots] = {};
  uint16_t disp_[kMaxSlots] = {};
  int len_ = 4;
  int cur_ = 0;
  int tab_ = kTabJamo;
  int col_ = 0;             // +0x4E
  int is_vowel_ = 0;        // +0x118
  int mark_mode_ = 0;       // +0x122
  int has_jong_ = 0;        // +0x11A
  int last_slot_ = 0;       // +0x11C
  int state_ = kIdle;       // +0x11E
  int dbl_jong_ = 0;        // +0x124
  uint16_t cur_code_ = 0;   // +0x126
  uint16_t prev_code_ = 0;  // +0x12A
  int last_cons_ = 0;       // +0x128
  int row_ = 0;             // +0x12C
};

}  // namespace moji
}  // namespace kr

#endif  // SAN5PK_KR_WINMM_KR_MOJI_LOGIC_H_
