#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <print>
#include <string>
#include <string_view>
#include <vector>

/*
 * Minimal benchmark harness.
 * - setup runs outside the timed region, the body is timed
 * - 1 warm-up run, then N timed repeats; reports median and min
 * - results are per operation (ns/op), "ops" is passed by the benchmark
 */
namespace bench
{
    // keeps the compiler from optimizing away a value the benchmark computed
    template<typename T>
    inline void doNotOptimize(const T& value)
    {
#if defined(__GNUC__) || defined(__clang__)
        asm volatile("" : : "g"(&value) : "memory");
#else
        static volatile const void* sink;
        sink = &value;
#endif
    }

    struct Options
    {
        bool csv = false;
        std::string filter;
        int repeats = 15;
        int largerepeats = 5; // used when the world has 1M+ entities, setup gets slow
    };

    inline Options& options()
    {
        static Options opts;
        return opts;
    }

    inline void parseArgs(int argc, char** argv)
    {
        Options& opts = options();
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--csv") {
                opts.csv = true;
            } else if (arg == "--filter" && i + 1 < argc) {
                opts.filter = argv[++i];
            } else if (arg == "--repeats" && i + 1 < argc) {
                opts.repeats = std::max(1, std::atoi(argv[++i]));
                opts.largerepeats = std::min(opts.largerepeats, opts.repeats);
            } else {
                std::println("usage: {} [--csv] [--filter <substring>] [--repeats <n>]", argv[0]);
                std::exit(arg == "--help" ? 0 : 1);
            }
        }
    }

    inline void printHeader()
    {
#ifndef NDEBUG
        std::println(stderr, "WARNING: NDEBUG is not defined, this is not an optimized build. "
                             "Configure with -DCMAKE_BUILD_TYPE=Release for meaningful numbers.");
#endif
        if (options().csv) {
            std::println("benchmark,entities,ops,median_ms,min_ms,median_ns_per_op");
        } else {
            std::println("{:<38} {:>9} {:>9} {:>11} {:>11} {:>10}",
                         "benchmark", "entities", "ops", "median ms", "min ms", "ns/op");
            std::println("{}", std::string(93, '-'));
        }
    }

    inline bool selected(std::string_view name)
    {
        return options().filter.empty() || name.find(options().filter) != std::string_view::npos;
    }

    inline void report(std::string_view name, size_t entities, size_t ops, std::vector<double>& times)
    {
        std::ranges::sort(times);
        const double median = times[times.size() / 2];
        const double min = times.front();
        const double nsperop = median * 1e6 / static_cast<double>(std::max<size_t>(ops, 1));
        if (options().csv) {
            // quoted: names like each<Pos,Vel> contain commas
            std::println("\"{}\",{},{},{:.4f},{:.4f},{:.2f}", name, entities, ops, median, min, nsperop);
        } else {
            std::println("{:<38} {:>9} {:>9} {:>11.3f} {:>11.3f} {:>10.2f}", name, entities, ops, median, min, nsperop);
        }
    }

    inline int repeatsFor(size_t entities)
    {
        return entities >= 1'000'000 ? options().largerepeats : options().repeats;
    }

    /*
     * For benchmarks that mutate the world: setup() builds a fresh state every repeat,
     * body(state) is timed. The state is destroyed outside the timed region.
     */
    template<typename Setup, typename Body>
    void run(std::string_view name, size_t entities, size_t ops, Setup&& setup, Body&& body)
    {
        if (!selected(name)) {
            return;
        }
        const int repeats = repeatsFor(entities);
        std::vector<double> times;
        times.reserve(repeats);
        for (int r = -1; r < repeats; ++r) {
            auto state = setup();
            const auto start = std::chrono::steady_clock::now();
            body(state);
            const auto end = std::chrono::steady_clock::now();
            doNotOptimize(state);
            if (r >= 0) {
                times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
            }
        }
        report(name, entities, ops, times);
    }

    /*
     * For read-only (or idempotent) benchmarks: the state is built once by the caller and reused.
     */
    template<typename State, typename Body>
    void runShared(std::string_view name, size_t entities, size_t ops, State& state, Body&& body)
    {
        if (!selected(name)) {
            return;
        }
        const int repeats = repeatsFor(entities);
        std::vector<double> times;
        times.reserve(repeats);
        for (int r = -1; r < repeats; ++r) {
            const auto start = std::chrono::steady_clock::now();
            body(state);
            const auto end = std::chrono::steady_clock::now();
            doNotOptimize(state);
            if (r >= 0) {
                times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
            }
        }
        report(name, entities, ops, times);
    }
} // namespace bench
