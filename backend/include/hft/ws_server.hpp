#pragma once

#include <cstdint>
#include <filesystem>

namespace hft {

int serve_ws(std::uint16_t port, std::filesystem::path configured_input);

} // namespace hft
