#pragma once
#include <chrono>

namespace Lumos
{
    class ScopedTimer
    {
    public:
        using clock = std::chrono::steady_clock;

        explicit ScopedTimer(float& accumulatems)
            : m_out(accumulatems)
            , m_start(clock::now()) {}
        ~ScopedTimer()
        {
            m_out += std::chrono::duration<float, std::milli>(clock::now() - m_start).count();
        }

        ScopedTimer(const ScopedTimer& other) = delete;
        ScopedTimer& operator=(const ScopedTimer& other) = delete;
    private:
        float& m_out;
        clock::time_point m_start;
    };
} // namespace Lumos
