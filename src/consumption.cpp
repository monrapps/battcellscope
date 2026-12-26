#include "consumption.h"

#include <algorithm>
#include <cmath>

#include "history.h"

namespace {

constexpr double kAverageTauMs = 60 * 1000;
constexpr wchar_t kEnded[] = L"já encerrados e interrupções";

}  // namespace

void Consumption::remember(EnergyReading& r) {
    lastProcesses_.clear();
    for (const ProcessUsage& p : r.processes) lastProcesses_[p.pid] = {p.created, p.cycles, p.gpuTime};
    r.processes.clear();
    // Depois de uma pausa a média é a da pausa inteira; a próxima leitura a substitui.
    if (r.tickMs - last_.tickMs > History::kGapMs) sinceMs_ = r.tickMs;
    last_ = std::move(r);
}

void Consumption::restart(EnergyReading& r) {
    apps_.clear();
    programsMw_ = chipMw_ = 0;
    dischargeMw_.reset();
    sinceMs_ = r.tickMs;
    started_ = true;
    ready_ = false;
    remember(r);
}

void Consumption::add(EnergyReading r) {
    // Trocar de fonte começa um período novo; o intervalo que contém a troca é descartado.
    if (!started_ || r.acOnline != last_.acOnline) return restart(r);
    if (r.tickMs <= last_.tickMs) return;

    const double package = r.packageMwh - last_.packageMwh, cores = r.coresMwh - last_.coresMwh;
    const double gpu = r.gpuMwh - last_.gpuMwh, dram = r.dramMwh - last_.dramMwh;
    // Os contadores do processador podem recomeçar, por exemplo depois de hibernar.
    if (package < 0 || cores < 0 || gpu < 0 || dram < 0 || r.capacityCycles < last_.capacityCycles ||
        r.idleCycles < last_.idleCycles) return remember(r);

    std::unordered_map<std::wstring, std::pair<double, double>> used;  // ciclos e tempo de GPU
    double cycles = 0, gpuTime = 0;
    const bool gpuKnown = r.gpuKnown && last_.gpuKnown;
    for (const ProcessUsage& p : r.processes) {
        const auto before = lastProcesses_.find(p.pid);
        const bool same = before != lastProcesses_.end() && before->second.created == p.created;
        const uint64_t cycles0 = same ? before->second.cycles : 0;
        const int64_t gpu0 = same ? before->second.gpuTime.value_or(0) : 0;
        const double dc = p.cycles > cycles0 ? static_cast<double>(p.cycles - cycles0) : 0;
        const double dg = gpuKnown && p.gpuTime && *p.gpuTime > gpu0 ? static_cast<double>(*p.gpuTime - gpu0) : 0;
        if (dc <= 0 && dg <= 0) continue;
        auto& u = used[p.name];
        u.first += dc;
        u.second += dg;
        cycles += dc;
        gpuTime += dg;
    }
    // O que falta para fechar a conta foi gasto por processos que já saíram e por interrupções.
    const double busy = static_cast<double>(r.capacityCycles - last_.capacityCycles) -
                        static_cast<double>(r.idleCycles - last_.idleCycles);
    if (busy > cycles) {
        used[kEnded].first += busy - cycles;
        cycles = busy;
    }

    const double dt = static_cast<double>(r.tickMs - last_.tickMs);
    const double hours = dt / 3600000;
    // Média simples até completar a constante, como em History.
    const double weight = std::max(1 - std::exp(-dt / kAverageTauMs), dt / static_cast<double>(r.tickMs - sinceMs_));
    const auto average = [weight](double& mean, double value) { mean += (value - mean) * weight; };

    for (auto& [name, app] : apps_) app.mw *= 1 - weight;
    double programs = 0;
    for (const auto& [name, u] : used) {
        const double mwh = (cycles > 0 ? cores * u.first / cycles : 0) + (gpuTime > 0 ? gpu * u.second / gpuTime : 0);
        Usage& app = apps_[name];
        app.mw += mwh / hours * weight;
        app.mwh += mwh;
        programs += mwh;
    }
    average(programsMw_, programs / hours);
    average(chipMw_, std::max(0.0, package + dram - programs) / hours);
    if (!r.batteryMw || r.acOnline) dischargeMw_.reset();
    else if (!dischargeMw_) dischargeMw_ = -*r.batteryMw;
    else average(*dischargeMw_, -*r.batteryMw);

    ready_ = true;
    remember(r);
}

std::vector<AppConsumption> Consumption::top(size_t count) const {
    std::vector<AppConsumption> all;
    all.reserve(apps_.size());
    for (const auto& [name, app] : apps_) all.push_back({name, app.mw, app.mwh});
    count = std::min(count, all.size());
    std::partial_sort(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(count), all.end(),
                      [](const auto& a, const auto& b) { return a.mw != b.mw ? a.mw > b.mw : a.name < b.name; });
    all.resize(count);
    return all;
}

PowerBreakdown Consumption::breakdown() const {
    PowerBreakdown b{programsMw_, chipMw_, std::nullopt};
    if (dischargeMw_) b.otherMw = std::max(0.0, *dischargeMw_ - programsMw_ - chipMw_);
    return b;
}
