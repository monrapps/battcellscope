// Acesso direto ao battery class driver do Windows (IOCTL_BATTERY_*).
#pragma once
#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>

struct BatteryInfo {
    std::wstring id, name, manufacturer, serial, chemistry;
    std::wstring manufactureDate;               // no formato da região do usuário
    std::optional<double> temperatureC;
    bool relativeUnits = false;                 // capacidade sem unidade física: só a razão vale
    uint32_t designMwh = 0, fullMwh = 0;        // 0 = não informado
    uint32_t alertMwh = 0;
    std::optional<uint32_t> cycles;
};

struct BatteryStatus {
    bool acOnline = false, charging = false, discharging = false, critical = false;
    std::optional<uint32_t> capacityMwh, voltageMv;
    std::optional<int32_t> rateMw;              // positivo carregando, negativo descarregando
};

// Primeira bateria de sistema presente (no-breaks são ignorados). As leituras podem
// bloquear por ~100 ms, porque o firmware dorme dentro do _BST: não usar na thread de UI.
class BatteryDevice {
public:
    BatteryDevice() = default;
    ~BatteryDevice() { close(); }
    BatteryDevice(const BatteryDevice&) = delete;
    BatteryDevice& operator=(const BatteryDevice&) = delete;

    bool open();
    void close();
    bool isOpen() const { return handle_ != INVALID_HANDLE_VALUE; }

    BatteryInfo readInfo() const;
    // Vazio quando a bateria saiu ou o tag expirou: feche e abra de novo.
    std::optional<BatteryStatus> readStatus() const;

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    ULONG tag_ = 0;
};
