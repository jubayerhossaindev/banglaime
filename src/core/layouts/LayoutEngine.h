#pragma once

#include "FixedLayouts.h"
#include "ImeEngine.h"

namespace suborno::engine {

class LayoutEngine {
public:
  void SetLayout(LayoutId layout) noexcept {
    layout_ = layout;
  }
  LayoutId CurrentLayout() const noexcept {
    return layout_;
  }
  std::string Convert(std::string_view input) const;

private:
  LayoutId layout_ = LayoutId::AvroPhonetic;
};

} // namespace suborno::engine