// The CPU governor (src/cpugov.cpp) against a simulated game on a made-up cpufreq folder (cpugov.sysfs): no handheld
// needed. Alternate heavy and light frames, as HeartGold does. At 1104 MHz a pair costs 29 ms of 33.43 ms (87%):
// leave room for file reads and scheduling jitter below the governor's 96% early step up. At 816 MHz a pair costs
// 35.7 ms, so the game falls behind and earns a strike. Run at twice DS speed to keep the test short.
//   bananads-cpugov-test <scratch dir> HeartGold.nds   (the last argument names the game, as bananads's does)
#include <pthread.h>
#include <sys/stat.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "config.h"
#include "cpugov.h"

using namespace bananads;

static int fails = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            fails++;                                                     \
        }                                                                \
    } while (0)

static void put(const std::string& path, const std::string& text) { std::ofstream(path) << text << "\n"; }
static std::string get(const std::string& path) {
    std::ifstream f(path);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
static long khz_now(const std::string& pol) { return atol(get(pol + "scaling_max_freq").c_str()); }

static long long mono_ns() {  // (busy for that long: a thread's CPU clock would be a system call per read)
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

// the kernel's thermal cap (kHz, 0: none): it lowers scaling_max_freq below what the governor wrote
static std::atomic<long> cap{0};

// the game: its frames on this thread, paced as the KMS frontend's emulator thread
static void game(const std::string& pol, GovFeed& feed, std::atomic<bool>& run) {
    pthread_setname_np(pthread_self(), "bds-emu");
    Pacer pace(feed, std::chrono::nanoseconds(16715180 / 2));
    bool heavy = true;
    long khz = 1992000;
    while (run) {
        if (long k = khz_now(pol); k > 0) khz = k;  // (0: read while the governor rewrote it)
        if (cap && khz > cap) khz = cap, put(pol + "scaling_max_freq", std::to_string(khz));
        const double ms = (heavy ? 6 + 12 * 1104000.0 / khz : 4 + 7 * 1104000.0 / khz) / 2;
        const long long end = mono_ns() + (long long)(ms * 1e6);
        while (mono_ns() < end) {}
        feed.frames++;
        pace.wait();
        heavy = !heavy;
    }
}

// one game session of `seconds` from the top clock, capped at `cap_khz` from `cap_at` s on: the clock it ended at, and
// the frames late in its last `quiet` s
struct Result { long khz, late; };
static Result session(const std::string& dir, const std::string& pol, long min_khz, double seconds, double quiet,
                      long cap_khz = 0, double cap_at = 0) {
    put(pol + "scaling_max_freq", "1992000");
    Config cfg;
    cfg.set("cpugov.sysfs", pol);
    cfg.set("cpugov.window_ms", "125");
    cfg.set("cpugov.dir", dir + "/memory");
    cfg.set("cpugov.min_khz", std::to_string(min_khz));
    GovFeed feed;
    feed.scale = 2;
    std::atomic<bool> run{true};
    std::thread th([&] { game(pol, feed, run); });
    cpugov_start(cfg, &feed);
    std::this_thread::sleep_for(std::chrono::duration<double>(cap_at));
    cap = cap_khz;
    std::this_thread::sleep_for(std::chrono::duration<double>(seconds - quiet - cap_at));
    const long before = feed.late;
    std::this_thread::sleep_for(std::chrono::duration<double>(quiet));
    const Result r{khz_now(pol), feed.late - before};
    cap = 0;
    cpugov_stop();
    run = false;
    th.join();
    fprintf(stderr, "[test] min %ld MHz: at %ld MHz after %.1f s, %ld late in the last %.1f s\n", min_khz / 1000,
            r.khz / 1000, seconds, r.late, quiet);
    CHECK(khz_now(pol) == 1992000);  // put back on exit
    return r;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: bananads-cpugov-test <scratch dir> <game>.nds\n");
        return 2;
    }
    const std::string dir = argv[1], pol = dir + "/cpufreq/policy0/";
    mkdir(dir.c_str(), 0755);
    mkdir((dir + "/cpufreq").c_str(), 0755);
    mkdir(pol.c_str(), 0755);
    put(pol + "scaling_governor", "performance");
    put(pol + "scaling_available_frequencies", "408000 600000 816000 1104000 1416000 1608000 1800000 1992000 ");
    put(pol + "cpuinfo_max_freq", "1992000");
    const std::string mem_file = dir + "/memory/" + argv[argc - 1] + ".2x";
    remove(mem_file.c_str());

    // from the top clock down to 1104 MHz (four steps of 5 s each here: DOWN_AFTER windows) and no lower: the floor
    Result r = session(dir, pol, 1104000, 26, 4);
    CHECK(r.khz == 1104000);
    CHECK(r.late == 0);
    // with 816 MHz allowed: it gets there, is late, goes back up and bans 816 MHz, remembered for the game
    r = session(dir, pol, 816000, 40, 4);
    CHECK(r.khz == 1104000);
    CHECK(r.late == 0);
    CHECK(get(mem_file).find("816000 ") == 0);
    // the next session: 816 MHz still banned from the start, so it settles at 1104 MHz without being late there
    r = session(dir, pol, 816000, 26, 8);
    CHECK(r.khz == 1104000);
    CHECK(r.late == 0);

    // the SoC warm, the cap at 1800 MHz: 816 MHz is below it, so its late frames are its own and ban it all the same
    remove(mem_file.c_str());
    r = session(dir, pol, 816000, 40, 4, 1800000, 0.5);
    CHECK(r.khz == 1104000);
    CHECK(r.late == 0);
    CHECK(get(mem_file).find("816000 ") == 0);
    // hot, the cap at 816 MHz once it settled at 1104: the late frames are the cap's, and no clock is banned for them
    remove(mem_file.c_str());
    r = session(dir, pol, 1104000, 36, 8, 816000, 26);
    CHECK(r.late > 0);
    CHECK(get(mem_file).empty());

    if (fails) {
        fprintf(stderr, "%d governor checks failed\n", fails);
        return 1;
    }
    fprintf(stderr, "the governor settles at 1104 MHz and never on a clock that can't keep up\n");
    return 0;
}
