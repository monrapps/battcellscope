#include "history.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kAverageTauMs = 3 * 60 * 1000;
constexpr double kMinFlowMw = 100;  // abaixo disso a estimativa de tempo não significa nada

int sign(double v) { return (v > 0) - (v < 0); }
}  // namespace

void History::add(const Sample& s) {
    if (samples_.empty()) {
        averageMw_ = s.rateMw;
        minPackMv_ = maxPackMv_ = s.packMv;
        sourceSinceMs_ = s.tickMs;
    } else {
        const Sample& prev = samples_.back();
        const uint64_t dt = s.tickMs - prev.tickMs;
        // Inversão do fluxo ou suspensão invalidam a média anterior.
        if (dt > kGapMs || sign(s.rateMw) != sign(averageMw_)) {
            averageMw_ = s.rateMw;
        } else {
            averageMw_ += (s.rateMw - averageMw_) * (1 - std::exp(-static_cast<double>(dt) / kAverageTauMs));
        }
        minPackMv_ = std::min(minPackMv_, s.packMv);
        maxPackMv_ = std::max(maxPackMv_, s.packMv);
        if (s.acOnline != prev.acOnline) {
            sourceSinceMs_ = s.tickMs;
            sourceStartKnown_ = true;
        }
    }
    samples_.push_back(s);
    while (s.tickMs - samples_.front().tickMs > kWindowMs) samples_.pop_front();
}

std::optional<uint64_t> History::secondsToEmpty(uint32_t capacityMwh) const {
    if (averageMw_ > -kMinFlowMw) return std::nullopt;
    return static_cast<uint64_t>(capacityMwh / -averageMw_ * 3600);
}

std::optional<uint64_t> History::secondsToFull(uint32_t capacityMwh, uint32_t fullMwh) const {
    if (averageMw_ < kMinFlowMw || capacityMwh >= fullMwh) return std::nullopt;
    return static_cast<uint64_t>((fullMwh - capacityMwh) / averageMw_ * 3600);
}

uint64_t History::sourceMs() const {
    return samples_.empty() ? 0 : samples_.back().tickMs - sourceSinceMs_;
}
