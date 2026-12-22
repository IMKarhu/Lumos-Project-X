#pragma once
#include "types.h"
#include <string>
#include <vector>

#include "engine/framestats.h"

class Benchmark
{
public:
    static constexpr Lumos::u32 WARMUP = 120;
    static constexpr Lumos::u32 CAPTURE = 600;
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
    Lumos::u32 progress();
    std::string resulRow(Lumos::u32 allocations);
private:
    State m_state = State::Idle;
    Lumos::u32 m_frame = 0;
    Lumos::u32 m_instances = 0;
    std::vector<Lumos::f32> m_cpu;
    std::vector<Lumos::f32> m_gpuframe;
    std::vector<Lumos::f32> m_gpuscene;
};
