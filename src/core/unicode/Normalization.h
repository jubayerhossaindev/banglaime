#pragma once

#include <string>
#include <string_view>

namespace suborno::engine::unicode {
std::string Normalize(std::string_view input);
}