#include "cells.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

// Tensão de repouso esperada por célula, no meio do caminho entre as químicas de
// 4,20 V e as de alta tensão (até 4,50 V). Serve só para separar 3S de 4S etc.;
// não é usada para estimar carga.
double expectedCellVolts(double soc) {
    struct Point { double soc, volts; };
    static constexpr Point curve[] = {
        {0.00, 3.15}, {0.10, 3.56}, {0.25, 3.69}, {0.50, 3.80}, {0.75, 4.04}, {1.00, 4.33}};
    soc = std::clamp(soc, 0.0, 1.0);
    for (size_t i = 1; i < std::size(curve); ++i) {
        if (soc <= curve[i].soc) {
            const auto& a = curve[i - 1];
            const auto& b = curve[i];
            return a.volts + (b.volts - a.volts) * (soc - a.soc) / (b.soc - a.soc);
        }
    }
    return curve[std::size(curve) - 1].volts;
}

bool onLattice(uint32_t mwh, int nominalMv) {
    const uint64_t mah = (uint64_t{mwh} * 1000 + nominalMv / 2) / nominalMv;
    return (mah * nominalMv + 500) / 1000 == mwh;
}

}  // namespace

std::optional<int> inferNominalMv(std::span<const uint32_t> capacitiesMwh, int packMv) {
    if (packMv <= 0) return std::nullopt;
    // Submúltiplos do passo real também servem ao reticulado; limitar a busca à
    // vizinhança da tensão medida (de quase vazia a cheia) os descarta.
    const int lo = packMv * 78 / 100;
    const int hi = packMv * 125 / 100;
    int first = 0, last = 0;
    for (int mv = lo; mv <= hi; ++mv) {
        // Firmware em mWh costuma andar de 10 em 10, o que imitaria um pack de 10,000 V;
        // nenhuma contagem de células de lítio tem essa tensão nominal.
        if (!seriesFromNominal(mv)) continue;
        if (!std::ranges::all_of(capacitiesMwh, [mv](uint32_t c) { return onLattice(c, mv); })) continue;
        if (!first) first = mv;
        last = mv;
    }
    // Mais de um agrupamento de soluções significa evidência insuficiente.
    if (!first || last - first > 10) return std::nullopt;
    return (first + last) / 2;
}

int seriesFromNominal(int nominalMv) {
    for (int n = 1; n <= kMaxSeries; ++n) {
        const double cell = nominalMv / 1000.0 / n;
        if (cell >= 3.55 && cell <= 3.95) return n;
    }
    return 0;
}

int seriesFromVoltage(int packMv, double soc) {
    const double expected = expectedCellVolts(soc);
    int best = 0;
    double bestError = 0.45;  // acima disso nenhuma contagem é plausível
    for (int n = 1; n <= kMaxSeries; ++n) {
        const double error = std::abs(packMv / 1000.0 / n - expected);
        if (error < bestError) {
            bestError = error;
            best = n;
        }
    }
    return best;
}

void CellInference::addCapacity(uint32_t mwh) {
    if (nominalMv_ || mwh == 0 || capacities_.size() >= kMaxCapacities) return;
    if (!capacities_.insert(mwh).second || capacities_.size() < kMinCapacities) return;
    const std::vector<uint32_t> all(capacities_.begin(), capacities_.end());
    nominalMv_ = inferNominalMv(all, lastPackMv_);
}

void CellInference::addVoltage(int packMv, double soc) {
    lastPackMv_ = packMv;
    if (const int n = seriesFromVoltage(packMv, soc)) ++votes_[n];
}

CellEstimate CellInference::estimate() const {
    const auto top = std::ranges::max_element(votes_);
    const int byVoltage = *top ? static_cast<int>(top - votes_.begin()) : 0;
    const int byNominal = nominalMv_ ? seriesFromNominal(*nominalMv_) : 0;

    if (byVoltage && byVoltage == byNominal) return {byVoltage, Confidence::High, nominalMv_};
    if (byVoltage && !byNominal) return {byVoltage, Confidence::Medium, nominalMv_};
    // Na discordância vale a nominal, desde que dê uma tensão de célula possível: a curva é
    // de repouso, e uma bateria vazia sendo carregada parece ter uma célula a mais.
    const double cell = byNominal ? lastPackMv_ / 1000.0 / byNominal : 0;
    if (byVoltage && !(cell > 2.5 && cell < 4.6)) return {byVoltage, Confidence::Low, nominalMv_};
    if (byNominal) return {byNominal, Confidence::Low, nominalMv_};
    return {};
}
