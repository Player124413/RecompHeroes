// Android side of the platform layer. See platform.h.
//
// bionic does NOT implement ucontext (getcontext/makecontext/swapcontext are
// glibc-only), so fibers are implemented with plain inline assembly (save/restore
// of the callee-saved registers + stack pointer). Guest memory / clocks / threads
// are standard Linux-like bionic.
// Differences from Linux:
//  - bionic has no iconv(3); SDL3's iconv shim (SDL_iconv_*) is used instead.
//  - There is no meaningful /proc/self/exe for a .so loaded by the app. All paths
//    (installation, saves, cache, ini) live in the private app directory returned by
//    SDL_GetPrefPath("RecompHeroes", "Sonic Heroes") — everything the runtime writes
//    stays in the app's sandbox; everything it reads (game/) is expected there too.
//  - The in-app disc installer is not ported yet (needs nod on Android or an SAF-based
//    exporter); RunInstaller reports it instead of crashing. Workaround until then:
//    export game/ on a PC (tools/shexport or the desktop launcher) and copy it into
//    the app private dir (adb). See docs/android_local_build.md.
#include "platform.h"
#include "runtime.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_messagebox.h>

#include <pthread.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

namespace sh::plat {

void* Reserve(size_t size) {
    void* p = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}
bool Commit(void* p, size_t size) { return mprotect(p, size, PROT_READ | PROT_WRITE) == 0; }

// ---- Fibers: context switch on an mmap'd stack with a guard page below it.
namespace {
struct Fiber {
    uintptr_t sp = 0;
    void* stack = nullptr;
    size_t stack_size = 0;
    void (*entry)(void*) = nullptr;
    void* param = nullptr;
};
thread_local Fiber* t_current = nullptr;
constexpr size_t kGuard = 64 * 1024;
#if defined(__aarch64__)
constexpr uintptr_t kFrameRegs = 12;  // x19-x28, x29 (fp), x30 (lr)
#elif defined(__x86_64__)
constexpr uintptr_t kFrameRegs = 6;   // rbp, rbx, r12-r15
#else
#error "Fibers are implemented for aarch64 and x86_64 only"
#endif

void sh_fiber_trampoline() {
    Fiber* f = t_current;
    if (f && f->entry)
        f->entry(f->param);
    std::abort();  // fiber entries never return
}

// sh_fiber_switch(&from->sp, to->sp): saves the callee-saved registers and the stack
// pointer of the current fiber, switches to the saved stack pointer of `to`, restores
// its callee-saved registers and returns into it.
#if defined(__aarch64__)
__attribute__((naked)) static void sh_fiber_switch(uintptr_t* on_from, uintptr_t to_sp) {
    __asm__ volatile(
        "sub sp, sp, #96\n\t"
        "stp x19, x20, [sp, #0]\n\t"
        "stp x21, x22, [sp, #16]\n\t"
        "stp x23, x24, [sp, #32]\n\t"
        "stp x25, x26, [sp, #48]\n\t"
        "stp x27, x28, [sp, #64]\n\t"
        "stp x29, x30, [sp, #80]\n\t"
        "mov x9, sp\n\t"
        "str x9, [x0]\n\t"
        "mov sp, x1\n\t"
        "ldp x29, x30, [sp, #80]\n\t"
        "ldp x27, x28, [sp, #64]\n\t"
        "ldp x25, x26, [sp, #48]\n\t"
        "ldp x23, x24, [sp, #32]\n\t"
        "ldp x21, x22, [sp, #16]\n\t"
        "ldp x19, x20, [sp, #0]\n\t"
        "add sp, sp, #96\n\t"
        "ret\n\t");
}
#elif defined(__x86_64__)
__attribute__((naked)) static void sh_fiber_switch(uintptr_t* on_from, uintptr_t to_sp) {
    __asm__ volatile(
        "pushq %rbp\n\t"
        "pushq %rbx\n\t"
        "pushq %r12\n\t"
        "pushq %r13\n\t"
        "pushq %r14\n\t"
        "pushq %r15\n\t"
        "movq %rsp, (%rdi)\n\t"
        "movq %rsi, %rsp\n\t"
        "popq %r15\n\t"
        "popq %r14\n\t"
        "popq %r13\n\t"
        "popq %r12\n\t"
        "popq %rbx\n\t"
        "popq %rbp\n\t"
        "ret\n\t");
}
#endif
}  // namespace

void* FiberFromThread() {
    auto* f = new Fiber();
    t_current = f;
    return f;
}

void* FiberCreate(size_t stack_size, void (*entry)(void*), void* param) {
    auto* f = new Fiber();
    f->stack_size = stack_size + kGuard;
    f->stack = mmap(nullptr, f->stack_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE,
                    -1, 0);
    if (f->stack == MAP_FAILED) {
        delete f;
        return nullptr;
    }
    mprotect(f->stack, kGuard, PROT_NONE);
    f->entry = entry;
    f->param = param;
    // Build the initial stack image: a slot holding the trampoline address (popped
    // by `ret` after the callee-saved registers are restored) plus dummy slots.
    uintptr_t* top = reinterpret_cast<uintptr_t*>(static_cast<char*>(f->stack) + f->stack_size);
    *--top = reinterpret_cast<uintptr_t>(&sh_fiber_trampoline);
    top -= kFrameRegs;
    f->sp = reinterpret_cast<uintptr_t>(top);
    return f;
}

void FiberSwitch(void* fiber) {
    Fiber* from = t_current;
    Fiber* to = static_cast<Fiber*>(fiber);
    t_current = to;
    sh_fiber_switch(&from->sp, to->sp);
}

void FiberDelete(void* fiber) {
    Fiber* f = static_cast<Fiber*>(fiber);
    if (f->stack)
        munmap(f->stack, f->stack_size);
    delete f;
}

// ---- Clock and idle.
uint64_t Ticks() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
uint64_t TickFreq() { return 1000000000ull; }

namespace {
std::mutex g_idle_mutex;
std::condition_variable g_idle_cv;
bool g_idle_wake = false;
}  // namespace

void IdleWait(uint64_t ns) {
    std::unique_lock lk(g_idle_mutex);
    g_idle_cv.wait_for(lk, std::chrono::nanoseconds(ns), [] { return g_idle_wake; });
    g_idle_wake = false;
}
void IdleWake() {
    {
        std::lock_guard lk(g_idle_mutex);
        g_idle_wake = true;
    }
    g_idle_cv.notify_one();
}

// ---- Threads.
void StartThread(const char* name, void (*fn)(void*), void* arg) {
    std::string n = name ? name : "";
    std::thread([n, fn, arg] {
        if (!n.empty())
            SetThreadName(n.c_str());
        fn(arg);
    }).detach();
}
void SetThreadName(const char* name) {
    char buf[16];  // Linux limit: 15 chars + NUL
    std::strncpy(buf, name, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    pthread_setname_np(pthread_self(), buf);
}
void SleepMs(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void TimerResolution1ms() {}
unsigned long ThreadId() { return (unsigned long)gettid(); }

// ---- Files and environment.
namespace {
std::filesystem::path PrefPath() {
    // SDL_GetPrefPath creates the directory if needed; SDL3 returns a malloc'd string.
    char* p = SDL_GetPrefPath("RecompHeroes", "Sonic Heroes");
    if (!p)
        return {};
    std::filesystem::path r = p;
    SDL_free(p);
    return r;
}
}  // namespace

std::filesystem::path ExeDir() { return PrefPath(); }
std::filesystem::path ResourceDir() { return PrefPath(); }
std::filesystem::path UserDataDir() { return PrefPath(); }
FILE* Fopen(const std::filesystem::path& p, const char* mode) { return std::fopen(p.c_str(), mode); }
bool HasEnv(const char* name) { return std::getenv(name) != nullptr; }
std::filesystem::path PathFromUtf8(const std::string& s) { return std::filesystem::path(s); }

// Shift-JIS / CP932 FST names -> UTF-8. SDL_iconv_string performs conversion in one
// pass and returns NULL on failure (or returns the input unchanged when encoding is
// unsupported) — in that case keep the raw bytes, which still round-trips ASCII names.
std::filesystem::path FstName(const std::string& name) {
    bool ascii = true;
    for (unsigned char c : name)
        ascii &= c < 0x80;
    if (ascii)
        return std::filesystem::path(name);
    auto convert = [&](const char* from) {
        char* out = SDL_iconv_string("UTF-8", from, name.data(), name.size());
        if (!out)
            return std::filesystem::path();
        std::filesystem::path r(out);
        SDL_free(out);
        return r;
    };
    if (auto p = convert("CP932"); !p.empty())
        return p;
    if (auto p = convert("SHIFT_JIS"); !p.empty())
        return p;
    return std::filesystem::path(name);
}

namespace {
std::vector<std::string> g_args;
}
const std::vector<std::string>& Args() { return g_args; }
void SetArgs(int argc, char** argv) {
    g_args.clear();
    for (int i = 0; i < argc; i++)
        g_args.emplace_back(argv[i] ? argv[i] : "");
}

// ---- Errors.
void ErrorBox(const char* title, const char* message) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, message, nullptr);
}
void DebugOut(const char*) {}
void ExitNow(int code) { _exit(code); }

}  // namespace sh::plat

