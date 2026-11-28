// This file was generated with the help of Claude Code.

#include "software/cold_path.h"

namespace software {

// As handed out, the hardware computes the credit and checks the loss limit
// itself, and ignores what this returns. Assignment 1's OnTimer (sampling the
// mid, updating volatility, computing the credit, and checking the loss
// limit) is the starting point if you move the cold path here.
Control ColdPath::OnTimer(const Status& latest) {
    (void)latest;
    return Control{};
}

}  // namespace software
