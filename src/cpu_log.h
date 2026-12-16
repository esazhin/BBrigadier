// cpu_log.h - MPC build only: how long process() takes, written to excitebbd-cpu.txt in the plugin's own folder
// (fetch it with `python3 tools/mpc_remote.py <ip> export ExciteBBD --out <dir>` from the SDK). One line per 5 s:
// the preset last chosen, cards sounding at the peak, average and worst block as % of the block's real time.
// As Sixteen04 does it: the audio thread only reads a clock and adds to atomics; a worker thread of our own does the
// formatting and the file I/O (append every 5 s, started afresh on load and past 1 MB).
// SPDX-License-Identifier: MIT
#pragma once
#include "mpc_plugin.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>

namespace excite
{

class CpuLog
{
public:
    using clock = std::chrono::steady_clock;
    ~CpuLog() { stop(); }

    // from prepare() (not the audio thread): starts the worker once. status() gives the line's text (preset, voices)
    // ui(peak per mille since the last call) runs on the worker every 100 ms (the MPC skin's notice and load tube)
    void start(std::function<std::string()> status, std::function<void(int)> ui = {})
    {
        if (worker_.joinable()) return;
        path_ = mpc::pluginFolder().empty() ? std::string() : mpc::pluginFolder() + "/excitebbd-cpu.txt";
        if (path_.empty()) return;
        status_ = std::move(status);
        ui_ = std::move(ui);
        worker_ = std::thread([this] { run(); });
    }
    void stop()
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
    }

    // audio thread: around process()
    clock::time_point begin() const { return clock::now(); }
    void end(clock::time_point t0, int frames, double sr, int voices)
    {
        if (frames <= 0 || sr <= 0.0) return;
        const long long us = (long long)std::chrono::duration_cast<std::chrono::microseconds>(clock::now() - t0).count();
        const long long blk = (long long)(1e6 * frames / sr);
        us_.fetch_add(us, std::memory_order_relaxed);
        blk_.fetch_add(blk, std::memory_order_relaxed);
        const int pm = blk > 0 ? (int)(1000 * us / blk) : 0;           // per mille of this block
        int was = peak_.load(std::memory_order_relaxed);
        while (pm > was && !peak_.compare_exchange_weak(was, pm, std::memory_order_relaxed)) {}
        int wu = peakUi_.load(std::memory_order_relaxed);
        while (pm > wu && !peakUi_.compare_exchange_weak(wu, pm, std::memory_order_relaxed)) {}
        int vw = voices_.load(std::memory_order_relaxed);
        while (voices > vw && !voices_.compare_exchange_weak(vw, voices, std::memory_order_relaxed)) {}
        frames_.store(frames, std::memory_order_relaxed);
        sr_.store(sr, std::memory_order_relaxed);
    }

private:
    void run()
    {
        const auto started = clock::now();
        long bytes = 0; bool fresh = true;
        while (!quit_.load())
        {
            for (int k = 0; k < 50 && !quit_.load(); ++k)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (ui_) ui_(peakUi_.exchange(0, std::memory_order_relaxed));
            }
            if (quit_.load()) break;
            const long long us = us_.exchange(0), blk = blk_.exchange(0);
            const int pk = peak_.exchange(0), vo = voices_.exchange(0);
            if (blk <= 0) continue;                                     // nothing processed (no line)
            const long long secs = (long long)std::chrono::duration_cast<std::chrono::seconds>(clock::now() - started).count();
            char line[300];
            std::snprintf(line, sizeof line, "%6llds  %-40s cards %2d  avg %5.1f%%  peak %5.1f%%  block %d @%.0f",
                          secs, status_ ? status_().c_str() : "", vo, 100.0 * (double)us / (double)blk, pk / 10.0,
                          frames_.load(), sr_.load());
            const bool restart = fresh || bytes > 1024L * 1024;
            if (FILE* f = std::fopen(path_.c_str(), restart ? "w" : "a"))
            {
                if (restart) bytes = std::fprintf(f, "BBrigadier CPU log: process() time / the block's real time, per 5 s (avg = mean, peak = worst block).\n"
                                                     "cards = maximum simultaneous voice cards in the interval (both lanes, up to 32).\n");
                bytes += std::fprintf(f, "%s\n", line);
                std::fclose(f); fresh = false;
            }
        }
    }

    std::string path_;
    std::function<std::string()> status_;
    std::function<void(int)> ui_;
    std::thread worker_;
    std::atomic<bool> quit_{ false };
    std::atomic<long long> us_{ 0 }, blk_{ 0 };
    std::atomic<int> peak_{ 0 }, peakUi_{ 0 }, voices_{ 0 }, frames_{ 0 };
    std::atomic<double> sr_{ 0.0 };
};

} // namespace excite
