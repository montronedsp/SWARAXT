// Copyright 2009 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
// Host adaptation for Swara XT by MontroneDSP; based on Shruthi commit 56bfe78.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//
// -----------------------------------------------------------------------------
//
// Patch data.

#include "shruthi/patch.h"

#include <string.h>

namespace shruthi {

void Patch::PrepareForWrite() {
  version_ = '%';
  filter_topology_ = static_cast<uint8_t>((filter_1_mode_ << 4) | filter_2_mode_);
  for (int i = 0; i < 2; ++i) {
    const auto& op = ops_[i];
    // Bits 6 and 7 of the first byte extend the operand and opcode. The
    // second byte holds the low five operand bits and three opcode bits.
    uint8_t first = op.operands[0];
    if (op.op & 0x08) first |= 0x80;
    if (op.operands[1] & 0x20) first |= 0x40;
    op_data_[2 * i] = first;
    op_data_[2 * i + 1] = static_cast<uint8_t>(((op.operands[1] & 0x1f) << 3) | (op.op & 0x07));
  }
}

uint8_t Patch::CheckBuffer(uint8_t* buffer) {
  for (uint8_t i = 8; i < 24; ++i) {
    if (buffer[i] >= 128) {
      memset(name, '-', 8);
      return 0;
    }
  }
  if (buffer[91] != '!' && buffer[91] != '%') {
    memset(name, '-', 8);
    return 0;
  }
  return 1;
}

void Patch::Update() {
  // Horrible hack to set the HPF to 0 on patches saved with previous
  // versions of the firmware.
  if (op_data_[2] == 'n' && op_data_[3] == 'g') {
    memset(saved_data() + 84, 0, 8);
  }
  ops_[0].operands[0] = op_data_[0] & 0x3f;
  ops_[0].operands[1] = op_data_[1] >> 3;
  ops_[0].op = op_data_[1] & 0x7;
  if (op_data_[0] & 0x80) {
    ops_[0].op |= 0x8;
  }
  if (op_data_[0] & 0x40) {
    ops_[0].operands[1] |= 0x20;
  }

  ops_[1].operands[0] = op_data_[2] & 0x3f;
  ops_[1].operands[1] = op_data_[3] >> 3;
  ops_[1].op = op_data_[3] & 0x7;
  if (op_data_[2] & 0x80) {
    ops_[1].op |= 0x8;
  }
  if (op_data_[2] & 0x40) {
    ops_[1].operands[1] |= 0x20;
  }

  filter_2_mode_ = filter_topology_ & 0xf;
  filter_1_mode_ = filter_topology_ >> 4;
}

}  // shruthi
