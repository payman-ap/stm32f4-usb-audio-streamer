// Ring buffer for float samples between one writing and one reading thread, without locks.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <vector>

class SpscRing
{
public:
    explicit SpscRing(size_t capacityPowerOfTwo) : m_data(capacityPowerOfTwo), m_mask(capacityPowerOfTwo - 1) {}

    size_t available() const { return m_write.load(std::memory_order_acquire) - m_read.load(std::memory_order_relaxed); }

    // Writes as much as fits; the rest is dropped.
    void write(const float *samples, size_t count)
    {
        const size_t w = m_write.load(std::memory_order_relaxed);
        const size_t space = m_data.size() - (w - m_read.load(std::memory_order_acquire));
        count = std::min(count, space);
        for (size_t i = 0; i < count; ++i) m_data[(w + i) & m_mask] = samples[i];
        m_write.store(w + count, std::memory_order_release);
    }

    size_t read(float *samples, size_t count)
    {
        const size_t r = m_read.load(std::memory_order_relaxed);
        count = std::min(count, m_write.load(std::memory_order_acquire) - r);
        for (size_t i = 0; i < count; ++i) samples[i] = m_data[(r + i) & m_mask];
        m_read.store(r + count, std::memory_order_release);
        return count;
    }

    // Reading side only
    void skip(size_t count)
    {
        const size_t r = m_read.load(std::memory_order_relaxed);
        m_read.store(r + std::min(count, m_write.load(std::memory_order_acquire) - r), std::memory_order_release);
    }

private:
    std::vector<float> m_data;
    size_t m_mask;
    std::atomic<size_t> m_write{0}, m_read{0};
};
