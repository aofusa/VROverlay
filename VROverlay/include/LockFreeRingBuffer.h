#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace vro {

template<typename T, size_t N>
struct alignas(64) LockFreeRingBuffer {
    static_assert((N & (N - 1)) == 0, "N must be power of 2");

    std::array<T, N> slots{};
    alignas(64) std::atomic<uint64_t> write_pos{0};
    alignas(64) std::atomic<uint64_t> read_pos{0};

    [[nodiscard]] bool push(T val) noexcept {
        const auto wp = write_pos.load(std::memory_order_relaxed);
        if (wp - read_pos.load(std::memory_order_acquire) >= N) {
            return false;
        }
        slots[wp & (N - 1)] = std::move(val);
        write_pos.store(wp + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool pop(T& val) noexcept {
        const auto rp = read_pos.load(std::memory_order_relaxed);
        if (write_pos.load(std::memory_order_acquire) == rp) {
            return false;
        }
        val = std::move(slots[rp & (N - 1)]);
        read_pos.store(rp + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] uint64_t size() const noexcept {
        return write_pos.load(std::memory_order_acquire) -
               read_pos.load(std::memory_order_acquire);
    }

    void clear() noexcept {
        T discard{};
        while (pop(discard)) {}
    }
};

}  // namespace vro