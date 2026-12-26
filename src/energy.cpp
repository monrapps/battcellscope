#include "energy.h"

#include <initguid.h>  // materializa GUID_DEVICE_ENERGY_METER nesta unidade
#include <winioctl.h>
#include <emi.h>
#include <dxgi.h>
#include <intrin.h>
#include <pdhmsg.h>
#include <setupapi.h>
#include <winternl.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string_view>
#include <unordered_map>

#include "text.h"

namespace {

// Abrir os contadores de GPU custa ~0,5 s de CPU e vários MB; só compensa quando a GPU gasta.
constexpr double kGpuWorthMeasuringMw = 300;

// Início de SYSTEM_PROCESS_INFORMATION. O winternl.h esconde CycleTime e CreateTime atrás
// de campos reservados; o layout é estável desde o Windows 7.
struct ProcessEntry {
    ULONG nextOffset;
    ULONG threads;
    ULONGLONG workingSetPrivate;
    ULONG hardFaults;
    ULONG threadsPeak;
    ULONGLONG cycles;
    LARGE_INTEGER created, user, kernel;
    UNICODE_STRING name;
    LONG basePriority;
    HANDLE pid;
};
static_assert(offsetof(ProcessEntry, name) == offsetof(SYSTEM_PROCESS_INFORMATION, ImageName));
static_assert(offsetof(ProcessEntry, pid) == offsetof(SYSTEM_PROCESS_INFORMATION, UniqueProcessId));

constexpr NTSTATUS kLengthMismatch = static_cast<NTSTATUS>(0xC0000004L);

// O medidor cobre só a GPU integrada. Os contadores listam também a NPU, placas dedicadas e o
// renderizador por software, que roda na CPU e já está nos núcleos.
std::wstring integratedGpuInstance() {
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return {};
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        constexpr UINT kIntel = 0x8086;
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && desc.VendorId == kIntel && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
            return std::format(L"_luid_0x{:08X}_0x{:08X}_", static_cast<ULONG>(desc.AdapterLuid.HighPart), desc.AdapterLuid.LowPart);
    }
    return {};
}

std::wstring displayName(const UNICODE_STRING& raw) {
    std::wstring name(raw.Buffer ? raw.Buffer : L"", raw.Length / sizeof(wchar_t));
    if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".exe") == 0) name.resize(name.size() - 4);
    if (name == L"System") return tr().kernel;
    if (_wcsicmp(name.c_str(), L"svchost") == 0) return tr().services;
    return name;
}

}  // namespace

EnergySampler::EnergySampler() {
    const HDEVINFO devices =
        SetupDiGetClassDevsW(&GUID_DEVICE_ENERGY_METER, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA iface{sizeof iface};
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVICE_ENERGY_METER, i, &iface); ++i) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(devices, &iface, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
        std::vector<BYTE> storage(size);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
        detail->cbSize = sizeof *detail;
        if (SetupDiGetDeviceInterfaceDetailW(devices, &iface, detail, size, nullptr, nullptr) &&
            openMeter(detail->DevicePath)) break;
    }
    SetupDiDestroyDeviceInfoList(devices);
}

EnergySampler::~EnergySampler() {
    if (gpuQuery_) PdhCloseQuery(gpuQuery_);
    if (meter_ != INVALID_HANDLE_VALUE) CloseHandle(meter_);
}

bool EnergySampler::openMeter(const wchar_t* path) {
    const HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    DWORD got = 0;
    EMI_VERSION version{};
    EMI_METADATA_SIZE size{};
    std::vector<BYTE> storage;
    std::vector<Domain> channels;
    if (DeviceIoControl(h, IOCTL_EMI_GET_VERSION, nullptr, 0, &version, sizeof version, &got, nullptr) &&
        version.EmiVersion == EMI_VERSION_V2 &&
        DeviceIoControl(h, IOCTL_EMI_GET_METADATA_SIZE, nullptr, 0, &size, sizeof size, &got, nullptr) &&
        size.MetadataSize >= sizeof(EMI_METADATA_V2)) {
        storage.resize(size.MetadataSize);
        if (DeviceIoControl(h, IOCTL_EMI_GET_METADATA, nullptr, 0, storage.data(), size.MetadataSize, &got, nullptr)) {
            const auto* metadata = reinterpret_cast<const EMI_METADATA_V2*>(storage.data());
            const EMI_CHANNEL_V2* channel = &metadata->Channels[0];
            for (USHORT i = 0; i < metadata->ChannelCount; ++i, channel = EMI_CHANNEL_V2_NEXT_CHANNEL(channel)) {
                std::wstring_view name(channel->ChannelName, channel->ChannelNameSize / sizeof(WCHAR));
                while (!name.empty() && !name.back()) name.remove_suffix(1);
                const bool known = channel->MeasurementUnit == EmiMeasurementUnitPicowattHours;
                channels.push_back(!known                    ? Domain::None
                                   : name.ends_with(L"_PKG")  ? Domain::Package
                                   : name.ends_with(L"_PP0")  ? Domain::Cores
                                   : name.ends_with(L"_PP1")  ? Domain::Gpu
                                   : name.ends_with(L"_DRAM") ? Domain::Dram
                                                              : Domain::None);
            }
        }
    }
    const auto has = [&](Domain d) { return std::ranges::find(channels, d) != channels.end(); };
    if (!has(Domain::Package) || !has(Domain::Cores)) {
        CloseHandle(h);
        return false;
    }
    meter_ = h;
    channels_ = std::move(channels);
    return true;
}

