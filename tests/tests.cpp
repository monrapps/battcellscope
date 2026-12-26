#include <cmath>
#include <cstdio>
#include <vector>

#include "cells.h"
#include "history.h"
#include "segments.h"

static int failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// Capacidades lidas de um notebook real (4S, nominal 15,6 V, firmware em mAh).
static const std::vector<uint32_t> kGalaxyBook = {65848, 67813, 671,   58890, 58484, 58469, 58453, 57907,
                                                  57923, 57938, 57954, 57970, 57985, 58001, 58016, 58032};

static void nominalFromRealReadings() {
    CHECK(inferNominalMv(kGalaxyBook, 17018) == 15600);
    // A resposta não pode depender do estado de carga no momento da leitura.
    CHECK(inferNominalMv(kGalaxyBook, 17900) == 15600);
    CHECK(inferNominalMv(kGalaxyBook, 13000) == 15600);
}

static void nominalFromSyntheticPacks() {
    for (int nominal : {7600, 7700, 11100, 11400, 11550, 14800, 15400, 15600, 22200}) {
        std::vector<uint32_t> caps;
        for (uint64_t mah : {4221, 4347, 43, 3801, 3790, 3777, 3761, 3760, 3759, 3702})
            caps.push_back(static_cast<uint32_t>((mah * nominal + 500) / 1000));
        const auto got = inferNominalMv(caps, nominal * 108 / 100);
        CHECK(got && std::abs(*got - nominal) <= 1);
    }
}

static void nominalAbsentWhenFirmwareReportsMwh() {
    // Passo de 10 mWh, comum em smart batteries: não há tensão nominal a recuperar.
    std::vector<uint32_t> tens = {57020, 51230};
    for (uint32_t c = 40000; c < 40200; c += 10) tens.push_back(c);
    CHECK(!inferNominalMv(tens, 12000));
    CHECK(!inferNominalMv(tens, 16500));
    CHECK(!inferNominalMv(kGalaxyBook, 0));
}

static void seriesFromNominalVoltage() {
    CHECK(seriesFromNominal(3850) == 1);
    CHECK(seriesFromNominal(7700) == 2);
    CHECK(seriesFromNominal(11100) == 3);
    CHECK(seriesFromNominal(11550) == 3);
    CHECK(seriesFromNominal(14400) == 4);
    CHECK(seriesFromNominal(15600) == 4);
    CHECK(seriesFromNominal(18500) == 5);
    CHECK(seriesFromNominal(22200) == 6);
    CHECK(seriesFromNominal(12800) == 0);
}

static void seriesFromMeasuredVoltage() {
    CHECK(seriesFromVoltage(17018, 0.86) == 4);
    for (int n = 1; n <= 5; ++n) {
        CHECK(seriesFromVoltage(n * 4180, 1.0) == n);   // 4,20 V cheia
        CHECK(seriesFromVoltage(n * 4480, 1.0) == n);   // 4,50 V cheia
        CHECK(seriesFromVoltage(n * 3700, 0.5) == n);
        CHECK(seriesFromVoltage(n * 3900, 0.5) == n);
        CHECK(seriesFromVoltage(n * 3300, 0.05) == n);
    }
    CHECK(seriesFromVoltage(0, 0.5) == 0);
    CHECK(seriesFromVoltage(48000, 0.5) == 0);
}

static void inferenceGainsConfidence() {
    CellInference inf;
    CHECK(inf.estimate().series == 0);
    inf.addVoltage(17018, 0.86);
    CHECK(inf.estimate().series == 4 && inf.estimate().confidence == Confidence::Medium);
    for (uint32_t c : kGalaxyBook) inf.addCapacity(c);
    const auto e = inf.estimate();
    CHECK(e.series == 4 && e.confidence == Confidence::High && e.nominalMv == 15600);

    CellInference conflict;
    conflict.setKnownNominal(11100);
    conflict.addVoltage(17018, 0.86);
    CHECK(conflict.estimate().series == 4 && conflict.estimate().confidence == Confidence::Low);

    // Vazia e recebendo carga: a tensão sozinha sugere 5S, mas a nominal só admite 4S.
    CellInference charging;
    charging.setKnownNominal(15600);
    charging.addVoltage(14500, 0.02);
    CHECK(charging.estimate().series == 4 && charging.estimate().confidence == Confidence::Low);
}

