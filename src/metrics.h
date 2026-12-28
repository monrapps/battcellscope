// O que cada ícone da bandeja pode mostrar.
#pragma once
#include <cstdint>
#include <optional>
#include <string>

// O número identifica o ícone para o Windows, que lembra onde o usuário o colocou, e é o bit
// gravado nas preferências: não pode mudar.
enum class Metric { CellVoltage = 0, Charge = 1, TimeLeft = 2, Power = 3 };
inline constexpr int kMetricCount = 4;

struct MetricValues {
    std::optional<double> cellVolts;
    std::optional<double> charge;     // 0..1
    std::optional<uint64_t> seconds;  // até esvaziar ou, carregando, até encher
    std::optional<double> watts;
};

// Texto de até quatro símbolos, com os caracteres que segments.h sabe desenhar.
std::string iconText(Metric metric, const MetricValues& values);

// Corrige preferências inválidas: sempre sobra pelo menos um ícone.
uint32_t validMetrics(uint32_t mask);
