// Copyright 2026 jeonghun

#include "kr_moji_logic.h"

namespace kr {
namespace moji {

void Composer::Reset(int slots, const uint16_t* initial) {
  len_ = (slots == 6) ? 6 : 4;
  for (int i = 0; i < kMaxSlots; ++i) {
    name_[i] = disp_[i] = (initial && i < len_) ? initial[i] : 0;
  }
  tab_ = kTabJamo;
  has_jong_ = 0;
  last_slot_ = 0;
  state_ = kIdle;
  dbl_jong_ = 0;
  is_vowel_ = 0;
  mark_mode_ = 0;
  cur_code_ = 0;
  prev_code_ = 0;
  last_cons_ = 0;
  row_ = 0;
  col_ = 0;
  // Sam5 DrawWindow(1050:a3d2): 마지막 비어있지 않은 슬롯 다음, 전부 차 있으면 마지막 칸
  cur_ = len_;
  while (name_[cur_ - 1] == 0) {
    if (--cur_ == 0) break;
  }
  if (cur_ == len_) --cur_;
}

void Composer::DspName() {
  if (cur_code_ != 0 && cur_ != len_) {
    disp_[cur_] = cur_code_;
    if (len_ - cur_ == 1) last_slot_ = 1;
  }
}

void Composer::PlusConsnt() {
  cur_code_ = t_.cho[col_];
  DspName();
  last_cons_ = col_;
  state_ = kCho;
  has_jong_ = 0;
  dbl_jong_ = 0;
  if (cur_ == len_ - 1) name_[cur_] = 0;
}

void Composer::ConsntPlusVowel() {
  const int i = last_cons_ * 21 + col_;
  cur_code_ = t_.cv[i];
  DspName();
  name_[cur_] = cur_code_;
  prev_code_ = cur_code_;
  row_ = t_.cv_row[i];
  state_ = kCv;
}

void Composer::PlusPattim() {
  cur_code_ = t_.cvc[row_ * 19 + col_];
  DspName();
  name_[cur_] = cur_code_;
  has_jong_ = 1;
  last_cons_ = col_;
  row_ = t_.cvc_row2[row_ * 19 + col_];
  AdvanceCursor();
  state_ = kIdle;
}

void Composer::PattimPlusConsnt() {
  AdvanceCursor();
  state_ = kCho;
  cur_code_ = t_.cho[col_];
  DspName();
  last_cons_ = col_;
  if (len_ - cur_ == 1) name_[cur_] = 0;
}

void Composer::PattimPlusVowel() {
  if (last_slot_ == 0 && cur_ != 0) {
    --cur_;
    cur_code_ = prev_code_;
    DspName();
    name_[cur_] = cur_code_;
    ++cur_;
  }
  const int i = last_cons_ * 21 + col_;
  cur_code_ = t_.cv[i];
  DspName();
  name_[cur_] = cur_code_;
  prev_code_ = cur_code_;
  row_ = t_.cv_row[i];
  state_ = kCv;
  has_jong_ = 0;
  dbl_jong_ = 0;
}

void Composer::PattimPlusWPattim() {
  if (last_slot_ == 0) --cur_;
  prev_code_ = cur_code_;
  cur_code_ = t_.cvcc[row_ * 19 + col_];
  DspName();
  name_[cur_] = cur_code_;
  last_cons_ = col_;
  dbl_jong_ = 1;
  if (cur_ < len_ - 1) ++cur_;
  state_ = kIdle;
}

void Composer::PlusMark() {
  if (tab_ == kTabAlnum) {
    cur_code_ = t_.alnum[col_];
  } else if (tab_ == kTabSymbol) {
    cur_code_ = t_.sym[col_];
  }
  DspName();
  name_[cur_] = cur_code_;
  AdvanceCursor();
  state_ = kIdle;
}

void Composer::GetKSCode() {
  switch (state_) {
    case kIdle:
      if (mark_mode_ == 0) {
        if (is_vowel_ == 0) {
          if (has_jong_ == 0 || dbl_jong_ != 0 || t_.cvcc[row_ * 19 + col_] == 0) {
            PlusConsnt();
          } else {
            PattimPlusWPattim();
          }
        } else if (has_jong_ != 0 && t_.cv[last_cons_ * 21 + col_] != 0) {
          PattimPlusVowel();
        }
      } else {
        PlusMark();
      }
      break;
    case kCho:
      if (mark_mode_ == 0) {
        if (is_vowel_ != 0 && t_.cv[last_cons_ * 21 + col_] != 0) {
          ConsntPlusVowel();
        }
      } else {
        PlusMark();
      }
      break;
    case kCv:
      if (is_vowel_ == 0) {
        if (mark_mode_ == 0) {
          if (t_.cvc[row_ * 19 + col_] == 0) {
            PattimPlusConsnt();
          } else {
            PlusPattim();
          }
        } else {
          AdvanceCursor();
          PlusMark();
        }
      }
      break;
    default:
      break;
  }
}

void Composer::Click(int cell) {
  if (cell < 0 || cell > 39) return;
  col_ = cell;
  if (tab_ == kTabJamo) {
    if (cell < 19) {
      is_vowel_ = 0;
    } else {
      is_vowel_ = 1;
      col_ = cell - 19;
    }
    mark_mode_ = 0;
  } else {
    is_vowel_ = 0;
    mark_mode_ = 1;
    has_jong_ = 0;
    dbl_jong_ = 0;
  }
  GetKSCode();
}

void Composer::Backspace() {
  if (state_ == kIdle && cur_ != 0) --cur_;
  if (len_ - cur_ == 2 && name_[len_ - 1] != 0) {
    disp_[len_ - 1] = 0;
    name_[len_ - 1] = 0;
    ++cur_;
  } else {
    disp_[cur_] = 0;
    name_[cur_] = 0;
  }
  state_ = kIdle;
  last_slot_ = 0;
  has_jong_ = 0;
  dbl_jong_ = 0;
}

}  // namespace moji
}  // namespace kr
