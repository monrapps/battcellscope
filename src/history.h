// Amostras da sessão e o que se deriva delas: potência média, autonomia, extremos.
#pragma once
#include <cstdint>
#include <deque>
#include <optional>

struct Sample {
    uint64_t tickMs = 0;
    int packMv = 0;
    std::optional<int> rateMw;  // positivo carregando, negativo descarregando
    bool acOnline = false;
};

class History {
public:
    static constexpr uint64_t kWindowMs = 2 * 60 * 60 * 1000;
    // Intervalo a partir do qual houve suspensão ou pausa, não apenas uma leitura lenta.
    static constexpr uint64_t kGapMs = 45 * 1000;

    void add(const Sample& s);

    const std::deque<Sample>& samples() const { return samples_; }
    std::optional<double> averageMw() const { return averageMw_; }
    int minPackMv() const { return minPackMv_; }
    int maxPackMv() const { return maxPackMv_; }

    std::optional<uint64_t> secondsToEmpty(uint32_t capacityMwh) const;
    std::optional<uint64_t> secondsToFull(uint32_t capacityMwh, uint32_t fullMwh) const;

    // Há quanto tempo está na fonte atual (tomada ou bateria).
    uint64_t sourceMs() const;
    // Falso quando a troca não foi vista (antes de abrir ou durante uma suspensão): o
    // tempo real é maior que sourceMs().
    bool sourceStartKnown() const { return sourceStartKnown_; }

private:
    std::deque<Sample> samples_;
    std::optional<double> averageMw_;
    uint64_t averageSinceMs_ = 0;
    int minPackMv_ = 0;
    int maxPackMv_ = 0;
    uint64_t sourceSinceMs_ = 0;
    bool sourceStartKnown_ = false;
};
