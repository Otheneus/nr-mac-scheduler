#pragma once
#include <cstdint>
#include <string>

#include "nrsim/config.hpp"
#include "nrsim/kpi.hpp"

namespace nrsim {

// Run one cell for cfg.n_slots() slots. Cells only couple through (full-load) average
// interference, so they are independent and can run on separate threads.
SimResult run_cell(const Config& cfg, int cell, const std::string& scheduler, uint64_t seed);

// Run all cells (one thread per cell unless cfg.threads says otherwise) and merge.
// Results are deterministic for a given (cfg, scheduler, seed); only timings vary.
SimResult run_simulation(const Config& cfg, const std::string& scheduler, uint64_t seed);

}  // namespace nrsim
