#include "battery.h"

#include <initguid.h>  // materializa GUID_DEVICE_BATTERY nesta unidade
#include <batclass.h>
#include <setupapi.h>
#include <winioctl.h>

#include <cstring>
#include <iterator>
#include <vector>

#include "text.h"

namespace {

template <class T>
bool query(HANDLE h, ULONG tag, BATTERY_QUERY_INFORMATION_LEVEL level, T* out, DWORD cb) {
    BATTERY_QUERY_INFORMATION q{};
    q.BatteryTag = tag;
    q.InformationLevel = level;
    DWORD got = 0;
    return DeviceIoControl(h, IOCTL_BATTERY_QUERY_INFORMATION, &q, sizeof q, out, cb, &got, nullptr) && got > 0;
}

std::wstring queryString(HANDLE h, ULONG tag, BATTERY_QUERY_INFORMATION_LEVEL level) {
    wchar_t buf[256]{};
    if (!query(h, tag, level, buf, sizeof buf - sizeof(wchar_t))) return {};
    std::wstring s = buf;
    const auto end = s.find_last_not_of(L" \t\r\n");
    s.resize(end == std::wstring::npos ? 0 : end + 1);
    return s;
}

std::wstring chemistryName(const UCHAR (&raw)[4]) {
    std::string code;
    for (UCHAR c : raw) {
        if (c > ' ' && c < 127) code += static_cast<char>(c);
    }
    if (_stricmp(code.c_str(), "LION") == 0 || _stricmp(code.c_str(), "Li-I") == 0) return L"Li-ion";
    if (_stricmp(code.c_str(), "LiP") == 0) return L"Li-Po";
    if (_stricmp(code.c_str(), "NiMH") == 0) return L"NiMH";
    if (_stricmp(code.c_str(), "NiCd") == 0) return L"NiCd";
    if (_stricmp(code.c_str(), "PbAc") == 0) return tr().leadAcid;
    return {code.begin(), code.end()};
}

uint32_t knownOrZero(ULONG v) { return v == BATTERY_UNKNOWN_CAPACITY ? 0 : v; }

ULONG currentTag(HANDLE h) {
    ULONG wait = 0, tag = BATTERY_TAG_INVALID;
    DWORD got = 0;
    if (!DeviceIoControl(h, IOCTL_BATTERY_QUERY_TAG, &wait, sizeof wait, &tag, sizeof tag, &got, nullptr))
        return BATTERY_TAG_INVALID;
    return tag;
}

}  // namespace

bool BatteryDevice::open() {
    close();
    const HDEVINFO devices =
        SetupDiGetClassDevsW(&GUID_DEVICE_BATTERY, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return false;

    SP_DEVICE_INTERFACE_DATA iface{sizeof iface};
    for (DWORD i = 0; !isOpen() && SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVICE_BATTERY, i, &iface); ++i) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(devices, &iface, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
        std::vector<BYTE> buffer(size);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
        detail->cbSize = sizeof *detail;
        if (!SetupDiGetDeviceInterfaceDetailW(devices, &iface, detail, size, nullptr, nullptr)) continue;

        const HANDLE h = CreateFileW(detail->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                     OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;

        const ULONG tag = currentTag(h);
        BATTERY_INFORMATION bi{};
        if (tag != BATTERY_TAG_INVALID && query(h, tag, BatteryInformation, &bi, sizeof bi) &&
            (bi.Capabilities & BATTERY_SYSTEM_BATTERY) && !(bi.Capabilities & BATTERY_IS_SHORT_TERM)) {
            handle_ = h;
            tag_ = tag;
        } else {
            CloseHandle(h);
        }
    }
    SetupDiDestroyDeviceInfoList(devices);
    return isOpen();
}

void BatteryDevice::close() {
    if (isOpen()) CloseHandle(handle_);
    handle_ = INVALID_HANDLE_VALUE;
}

BatteryInfo BatteryDevice::readInfo() const {
    BatteryInfo out;
    BATTERY_INFORMATION bi{};
    if (query(handle_, tag_, BatteryInformation, &bi, sizeof bi)) {
        out.relativeUnits = (bi.Capabilities & BATTERY_CAPACITY_RELATIVE) != 0;
        out.designMwh = knownOrZero(bi.DesignedCapacity);
        out.fullMwh = knownOrZero(bi.FullChargedCapacity);
        out.alertMwh = knownOrZero(bi.DefaultAlert1);
        out.chemistry = chemistryName(bi.Chemistry);
        // Zero é o que o driver devolve quando o firmware não conta ciclos.
        if (bi.CycleCount) out.cycles = bi.CycleCount;
    }
    out.id = queryString(handle_, tag_, BatteryUniqueID);
    out.name = queryString(handle_, tag_, BatteryDeviceName);
    out.manufacturer = queryString(handle_, tag_, BatteryManufactureName);
    out.serial = queryString(handle_, tag_, BatterySerialNumber);

    BATTERY_MANUFACTURE_DATE date{};
    if (query(handle_, tag_, BatteryManufactureDate, &date, sizeof date) && date.Year) {
        SYSTEMTIME st{};
        st.wYear = date.Year;
        st.wMonth = date.Month;
        st.wDay = date.Day;
        wchar_t text[64]{};
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, text, static_cast<int>(std::size(text)), nullptr);
        out.manufactureDate = text;
    }

    ULONG deciKelvin = 0;
    if (query(handle_, tag_, BatteryTemperature, &deciKelvin, sizeof deciKelvin) && deciKelvin)
        out.temperatureC = deciKelvin / 10.0 - 273.15;
    return out;
}

std::optional<BatteryStatus> BatteryDevice::readStatus() const {
    BATTERY_WAIT_STATUS wait{};
    wait.BatteryTag = tag_;
    BATTERY_STATUS st{};
    DWORD got = 0;
    if (!DeviceIoControl(handle_, IOCTL_BATTERY_QUERY_STATUS, &wait, sizeof wait, &st, sizeof st, &got, nullptr))
        return std::nullopt;

    BatteryStatus out;
    out.acOnline = (st.PowerState & BATTERY_POWER_ON_LINE) != 0;
    out.charging = (st.PowerState & BATTERY_CHARGING) != 0;
    out.discharging = (st.PowerState & BATTERY_DISCHARGING) != 0;
    out.critical = (st.PowerState & BATTERY_CRITICAL) != 0;
    if (st.Capacity != BATTERY_UNKNOWN_CAPACITY) out.capacityMwh = st.Capacity;
    if (st.Voltage != BATTERY_UNKNOWN_VOLTAGE && st.Voltage) out.voltageMv = st.Voltage;
    if (st.Rate != static_cast<LONG>(BATTERY_UNKNOWN_RATE)) out.rateMw = st.Rate;
    return out;
}
