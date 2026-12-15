#pragma once

#include <string>
#include <string_view>

namespace suborno::engine {
std::string Utf8ToAsciiPassthrough(std::string_view input);
}