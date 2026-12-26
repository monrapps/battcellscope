// Divide a energia medida no processador entre os programas em execução.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

struct ProcessUsage {
    uint32_t pid = 0;
    uint64_t created = 0;  // com o pid, identifica o processo: pids são reaproveitados
    std::wstring name;
    uint64_t cycles = 0;
    std::optional<int64_t> gpuTime;  // o acumulado do Windows pode ser negativo; só a diferença vale
};

// Contadores acumulados num instante. Só a diferença entre duas leituras tem significado.
struct EnergyReading {
    uint64_t tickMs = 0;
    bool acOnline = false;
    std::optional<int> batteryMw;  // negativo descarregando
    double packageMwh = 0, coresMwh = 0, gpuMwh = 0, dramMwh = 0;  // o pacote inclui núcleos e GPU
    uint64_t capacityCycles = 0;   // ciclos que todos os núcleos ofereceram
    uint64_t idleCycles = 0;
    bool gpuKnown = false;         // gpuTime dos processos foi lido
    std::vector<ProcessUsage> processes;
};

struct AppConsumption {
    std::wstring name;  // vazio: processos que já saíram e interrupções
    double mw = 0;   // média recente
    double mwh = 0;  // total desde a última troca entre tomada e bateria
};

struct PowerBreakdown {
    double programsMw = 0;           // núcleos e GPU atribuídos a programas
    double chipMw = 0;               // resto do processador e memória
    std::optional<double> otherMw;   // tela, disco, rádio e perdas; só se sabe na bateria
};

class Consumption {
public:
    void add(EnergyReading reading);
    bool ready() const { return ready_; }
    std::vector<AppConsumption> top(size_t count) const;
    PowerBreakdown breakdown() const;

private:
    struct Usage { double mw = 0, mwh = 0; };
    struct Counters { uint64_t created, cycles; std::optional<int64_t> gpuTime; };

    void restart(EnergyReading& reading);
    void remember(EnergyReading& reading);

    std::unordered_map<std::wstring, Usage> apps_;
    std::unordered_map<uint32_t, Counters> lastProcesses_;
    EnergyReading last_;  // sem a lista de processos, que fica em lastProcesses_
    uint64_t sinceMs_ = 0;
    bool started_ = false, ready_ = false;
    double programsMw_ = 0, chipMw_ = 0;
    std::optional<double> dischargeMw_;
};
