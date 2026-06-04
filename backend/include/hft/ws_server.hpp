#pragma once

#include "hft/replay.hpp"

#include <cstdint>

namespace hft {

int serve_ws(std::uint16_t port, ReplayResult result);

} // namespace hft
