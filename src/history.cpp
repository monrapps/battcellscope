#include "history.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kAverageTauMs = 3 * 60 * 1000;
constexpr double kMinFlowMw = 100;  // abaixo disso a estimativa de tempo não significa nada

int sign(double v) { return (v > 0) - (v < 0); }
}  // namespace

void History::add(const Sample& s) {
    const bool first = samples_.empty();
    const uint64_t dt = first ? 0 : s.tickMs - samples_.back().tickMs;
    const bool gap = dt > kGapMs;

    if (first) {
        minPackMv_ = maxPackMv_ = s.packMv;
        sourceSinceMs_ = s.tickMs;
    } else {
        minPackMv_ = std::min(minPackMv_, s.packMv);
        maxPackMv_ = std::max(maxPackMv_, s.packMv);
        if (s.acOnline != samples_.back().acOnline) {
            sourceSinceMs_ = s.tickMs;
            sourceStartKnown_ = !gap;
        }
    }

    if (!s.rateMw) {
        averageMw_.reset();
    } else if (!averageMw_ || gap || sign(*s.rateMw) != sign(*averageMw_)) {
        // Inversão do fluxo ou suspensão invalidam a média anterior.
        averageMw_ = *s.rateMw;
        averageSinceMs_ = s.tickMs;
    } else if (dt) {
        // Média simples até completar a constante de tempo; senão a primeira leitura,
        // que é instantânea, dominaria a estimativa por minutos.
        const double exponential = 1 - std::exp(-static_cast<double>(dt) / kAverageTauMs);
        const double simple = static_cast<double>(dt) / static_cast<double>(s.tickMs - averageSinceMs_);
        *averageMw_ += (*s.rateMw - *averageMw_) * std::max(exponential, simple);
    }

    samples_.push_back(s);
    while (s.tickMs - samples_.front().tickMs > kWindowMs) samples_.pop_front();
}

std::optional<uint64_t> History::secondsToEmpty(uint32_t capacityMwh) const {
    if (!averageMw_ || *averageMw_ > -kMinFlowMw) return std::nullopt;
    return static_cast<uint64_t>(capacityMwh / -*averageMw_ * 3600);
}

std::optional<uint64_t> History::secondsToFull(uint32_t capacityMwh, uint32_t fullMwh) const {
    if (!averageMw_ || *averageMw_ < kMinFlowMw || capacityMwh >= fullMwh) return std::nullopt;
    return static_cast<uint64_t>((fullMwh - capacityMwh) / *averageMw_ * 3600);
}

uint64_t History::sourceMs() const {
    return samples_.empty() ? 0 : samples_.back().tickMs - sourceSinceMs_;
}
