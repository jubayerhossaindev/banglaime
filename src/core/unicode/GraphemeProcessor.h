#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace suborno::engine::unicode {
std::vector<std::string> ProcessGraphemes(std::string_view input);
}