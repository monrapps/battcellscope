#include "metrics.h"

#include <algorithm>
#include <cmath>
#include <format>

std::string iconText(Metric metric, const MetricValues& v) {
    switch (metric) {
        case Metric::CellVoltage:
            return v.cellVolts ? std::format("{:.2f}", *v.cellVolts) : "-.--";
        case Metric::Charge:
            return v.charge ? std::format("{:.0f}", std::clamp(*v.charge, 0.0, 1.0) * 100) : "--";
        case Metric::TimeLeft: {
            if (!v.seconds) return "-:--";
            const uint64_t minutes = (*v.seconds + 30) / 60;
            if (minutes < 10 * 60) return std::format("{}:{:02}", minutes / 60, minutes % 60);
            return std::format("{}h", std::min<uint64_t>(minutes / 60, 99));
        }
        case Metric::Power: {
            if (!v.watts) return "-.-";
            const double watts = std::abs(*v.watts);
            return watts < 99.95 ? std::format("{:.1f}", watts) : std::format("{:.0f}", std::min(watts, 999.0));
        }
    }
    return "--";
}

uint32_t validMetrics(uint32_t mask) {
    mask &= (1u << kMetricCount) - 1;
    return mask ? mask : 1u << static_cast<int>(Metric::CellVoltage);
}
