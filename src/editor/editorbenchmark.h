#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "engine/framestats.h"

class Benchmark
{
public:
    static constexpr uint32_t WARMUP = 120;
    static constexpr uint32_t CAPTURE = 600;
    enum class State
    {
        Idle,
        Warmup,
        Capture,
        Done
    };

    void start();
    void push(const Lumos::FrameSample& sample, bool gpuvalid);

    State state();
    uint32_t progress();
    std::string resulRow(uint32_t allocations);
private:
    State m_state = State::Idle;
    uint32_t m_frame = 0;
    uint32_t m_instances = 0;
    std::vector<float> m_cpu;
    std::vector<float> m_gpuframe;
    std::vector<float> m_gpuscene;
};
