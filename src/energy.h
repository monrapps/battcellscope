// Lê o medidor de energia do processador (EMI/RAPL) e o uso de CPU e GPU de cada processo.
#pragma once
#include <windows.h>
#include <pdh.h>

#include <optional>
#include <string>
#include <vector>

#include "consumption.h"

class EnergySampler {
public:
    EnergySampler();
    ~EnergySampler();
    EnergySampler(const EnergySampler&) = delete;
    EnergySampler& operator=(const EnergySampler&) = delete;

    // Vazio se o processador não informa o consumo do pacote e dos núcleos.
    std::optional<EnergyReading> read();

private:
    bool openMeter(const wchar_t* path);
    bool readMeter(EnergyReading& out);
    bool readProcesses(EnergyReading& out);
    void readGpu(EnergyReading& out);

    enum class Domain { None, Package, Cores, Gpu, Dram };
    HANDLE meter_ = INVALID_HANDLE_VALUE;
    std::vector<Domain> channels_;
    std::vector<BYTE> buffer_;
    PDH_HQUERY gpuQuery_ = nullptr;
    PDH_HCOUNTER gpuCounter_ = nullptr;
    bool gpuTried_ = false;
    std::wstring gpuInstance_;  // trecho do nome das instâncias da GPU integrada
    double lastGpuMwh_ = 0;
    uint64_t lastTickMs_ = 0;
};
