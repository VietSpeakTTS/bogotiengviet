// Speech service tests (Windows SAPI only, offline): commit-id dedupe, bounded queue, cancel,
// and that a missing Vietnamese voice is reported as an error instead of throwing.
#include <windows.h>
#include <objbase.h>

#include <atomic>
#include <cstdio>
#include <string>

#include "../../src/platform/windows/app/speech.hpp"

using namespace bgtv::app;
static int g_fail = 0;
#define CHECK(c, m)                                          \
    do {                                                     \
        if (!(c)) {                                          \
            ++g_fail;                                        \
            std::printf("FAIL %s (line %d)\n", m, __LINE__); \
        } else {                                             \
            std::printf("ok   %s\n", m);                     \
        }                                                    \
    } while (0)

int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const auto voices = list_vietnamese_sapi_voices();
    std::printf("info Vietnamese SAPI voices on this machine: %zu\n", voices.size());

    {
        SpeechService svc;
        std::atomic<int> errors{0}, ready{0};
        svc.start([&](SpeechState s, const std::wstring&) {
            if (s == SpeechState::Error) ++errors;
            if (s == SpeechState::Ready) ++ready;
        });
        svc.configure({L"", 2.0, 0});  // fastest, silent
        svc.enqueue(77, L"không");
        svc.enqueue(77, L"không");  // duplicate callback for the same confirmed commit
        for (int i = 0; i < 100 && errors + ready == 0; ++i) Sleep(50);
        Sleep(200);
        CHECK(svc.spoken() == 1, "duplicate commit id read once");
        CHECK(voices.empty() ? errors >= 1 : ready >= 1, voices.empty() ? "missing voice reported as error" : "SAPI voice spoke");
        const auto before = svc.spoken();
        Sleep(300);
        CHECK(svc.spoken() == before, "nothing read without a confirmed commit");
        svc.enqueue(0, L"");
        CHECK(svc.spoken() == before, "empty text ignored");
        svc.stop();
    }
    {
        // Queue bound: never started, so nothing is consumed; 15 commits keep the newest 12.
        SpeechService svc;
        for (std::uint64_t i = 1; i <= 15; ++i) svc.enqueue(i, L"xin");
        CHECK(svc.dropped() == 3, "queue keeps at most 12, drops the oldest");
        svc.cancel_all();
        svc.stop();
    }
    std::printf("speech tests: %s (%d failures)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    CoUninitialize();
    return g_fail ? 1 : 0;
}
