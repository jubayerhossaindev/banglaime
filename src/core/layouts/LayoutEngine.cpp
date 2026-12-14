#include "LayoutEngine.h"

namespace suborno::engine {
std::string LayoutEngine::Convert(std::string_view input) const {
  ImeEngine ime;
  ime.SwitchToLayout(layout_);
  return ime.ConvertString(input);
}
} // namespace suborno::engine