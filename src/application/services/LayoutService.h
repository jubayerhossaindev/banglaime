#pragma once

#include "../../core/common/Types.h"
#include <string>

namespace suborno::app {
class LayoutService {
public:
  void SetLayout(engine::LayoutId layout) noexcept {
    layout_ = layout;
  }
  engine::LayoutId GetLayout() const noexcept {
    return layout_;
  }
  void SetTypingStyle(engine::TypingStyle style) noexcept {
    style_ = style;
  }
  engine::TypingStyle GetTypingStyle() const noexcept {
    return style_;
  }

private:
  engine::LayoutId layout_ = engine::LayoutId::AvroPhonetic;
  engine::TypingStyle style_ = engine::TypingStyle::Normal;
};
} // namespace suborno::app
