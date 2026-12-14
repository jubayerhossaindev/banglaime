#pragma once

#include "CompositionState.h"
#include <string_view>

namespace suborno::engine {

class CompositionProcessor {
 public:
  CompositionState ProcessText(std::string_view text, CompositionState state) const;
};

}  // namespace suborno::engine