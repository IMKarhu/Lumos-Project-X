#include "editorbenchmark.h"
#include <format>

void Benchmark::start()
{
    m_state = Benchmark::State::Warmup;
    m_frame = 0;
    m_cpu.clear();
    m_gpuframe.clear();
    m_gpuscene.clear();
}

void Benchmark::push(const Lumos::FrameSample& sample, bool gpuvalid)
{
    if (m_state == Benchmark::State::Warmup && ++m_frame >= Benchmark::WARMUP) {
        m_state = Benchmark::State::Capture;
        m_frame = 0;
        return;
    }
    if (m_state != Benchmark::State::Capture) {
        return;
    }
    m_cpu.push_back(sample[Lumos::statSlot::Work]);
    if (gpuvalid) {
        m_gpuframe.push_back(sample[Lumos::statSlot::GpuFrame]);
        m_gpuscene.push_back(sample[Lumos::statSlot::GpuScene]);
    }
    m_instances = sample.instances;
    if (++m_frame >= CAPTURE) {
        m_state = Benchmark::State::Done;
    }
}

Benchmark::State Benchmark::state()
{
    return m_state;
}

Lumos::u32 Benchmark::progress()
{
    return m_frame;
}

std::string Benchmark::resulRow(Lumos::u32 allocations)
{
    const auto cpu = Lumos::summarize(m_cpu);
    const auto gpuframe = Lumos::summarize(m_gpuframe);
    const auto gpuscene = Lumos::summarize(m_gpuscene);
    return std::format("instaces {} | CPU work {:.2f} / {:.2f} | GPU frame {:.3f} / {:.3f} |"
            "GPU scene {:.3f} / {:.3f} | allocations {}",
            m_instances, cpu.avg, cpu.p99, gpuframe.avg, gpuframe.p99, gpuscene.avg, gpuscene.p99, allocations);
}
