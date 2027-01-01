// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace ncg {
class ButtonEdgeLatch {
    bool released_=false;
    std::uint64_t controller_=0;
public:
    void reset() noexcept { released_=false; controller_=0; }
    // A new controller, invalid data, closed gate, or reset always requires
    // an observed release before another press can trigger.
    bool update(bool pressed, bool valid, std::uint64_t controller) noexcept {
        if (!valid || controller==0) { reset(); return false; }
        if (controller_!=controller) { reset(); controller_=controller; }
        if (!pressed) { released_=true; return false; }
        if (!released_) return false;
        released_=false; return true;
    }
};
}
