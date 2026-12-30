#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "cells.h"
#include "consumption.h"
#include "history.h"
#include "metrics.h"
#include "segments.h"
#include "text.h"
#include "theme.h"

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
        const auto px = renderIcon(size, "4.25", 0.5, {0x00FF41, 0x00FF41, {}});
        CHECK(px.size() == static_cast<size_t>(size) * size);
        CHECK(px[static_cast<size_t>(size - 1) * size] == 0xFF00FF41u);                 // barra cheia à esquerda
        CHECK(px[static_cast<size_t>(size) * size - 1] >> 24 == 0x50u);                 // e apagada à direita
    }
    for (const char* text : {"86", "100", "2:45", "12h", "-:--", "7.4", "--"}) {
        for (int size : {16, 20, 24, 32, 48}) CHECK(renderIcon(size, text, 0.5, {0xFFFFFF, 0x4C9FF0, 0x202020}).size() == static_cast<size_t>(size) * size);
    }
    for (char c : std::string("0123456789-h:.")) {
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

static const AppConsumption* find(const std::vector<AppConsumption>& apps, const std::wstring& name) {
    for (const auto& a : apps) if (a.name == name) return &a;
    return nullptr;
}
static bool near(double a, double b, double tolerance = 0.01) { return std::abs(a - b) <= tolerance; }

// Uma hora entre leituras deixa mWh e mW com o mesmo valor.
static constexpr uint64_t kHour = 3600000;

static void consumptionSplitsMeasuredEnergy() {
    Consumption c;
    c.add({0, false, -10000, 100, 50, 10, 5, 1000, 0, false, {{1, 7, L"a", 0, 0}, {2, 7, L"b", 0, 0}, {3, 7, L"b", 0, 0}}});
    CHECK(!c.ready() && c.top(5).empty());
    // Núcleos: 4000 mWh em 800 ciclos ocupados, dos quais 100 são de processos que já saíram.
    c.add({kHour, false, -10000, 6100, 4050, 510, 1005, 2000, 200, false, {{1, 7, L"a", 400, 0}, {2, 7, L"b", 200, 0}, {3, 7, L"b", 100, 0}}});
    const auto apps = c.top(5);
    CHECK(c.ready() && apps.size() == 3 && apps[0].name == L"a");
    CHECK(near(apps[0].mwh, 2000) && near(apps[0].mw, 2000));
    CHECK(find(apps, L"b") && near(find(apps, L"b")->mwh, 1500));  // dois processos, um programa
    CHECK(near(apps[2].mwh, 500));                                  // encerrados
    const auto b = c.breakdown();
    CHECK(near(b.programsMw, 4000) && near(b.chipMw, 3000) && b.otherMw && near(*b.otherMw, 3000));
    CHECK(c.top(1).size() == 1);
}

static void consumptionAttributesGpuOnlyWhenKnown() {
    Consumption c;
    c.add({0, false, -9000, 0, 0, 0, 0, 0, 0, false, {{1, 7, L"video", 0, 0}}});
    // Contador de GPU recém-aberto: o acumulado do processo não é uso deste intervalo.
    c.add({kHour, false, -9000, 3000, 1000, 2000, 0, 100, 0, true, {{1, 7, L"video", 100, 999999}}});
    CHECK(near(c.top(1)[0].mwh, 1000) && near(c.breakdown().chipMw, 2000));
    c.add({2 * kHour, false, -9000, 6000, 2000, 4000, 0, 200, 0, true, {{1, 7, L"video", 200, 1000999}}});
    CHECK(near(c.top(1)[0].mwh, 4000));
}

static void consumptionAcceptsNegativeGpuCounters() {
    Consumption c;
    const auto read = [&](uint64_t hour, std::optional<int64_t> dwm, std::optional<int64_t> game) {
        const double h = static_cast<double>(hour);
        c.add({hour * kHour, false, -9000, h * 1000, 0, h * 1000, 0, hour * 100, hour * 100, true, {{1, 7, L"dwm", 0, dwm}, {2, 7, L"jogo", 0, game}}});
    };
    read(0, -5000, 100);
    read(1, -4700, 200);  // 300 contra 100
    CHECK(near(find(c.top(5), L"dwm")->mwh, 750) && near(find(c.top(5), L"jogo")->mwh, 250));
    read(2, std::nullopt, 300);  // a instância sumiu: não é um salto de 4700
    CHECK(near(find(c.top(5), L"dwm")->mwh, 750) && near(find(c.top(5), L"jogo")->mwh, 1250));
}

static void consumptionRecoversAfterPause() {
    Consumption c;
    uint64_t t = 0, cycles = 0;
    double energy = 0;
    const auto step = [&](uint64_t dt, double mw) {
        t += dt, cycles += dt, energy += mw * static_cast<double>(dt) / 3600000;
        c.add({t, false, -14000, energy, energy, 0, 0, cycles, 0, false, {{1, 7, L"a", cycles, 0}}});
    };
    for (int i = 0; i < 100; ++i) step(2000, 4000);
    step(8 * kHour, 100);  // tela apagada a noite toda
    step(2000, 4000);
    CHECK(near(c.top(1)[0].mw, 4000, 1) && near(*c.breakdown().otherMw, 10000, 1));
    CHECK(near(c.top(1)[0].mwh, energy, 6));  // o gasto da pausa continua no total
}

static void consumptionHandlesDiscontinuities() {
    Consumption c;
    c.add({0, false, -5000, 0, 0, 0, 0, 0, 0, false, {{1, 7, L"a", 900, 0}}});
    // O pid 1 agora é outro processo: seus ciclos contam do zero, não de 900.
    c.add({kHour, false, -5000, 1000, 1000, 0, 0, 100, 0, false, {{1, 8, L"novo", 100, 0}}});
    CHECK(near(c.top(1)[0].mwh, 1000) && c.top(1)[0].name == L"novo");
    // Contadores recomeçaram: o intervalo é ignorado, os totais ficam.
    c.add({2 * kHour, false, -5000, 10, 10, 0, 0, 50, 0, false, {{1, 8, L"novo", 150, 0}}});
    CHECK(near(c.top(1)[0].mwh, 1000));
    // Leitura repetida no mesmo instante não divide por zero.
    c.add({2 * kHour, false, -5000, 20, 20, 0, 0, 60, 0, false, {}});
    CHECK(std::isfinite(c.top(1)[0].mw));
    // Plugar começa um período novo, e na tomada não se sabe o consumo total.
    c.add({3 * kHour, true, 30000, 30, 30, 0, 0, 150, 0, false, {{1, 8, L"novo", 200, 0}}});
    CHECK(!c.ready() && c.top(5).empty());
    c.add({4 * kHour, true, 30000, 530, 530, 0, 0, 250, 0, false, {{1, 8, L"novo", 300, 0}}});
    CHECK(near(c.top(1)[0].mwh, 500) && !c.breakdown().otherMw);
}

static void consumptionAverageFollowsLastMinute() {
    Consumption c;
    uint64_t t = 0, cycles = 0;
    double energy = 0;
    const auto run = [&](int steps, double mw) {
        for (int i = 0; i < steps; ++i) {
            c.add({t, false, -20000, energy, energy, 0, 0, cycles, 0, false, {{1, 7, L"a", cycles, 0}}});
            t += 2000, cycles += 1000, energy += mw * 2000 / 3600000;
        }
    };
    run(2, 3000);
    CHECK(near(c.top(1)[0].mw, 3000, 1));  // já certo no primeiro intervalo
    run(300, 3000);
    run(150, 9000);  // cinco minutos depois a média já é a nova
    CHECK(near(c.top(1)[0].mw, 9000, 60));
    CHECK(near(c.top(1)[0].mwh, energy, 6));
}

static void iconFollowsChosenTheme() {
    const auto check = [](ThemeChoice choice, bool lightTaskbar, const Theme& theme, bool plate) {
        const IconLook look = iconLook(choice, lightTaskbar);
        return look.theme == &theme && look.plate == plate;
    };
    // O tema escolhido vale sempre; o fundo só aparece se ele for o oposto da barra.
    CHECK(check(ThemeChoice::Light, true, kLightTheme, false) && check(ThemeChoice::Light, false, kLightTheme, true));
    CHECK(check(ThemeChoice::Dark, false, kDarkTheme, false) && check(ThemeChoice::Dark, true, kDarkTheme, true));
    CHECK(check(ThemeChoice::Terminal, false, kTerminalTheme, false) && check(ThemeChoice::Terminal, true, kTerminalTheme, true));
    CHECK(check(ThemeChoice::System, true, kLightTheme, false) && check(ThemeChoice::System, false, kDarkTheme, false));

    for (int size : {16, 20, 24, 32, 40, 48}) {
        const auto px = renderIcon(size, "4.25", 0.5, {0x111111, 0x1F6FD0, 0xFAFAFA});
        CHECK(px[0] >> 24 < 0x80);                                                        // canto arredondado
        CHECK(px[static_cast<size_t>(size / 2) * size] == 0xFFFAFAFAu);                   // margem na cor do fundo
        CHECK(std::ranges::count(px, 0xFF111111u) > size && std::ranges::count(px, 0xFF1F6FD0u) >= size / 4);
    }
}

static void iconTextsFitAndHandleUnknowns() {
    CHECK(iconText(Metric::CellVoltage, {.cellVolts = 4.254}) == "4.25");
    CHECK(iconText(Metric::Charge, {.charge = 0.864}) == "86" && iconText(Metric::Charge, {.charge = 1.02}) == "100");
    const auto time = [](uint64_t seconds) { return iconText(Metric::TimeLeft, {.seconds = seconds}); };
    CHECK(time(0) == "0:00" && time(45 * 60) == "0:45" && time(2 * 3600 + 5 * 60) == "2:05");
    CHECK(time(10 * 3600 - 31) == "9:59" && time(10 * 3600 - 30) == "10h" && time(500 * 3600) == "99h");
    CHECK(iconText(Metric::Power, {.watts = -7.36}) == "7.4" && iconText(Metric::Power, {.watts = 41.8}) == "41.8");
    CHECK(iconText(Metric::Power, {.watts = 99.96}) == "100" && iconText(Metric::Power, {.watts = 5000}) == "999");
    for (int i = 0; i < kMetricCount; ++i) CHECK(iconText(static_cast<Metric>(i), {}).find_first_not_of("-.:") == std::string::npos);

    CHECK(validMetrics(0) == 1 && validMetrics(0xF0) == 1 && validMetrics(6) == 6 && validMetrics(0xFF) == 15);
}

static void textsAreCompleteInBothLanguages() {
    static_assert(sizeof(Text) % sizeof(const wchar_t*) == 0);
    for (const bool portuguese : {true, false}) {
        setLanguage(portuguese, portuguese ? L',' : L'.');
        const auto* fields = reinterpret_cast<const wchar_t* const*>(&tr());
        for (size_t i = 0; i < sizeof(Text) / sizeof *fields; ++i) CHECK(fields[i] && *fields[i]);
        // Um modelo com chaves erradas lança exceção em tempo de execução.
        for (const wchar_t* one : {tr().ago, tr().inSeries, tr().needsBattery, tr().tipPack, tr().tipLeft, tr().tipFull, tr().tipNoBattery, tr().automaticCells, tr().days})
            CHECK(phrase(one, L"#").find(L'#') != std::wstring::npos);
        CHECK(phrase(tr().minMax, L"1", L"2").find(L'2') != std::wstring::npos);
        CHECK(phrase(tr().tipCell, L"4", 4).find(L"(4S)") != std::wstring::npos);
    }
    CHECK(num(-1.25, 2) == L"\u22121.25" && num(-0.001, 1) == L"0.0");
    CHECK(duration(10) == L"< 1 min" && duration(59 * 60) == L"59 min" && duration(3 * 3600 + 120) == L"3h 02min" && duration(72 * 3600) == L"3 days");
    setLanguage(true, L',');
    CHECK(num(4.255, 2) == L"4,25" || num(4.255, 2) == L"4,26");
    CHECK(duration(72 * 3600) == L"3 dias");
}

int main() {
    textsAreCompleteInBothLanguages();
    iconTextsFitAndHandleUnknowns();
    iconFollowsChosenTheme();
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
    consumptionSplitsMeasuredEnergy();
    consumptionAttributesGpuOnlyWhenKnown();
    consumptionAcceptsNegativeGpuCounters();
    consumptionRecoversAfterPause();
    consumptionHandlesDiscontinuities();
    consumptionAverageFollowsLastMinute();
    std::printf(failures ? "%d falha(s)\n" : "todos os testes passaram\n", failures);
    return failures != 0;
}
