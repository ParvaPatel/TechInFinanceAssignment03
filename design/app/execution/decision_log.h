// This file was generated with the help of Claude Code.
//
// HLS port: assignment 1's DecisionLog writes a text file, which hardware
// can't do. This keeps its interface and does nothing.
#pragma once

#include "sim/messages/types.h"

namespace app {

class DecisionLog {
public:
    void Record(sim::Timestamp, const char*, sim::Side, sim::Price, unsigned, sim::Token) {}
    void Note(sim::Timestamp, const char*) {}
};

}  // namespace app
