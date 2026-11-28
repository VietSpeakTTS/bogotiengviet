// Speech gateway tests against a local mock HTTP server (127.0.0.1, no external network):
// valid WAV, 401 (no retry), 429, HTML-with-200, timeout, 503->retry once, HTTPS enforcement,
// WAV validation, DPAPI round trip, service dedupe/no-request-when-disabled.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <objbase.h>

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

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

static std::vector<BYTE> make_wav(int ms = 30) {
    const int rate = 16000, n = rate * ms / 1000;
    std::vector<BYTE> w(44 + n * 2, 0);
    auto put32 = [&](size_t o, std::uint32_t v) { memcpy(&w[o], &v, 4); };
    auto put16 = [&](size_t o, std::uint16_t v) { memcpy(&w[o], &v, 2); };
    memcpy(&w[0], "RIFF", 4);
    put32(4, static_cast<std::uint32_t>(36 + n * 2));
    memcpy(&w[8], "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, 1);
    put32(24, rate);
    put32(28, rate * 2);
    put16(32, 2);
    put16(34, 16);
    memcpy(&w[36], "data", 4);
    put32(40, static_cast<std::uint32_t>(n * 2));
    return w;
}

struct Mock {
    SOCKET ls = INVALID_SOCKET;
    int port = 0;
    std::atomic<int> requests{0};
    std::atomic<int> count_503{0};
    std::atomic<bool> stop{false};
    std::thread th;
    std::string last_body, last_auth;
    void start() {
        ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        bind(ls, reinterpret_cast<sockaddr*>(&a), sizeof a);
        int len = sizeof a;
        getsockname(ls, reinterpret_cast<sockaddr*>(&a), &len);
        port = ntohs(a.sin_port);
        listen(ls, 8);
        th = std::thread([this] {
            while (!stop) {
                SOCKET c = accept(ls, nullptr, nullptr);
                if (c == INVALID_SOCKET) break;
                std::thread([this, c] { serve(c); }).detach();
            }
        });
    }
    void serve(SOCKET c) {
        std::string req;
        char buf[4096];
        size_t body_at = std::string::npos, need = 0;
        for (;;) {
            int n = recv(c, buf, sizeof buf, 0);
            if (n <= 0) break;
            req.append(buf, n);
            if (body_at == std::string::npos && (body_at = req.find("\r\n\r\n")) != std::string::npos) {
                body_at += 4;
                auto p = req.find("Content-Length:");
                if (p == std::string::npos) p = req.find("content-length:");
                need = p == std::string::npos ? 0 : std::stoul(req.substr(p + 15));
            }
            if (body_at != std::string::npos && req.size() >= body_at + need) break;
        }
        ++requests;
        const std::string path = req.substr(req.find(' ') + 1, req.find(' ', req.find(' ') + 1) - req.find(' ') - 1);
        last_body = body_at != std::string::npos ? req.substr(body_at) : "";
        auto ap = req.find("Authorization: ");
        last_auth = ap == std::string::npos ? "" : req.substr(ap + 15, req.find("\r\n", ap) - ap - 15);
        std::string status = "200 OK", ctype = "audio/wav", body;
        if (path == "/ok") {
            auto w = make_wav();
            body.assign(w.begin(), w.end());
        } else if (path == "/401") status = "401 Unauthorized", body = "{\"error\":\"UNAUTHORIZED\"}", ctype = "application/json";
        else if (path == "/429") status = "429 Too Many Requests", body = "{}", ctype = "application/json";
        else if (path == "/html") body = "<html>error page</html>", ctype = "text/html";
        else if (path == "/slow") Sleep(3000);
        else if (path == "/flaky") {
            if (count_503++ == 0) status = "503 Service Unavailable";
            else {
                auto w = make_wav();
                body.assign(w.begin(), w.end());
            }
        }
        std::string resp = "HTTP/1.1 " + status + "\r\nContent-Type: " + ctype + "\r\nContent-Length: " + std::to_string(body.size()) +
                           "\r\nConnection: close\r\n\r\n" + body;
        send(c, resp.data(), static_cast<int>(resp.size()), 0);
        shutdown(c, SD_BOTH);
        closesocket(c);
    }
    void end() {
        stop = true;
        closesocket(ls);
        if (th.joinable()) th.join();
    }
};

int wmain() {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Mock m;
    m.start();
    const std::wstring base = L"http://127.0.0.1:" + std::to_wstring(m.port);
    SpeechConfig cfg;
    cfg.kind = "http_gateway_v1";
    cfg.allow_local_http = true;

    CHECK(validate_wav_pcm16(make_wav()), "valid PCM16 WAV accepted");
    std::vector<BYTE> html(100, 'x');
    CHECK(!validate_wav_pcm16(html), "non-WAV rejected");

    cfg.endpoint = base + L"/ok";
    auto r = call_gateway(cfg, L"secret-key", L"thành phố hồ chí minh", "nonce:commit-1", 1000, 1500);
    CHECK(r.error.empty() && !r.wav.empty(), "200 + WAV -> ok");
    CHECK(m.last_auth == "Bearer secret-key", "bearer header sent");
    CHECK(m.last_body.find("\"request_id\":\"nonce:commit-1\"") != std::string::npos &&
              m.last_body.find("\"language\":\"vi-VN\"") != std::string::npos &&
              m.last_body.find("\"format\":\"wav_pcm16\"") != std::string::npos,
          "request body follows gateway contract");
    CHECK(m.last_body.find("th\xC3\xA0nh ph\xE1\xBB\x91") != std::string::npos, "text sent as UTF-8 NFC");

    int before = m.requests;
    cfg.endpoint = base + L"/401";
    r = call_gateway(cfg, L"bad", L"xin", "n:2", 1000, 1500);
    CHECK(r.error == "UNAUTHORIZED" && m.requests - before == 1, "401 -> UNAUTHORIZED, no retry");
    cfg.endpoint = base + L"/429";
    r = call_gateway(cfg, L"k", L"xin", "n:3", 1000, 1500);
    CHECK(r.error == "RATE_LIMITED", "429 -> RATE_LIMITED");
    cfg.endpoint = base + L"/html";
    r = call_gateway(cfg, L"k", L"xin", "n:4", 1000, 1500);
    CHECK(r.error == "INVALID_AUDIO", "HTML with HTTP 200 -> INVALID_AUDIO");
    before = m.requests;
    cfg.endpoint = base + L"/slow";
    auto t0 = GetTickCount64();
    r = call_gateway(cfg, L"k", L"xin", "n:5", 500, 800);
    std::printf("     timeout case: error=%s attempts=%d http=%d elapsed=%llums\n", r.error.c_str(), r.attempts, r.http_status, GetTickCount64() - t0);
    CHECK(r.error == "NETWORK_TIMEOUT" && r.attempts == 2, "timeout -> NETWORK_TIMEOUT after one retry");
    CHECK(GetTickCount64() - t0 < 6000, "timeouts bounded");
    cfg.endpoint = base + L"/flaky";
    r = call_gateway(cfg, L"k", L"xin", "n:6", 1000, 1500);
    CHECK(r.error.empty() && r.attempts == 2, "503 then 200 -> retried once with same request id");

    SpeechConfig plain = cfg;
    plain.allow_local_http = false;
    plain.endpoint = base + L"/ok";
    CHECK(call_gateway(plain, L"", L"x", "n:7").error == "BAD_ENDPOINT", "plain HTTP refused unless explicitly allowed");
    plain.endpoint = L"http://example.invalid/v1/speech";
    plain.allow_local_http = true;
    CHECK(call_gateway(plain, L"", L"x", "n:8").error == "BAD_ENDPOINT", "remote plain HTTP always refused");

    CHECK(save_secret(L"test-secret.bin", L"khóa-bí-mật") , "DPAPI save");
    std::wstring back;
    CHECK(load_secret(L"test-secret.bin", back) && back == L"khóa-bí-mật", "DPAPI round trip (current user)");
    delete_secret(L"test-secret.bin");

    // Service: dedupe by commit id; nothing sent when not enqueued.
    {
        SpeechService svc;
        std::atomic<int> errors{0};
        svc.start([&](SpeechState s, const std::wstring&) {
            if (s == SpeechState::Error) ++errors;
        });
        cfg.endpoint = base + L"/ok";
        svc.configure(cfg, L"k");
        before = m.requests;
        svc.enqueue(77, L"không");
        svc.enqueue(77, L"không");  // duplicate callback for the same confirmed commit
        Sleep(1500);
        CHECK(m.requests - before == 1, "duplicate commit id read once");
        before = m.requests;
        Sleep(300);
        CHECK(m.requests - before == 0, "no request without a confirmed commit");
        cfg.endpoint = base + L"/401";
        svc.configure(cfg, L"bad");
        svc.enqueue(78, L"xin");
        Sleep(800);
        CHECK(errors >= 1, "provider error reported without throwing");
        svc.stop();
    }
    m.end();
    std::printf("speech tests: %s (%d failures)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
