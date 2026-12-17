// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Common/CommonTypes.h"
#include "Common/MathUtil.h"

class AbstractTexture;

namespace VideoCommon
{
class FrameGenerator
{
public:
  virtual ~FrameGenerator() = default;

  // Generates up to `count` intermediate frames at normalized `timestamps` in (0, 1).
  // Always updates temporal optical-flow history (stage 0 prepass).
  // Returns the number of generated frames ready for presentation (0 during warmup or when
  // count == 0).
  virtual u32 Generate(const AbstractTexture* frame, const MathUtil::Rectangle<int>& rect,
                       const float* timestamps, u32 count) = 0;

  virtual const AbstractTexture* GetGeneratedFrame(u32 index) const = 0;
  virtual u32 GetGeneratedFrameCount() const = 0;
  virtual bool Failed() const { return false; }

  virtual DT GetDisplayInterval() const = 0;

  virtual void Reset() = 0;
};
}  // namespace VideoCommon
