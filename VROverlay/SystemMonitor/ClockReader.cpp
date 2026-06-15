#include "SystemMonitor/ClockReader.h"
#include "SystemMonitor/SIMDFormatter.h"

#include <Windows.h>

namespace vro {

ClockState ClockReader::Poll() noexcept {
    FILETIME ft{};
    GetSystemTimePreciseAsFileTime(&ft);

    SYSTEMTIME st{};
    FileTimeToSystemTime(&ft, &st);

    wchar_t buf[8]{};
    FormatTimeHHMM_AVX512(st.wHour, st.wMinute, buf);

    cached_.hour = st.wHour;
    cached_.minute = st.wMinute;
    cached_.second = st.wSecond;
    cached_.time_hhmm = buf;
    return cached_;
}

}  // namespace vro