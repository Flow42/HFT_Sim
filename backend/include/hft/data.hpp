#pragma once

#include "hft/types.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace hft {

[[nodiscard]] std::vector<MarketEvent> load_events(const std::filesystem::path &path);
void write_events_csv(const std::filesystem::path &path, const std::vector<MarketEvent> &events);
void write_fills_csv(const std::filesystem::path &path, const std::vector<Fill> &fills);
void write_metrics_json(const std::filesystem::path &path, std::string_view json);
[[nodiscard]] std::vector<MarketEvent> synthetic_events(std::size_t cycles = 400);

} // namespace hft