bool EnergySampler::readMeter(EnergyReading& out) {
    std::vector<EMI_CHANNEL_MEASUREMENT_DATA> data(channels_.size());
    DWORD got = 0;
    const DWORD size = static_cast<DWORD>(data.size() * sizeof data[0]);
    if (!DeviceIoControl(meter_, IOCTL_EMI_GET_MEASUREMENT, nullptr, 0, data.data(), size, &got, nullptr) || got < size) return false;
    for (size_t i = 0; i < data.size(); ++i) {
        const double mwh = static_cast<double>(data[i].AbsoluteEnergy) / 1e9;  // de picowatt-hora
        switch (channels_[i]) {
            case Domain::Package: out.packageMwh += mwh; break;
            case Domain::Cores: out.coresMwh += mwh; break;
            case Domain::Gpu: out.gpuMwh += mwh; break;
            case Domain::Dram: out.dramMwh += mwh; break;
            case Domain::None: break;
        }
    }
    return true;
}

bool EnergySampler::readProcesses(EnergyReading& out) {
    if (buffer_.empty()) buffer_.resize(512 * 1024);
    ULONG needed = 0;
    NTSTATUS status;
    while ((status = NtQuerySystemInformation(SystemProcessInformation, buffer_.data(), static_cast<ULONG>(buffer_.size()),
                                              &needed)) == kLengthMismatch) {
        buffer_.resize(needed + 128 * 1024);  // folga: a lista pode crescer entre as chamadas
    }
    if (status < 0) return false;
    // Os ciclos por processo são contados pelo TSC, que avança igual em todos os núcleos.
    out.capacityCycles = __rdtsc() * GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);

    for (const BYTE* at = buffer_.data();;) {
        const auto* entry = reinterpret_cast<const ProcessEntry*>(at);
        const auto pid = static_cast<uint32_t>(reinterpret_cast<ULONG_PTR>(entry->pid));
        if (pid == 0) out.idleCycles = entry->cycles;
        else out.processes.push_back({pid, static_cast<uint64_t>(entry->created.QuadPart), displayName(entry->name), entry->cycles, std::nullopt});
        if (!entry->nextOffset) break;
        at += entry->nextOffset;
    }
    return true;
}

void EnergySampler::readGpu(EnergyReading& out) {
    if (!gpuQuery_) {
        if (gpuTried_) return;
        gpuTried_ = true;
        gpuInstance_ = integratedGpuInstance();
        if (gpuInstance_.empty()) return;
        if (PdhOpenQueryW(nullptr, 0, &gpuQuery_) != ERROR_SUCCESS) return;
        if (PdhAddEnglishCounterW(gpuQuery_, L"\\GPU Engine(*)\\Running Time", 0, &gpuCounter_) != ERROR_SUCCESS) {
            PdhCloseQuery(gpuQuery_);
            gpuQuery_ = nullptr;
            return;
        }
    }
    if (PdhCollectQueryData(gpuQuery_) != ERROR_SUCCESS) return;
    DWORD bytes = 0, count = 0;
    if (PdhGetRawCounterArrayW(gpuCounter_, &bytes, &count, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA)) return;
    std::vector<BYTE> storage(bytes);
    auto* items = reinterpret_cast<PDH_RAW_COUNTER_ITEM_W*>(storage.data());
    if (PdhGetRawCounterArrayW(gpuCounter_, &bytes, &count, items) != ERROR_SUCCESS) return;

    std::unordered_map<uint32_t, int64_t> busy;
    for (DWORD i = 0; i < count; ++i) {
        // Instâncias no formato pid_1234_luid_..._engtype_3D, uma por motor da GPU.
        if (wcsncmp(items[i].szName, L"pid_", 4) == 0 && wcsstr(items[i].szName, gpuInstance_.c_str()))
            busy[wcstoul(items[i].szName + 4, nullptr, 10)] += items[i].RawValue.FirstValue;
    }
    for (ProcessUsage& p : out.processes) {
        if (const auto it = busy.find(p.pid); it != busy.end()) p.gpuTime = it->second;
    }
    out.gpuKnown = true;
}

std::optional<EnergyReading> EnergySampler::read() {
    if (meter_ == INVALID_HANDLE_VALUE) return std::nullopt;
    EnergyReading out;
    out.tickMs = GetTickCount64();
    if (!readMeter(out) || !readProcesses(out)) return std::nullopt;

    const double hours = static_cast<double>(out.tickMs - lastTickMs_) / 3600000;
    const bool gpuBusy = lastTickMs_ && hours > 0 && (out.gpuMwh - lastGpuMwh_) / hours > kGpuWorthMeasuringMw;
    if (gpuQuery_ || gpuBusy) readGpu(out);
    lastGpuMwh_ = out.gpuMwh;
    lastTickMs_ = out.tickMs;
    return out;
}
