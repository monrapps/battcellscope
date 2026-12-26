// Inferência do número de células em série de um pack de íons de lítio.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <span>

inline constexpr int kMaxSeries = 6;

enum class Confidence { None, Low, Medium, High };

struct CellEstimate {
    int series = 0;  // 0 = ainda desconhecido
    Confidence confidence = Confidence::None;
    std::optional<int> nominalMv;  // tensão nominal do pack, quando recuperada
};

// Quando o firmware reporta mAh, o driver do Windows converte para mWh com
// round(mAh * Vnominal / 1000). As capacidades caem então num reticulado cujo
// passo é a tensão nominal; esta função procura o único passo compatível com
// todas elas, perto da tensão medida do pack.
std::optional<int> inferNominalMv(std::span<const uint32_t> capacitiesMwh, int packMv);

// Células em série que levam a tensão nominal à faixa típica por célula; 0 se nenhuma.
int seriesFromNominal(int nominalMv);

// Células em série que melhor explicam a tensão medida no estado de carga dado (0..1).
int seriesFromVoltage(int packMv, double soc);

class CellInference {
public:
    void addCapacity(uint32_t mwh);
    void addVoltage(int packMv, double soc);
    void setKnownNominal(int nominalMv) { nominalMv_ = nominalMv; }
    CellEstimate estimate() const;

private:
    // Com menos que isto, packs de 1S e 2S em mWh acham uma nominal por coincidência.
    static constexpr size_t kMinCapacities = 12;
    static constexpr size_t kMaxCapacities = 64;
    std::set<uint32_t> capacities_;
    std::array<uint32_t, kMaxSeries + 1> votes_{};
    std::optional<int> nominalMv_;
    int lastPackMv_ = 0;
};
