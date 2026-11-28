// This file was generated with the help of Claude Code.
//
// HLS port: assignment 1's LatencyLog reads the wall clock and stores records
// in a std::vector, neither of which hardware can do. This keeps its
// interface and does nothing.
#pragma once

#include <cstdint>

namespace sim {
enum class DeliveryKind : std::uint8_t { MarketData, ExecutionReport, Timer };
}

namespace app {

class LatencyLog {
public:
    void Record(sim::DeliveryKind, std::uint64_t) {}
};

}  // namespace app
