// Thread que lê a bateria periodicamente e entrega cada leitura à janela.
#pragma once
#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>

#include "battery.h"
#include "energy.h"

struct Snapshot {
    bool present = false;
    uint64_t tickMs = 0;
    BatteryInfo info;
    BatteryStatus status;
    std::optional<EnergyReading> energy;
};

class Monitor {
public:
    // Cada leitura chega em `target` como `message`, com um Snapshot* em lParam que
    // passa a pertencer a quem recebe.
    Monitor(HWND target, UINT message);
    ~Monitor();
    Monitor(const Monitor&) = delete;
    Monitor& operator=(const Monitor&) = delete;

    void setInterval(std::chrono::milliseconds interval);  // também lê imediatamente
    void setPaused(bool paused);
    void refresh();

private:
    void run();
    void publish(BatteryDevice& device, EnergySampler& energy, BatteryInfo& info, uint64_t& infoTick, bool& lastAc);

    HWND target_;
    UINT message_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::chrono::milliseconds interval_{10000};
    bool stop_ = false, paused_ = false, kick_ = false;
    std::thread thread_;  // por último: só inicia com o resto já construído
};