// ---- Android stubs for the pieces that need the disc image / desktop UI.
namespace sh {

bool RunInstaller(const std::filesystem::path& game_dir) {
    (void)game_dir;
    // Logged unconditionally: when this path is hit the process exits right after,
    // and the only way to see WHY on a phone without adb is the (external) log.
    Log("android: game data not found under '%s/game' (need sys/main.dol); nothing to launch yet",
        game_dir.string().c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Sonic Heroes",
                             "The game is not installed yet. Export game/ on a PC (tools/shexport or "
                             "the desktop launcher), then push it into the app's files directory, e.g.:\n\n"
                             "adb push game /data/local/tmp/game\n"
                             "adb shell run-as com.recompheroes.sonic sh -c 'mkdir -p files && rm -rf files/game && cp -r /data/local/tmp/game files/game'\n"
                             "adb shell rm -rf /data/local/tmp/game\n\n"
                             "(debug builds only). See docs/android_local_build.md.",
                             nullptr);
    return false;
}

void EnsureLinuxShortcuts() {}

int UpdateWindow(const std::string& version, const std::string& page_url, UpdateApply apply, bool preview) {
    (void)version;
    (void)page_url;
    (void)apply;
    (void)preview;
    return 1;  // "no" — same as dismissing the update dialog
}

}  // namespace sh
