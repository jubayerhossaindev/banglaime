#pragma once

#include <string_view>
#include <vector>
#include <string>

namespace suborno::engine::unicode {
std::vector<std::string> ProcessGraphemes(std::string_view input);
}