#include "monitor.h"

#include <memory>

namespace {
// Capacidade cheia e ciclos mudam devagar; reler a cada amostra só gastaria energia.
constexpr uint64_t kInfoRefreshMs = 60 * 1000;
}  // namespace

Monitor::Monitor(HWND target, UINT message) : target_(target), message_(message), thread_([this] { run(); }) {}

Monitor::~Monitor() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void Monitor::setInterval(std::chrono::milliseconds interval) {
    {
        std::lock_guard lock(mutex_);
        interval_ = interval;
        kick_ = true;
    }
    wake_.notify_one();
}

void Monitor::setPaused(bool paused) {
    {
        std::lock_guard lock(mutex_);
        paused_ = paused;
        kick_ = !paused;
    }
    wake_.notify_one();
}

void Monitor::refresh() {
    {
        std::lock_guard lock(mutex_);
        kick_ = true;
    }
    wake_.notify_one();
}

void Monitor::run() {
    BatteryDevice device;
    EnergySampler energy;
    BatteryInfo info;
    uint64_t infoTick = 0;
    bool lastAc = false;

    std::unique_lock lock(mutex_);
    while (!stop_) {
        kick_ = false;
        lock.unlock();
        publish(device, energy, info, infoTick, lastAc);
        lock.lock();
        const auto awake = [this] { return stop_ || kick_; };
        if (paused_) wake_.wait(lock, awake);
        else wake_.wait_for(lock, interval_, awake);
    }
}

void Monitor::publish(BatteryDevice& device, EnergySampler& energy, BatteryInfo& info, uint64_t& infoTick, bool& lastAc) {
    auto status = device.isOpen() ? device.readStatus() : std::nullopt;
    if (!status) {
        infoTick = 0;
        if (device.open()) status = device.readStatus();
    }

    auto snapshot = std::make_unique<Snapshot>();
    snapshot->tickMs = GetTickCount64();
    if (status) {
        if (!infoTick || snapshot->tickMs - infoTick > kInfoRefreshMs || status->acOnline != lastAc) {
            info = device.readInfo();
            infoTick = snapshot->tickMs;
            lastAc = status->acOnline;
        }
        snapshot->present = true;
        snapshot->info = info;
        snapshot->status = *status;
        snapshot->energy = energy.read();
        if (snapshot->energy) {
            snapshot->energy->acOnline = status->acOnline;
            if (!info.relativeUnits) snapshot->energy->batteryMw = status->rateMw;
        }
    }
    if (PostMessageW(target_, message_, 0, reinterpret_cast<LPARAM>(snapshot.get()))) snapshot.release();
}
