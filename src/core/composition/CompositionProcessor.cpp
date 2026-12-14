#include "CompositionProcessor.h"

namespace suborno::engine {

CompositionState CompositionProcessor::ProcessText(std::string_view text,
                                                    CompositionState state) const {
  state.composedUtf8.assign(text.begin(), text.end());
  state.handled = true;
  state.composing = !text.empty();
  return state;
}

}  // namespace suborno::engine