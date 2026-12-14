#include "framestats.h"

namespace Lumos
{
    void FrameStats::push(const FrameSample& sample)
    {
        for (size_t i = 0; i < CPUSLOTCOUNT; ++i) {
            m_history[i][m_head] = sample.ms[i];
        }
        m_lastsample = sample;
        m_head = (m_head + 1) % HISTORY;
        m_count = std::min(m_count + 1, HISTORY);
    }

    FrameStats::Summary FrameStats::summary(statSlot slot) const
    {
        //return empty for the first frame
        //otherwise there would be division by 0
        if (m_count == 0) {
            return {};
        }

        //copy samples into temporary array
        //calculate average and max
        std::array<float, HISTORY> tmp;
        const auto& history = m_history[static_cast<size_t>(slot)];
        std::copy_n(history.begin(), m_count, tmp.begin());
        const auto end = tmp.begin() + m_count;

        return summarize({tmp.data(), m_count});
    }

    const float* FrameStats::history(statSlot slot) const
    {
        return m_history[static_cast<size_t>(slot)].data();
    }

    int FrameStats::count() const
    {
        return static_cast<int>(m_count);
    }

    int FrameStats::oldest() const
    {
        return m_count < HISTORY ? 0 : static_cast<int>(m_head);
    }

    const FrameSample& FrameStats::last() const
    {
        return m_lastsample;
    }

} // namespace Lumos