static void smallMwhPackDoesNotInventNominal() {
    // 1S com firmware em mWh: seis leituras achariam 3897 mV por coincidência.
    CellInference inf;
    inf.addVoltage(3900, 0.6);
    for (uint32_t c : {10284, 9326, 514, 6165, 6126, 6095}) inf.addCapacity(c);
    CHECK(inf.estimate().series == 1 && !inf.estimate().nominalMv);
    CHECK(inf.estimate().confidence == Confidence::Medium);
}

static void historyAveragesAndResets() {
    History h;
    uint64_t t = 1000;
    for (int i = 0; i < 200; ++i, t += 10000) h.add({t, 17000 - i, -14000, false});
    CHECK(h.averageMw() && std::abs(*h.averageMw() + 14000) < 1);
    CHECK(h.secondsToEmpty(14000) == 3600u);
    CHECK(!h.secondsToFull(14000, 60000));
    CHECK(!h.sourceStartKnown());
    CHECK(h.minPackMv() == 16801 && h.maxPackMv() == 17000);

    h.add({t, 17300, 30000, true});  // plugou: a média de descarga não pode contaminar
    CHECK(h.averageMw() == 30000);
    CHECK(h.secondsToFull(30000, 60000) == 3600u);
    CHECK(!h.secondsToEmpty(30000));
    CHECK(h.sourceStartKnown() && h.sourceMs() == 0);
    CHECK(!h.secondsToFull(60000, 60000));

    h.add({t + 3600000, 17300, 10000, true});  // voltou de suspensão
    CHECK(h.averageMw() == 10000);

    // Trocou de fonte enquanto dormia: o instante da troca é desconhecido.
    h.add({t + 2 * 3600000, 17000, -9000, false});
    CHECK(!h.sourceStartKnown());

    // Taxa não informada não vira 0 W nem estimativa.
    h.add({t + 2 * 3600000 + 10000, 17000, std::nullopt, false});
    CHECK(!h.averageMw() && !h.secondsToEmpty(50000));

    // A primeira leitura não pode dominar a média.
    History ramp;
    ramp.add({0, 16000, 2000, true});
    for (uint64_t ms = 10000; ms <= 60000; ms += 10000) ramp.add({ms, 17000, 45000, true});
    CHECK(ramp.averageMw() && std::abs(*ramp.averageMw() - 45000) < 500);

    History idle;
    idle.add({0, 17000, 0, true});
    CHECK(!idle.secondsToEmpty(50000) && !idle.secondsToFull(50000, 60000));
}

static void historyKeepsBoundedWindow() {
    History h;
    for (uint64_t t = 0; t < 4 * History::kWindowMs; t += 10000) h.add({t, 17000, -5000, false});
    CHECK(h.samples().back().tickMs - h.samples().front().tickMs <= History::kWindowMs);
    CHECK(h.samples().size() <= History::kWindowMs / 10000 + 1);
}

static void segmentsStayInsideAndDoNotOverlap() {
    for (int size : {16, 20, 24, 28, 32, 40, 48, 64}) {
        const auto px = renderIcon(size, "4.25", 0.5, 0x00FF41);
        CHECK(px.size() == static_cast<size_t>(size) * size);
        CHECK(px[static_cast<size_t>(size - 1) * size] == 0xFF00FF41u);                 // barra cheia à esquerda
        CHECK(px[static_cast<size_t>(size) * size - 1] >> 24 == 0x50u);                 // e apagada à direita
    }
    for (char c = '0'; c <= '9'; ++c) {
        const auto rects = segmentRects(std::string_view(&c, 1), 9, 26, 3, 1);
        for (size_t i = 0; i < rects.size(); ++i) {
            const auto& a = rects[i];
            CHECK(a.x >= 0 && a.y >= 0 && a.w > 0 && a.h > 0 && a.x + a.w <= 9 && a.y + a.h <= 26);
            for (size_t j = i + 1; j < rects.size(); ++j) {
                const auto& b = rects[j];
                CHECK(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
            }
        }
    }
}

int main() {
    nominalFromRealReadings();
    nominalFromSyntheticPacks();
    nominalAbsentWhenFirmwareReportsMwh();
    seriesFromNominalVoltage();
    seriesFromMeasuredVoltage();
    inferenceGainsConfidence();
    smallMwhPackDoesNotInventNominal();
    historyAveragesAndResets();
    historyKeepsBoundedWindow();
    segmentsStayInsideAndDoNotOverlap();
    std::printf(failures ? "%d falha(s)\n" : "todos os testes passaram\n", failures);
    return failures != 0;
}
