// SHA3-256 (FIPS 202) file hasher, used to verify dependency downloads against the hashes
// published by upstream (sqlite.org publishes SHA3-256). Build tool only; not shipped.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static const std::uint64_t RC[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
    0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
    0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
    0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
    0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL};
static const int ROT[25] = {0, 1, 62, 28, 27, 36, 44, 6, 55, 20, 3, 10, 43, 25, 39, 41, 45, 15, 21, 8, 18, 2, 61, 56, 14};

static std::uint64_t rol(std::uint64_t x, int n) { return n ? (x << n) | (x >> (64 - n)) : x; }

static void keccakf(std::uint64_t s[25]) {
    for (int round = 0; round < 24; ++round) {
        std::uint64_t C[5], D[5], B[25];
        for (int x = 0; x < 5; ++x) C[x] = s[x] ^ s[x + 5] ^ s[x + 10] ^ s[x + 15] ^ s[x + 20];
        for (int x = 0; x < 5; ++x) D[x] = C[(x + 4) % 5] ^ rol(C[(x + 1) % 5], 1);
        for (int i = 0; i < 25; ++i) s[i] ^= D[i % 5];
        for (int x = 0; x < 5; ++x)
            for (int y = 0; y < 5; ++y) B[y + 5 * ((2 * x + 3 * y) % 5)] = rol(s[x + 5 * y], ROT[x + 5 * y]);
        for (int x = 0; x < 5; ++x)
            for (int y = 0; y < 5; ++y) s[x + 5 * y] = B[x + 5 * y] ^ (~B[(x + 1) % 5 + 5 * y] & B[(x + 2) % 5 + 5 * y]);
        s[0] ^= RC[round];
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: sha3sum <file>\n");
        return 2;
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 3;
    std::vector<unsigned char> data;
    unsigned char buf[65536];
    while (std::size_t n = std::fread(buf, 1, sizeof buf, f)) data.insert(data.end(), buf, buf + n);
    std::fclose(f);
    const std::size_t rate = 136;
    std::uint64_t s[25] = {};
    std::size_t off = 0;
    std::vector<unsigned char> block(rate);
    bool done = false;
    while (!done) {
        std::size_t take = data.size() - off < rate ? data.size() - off : rate;
        std::memset(block.data(), 0, rate);
        std::memcpy(block.data(), data.data() + off, take);
        off += take;
        if (take < rate) {
            block[take] ^= 0x06;
            block[rate - 1] ^= 0x80;
            done = true;
        }
        for (std::size_t i = 0; i < rate / 8; ++i) {
            std::uint64_t w = 0;
            for (int b = 7; b >= 0; --b) w = (w << 8) | block[i * 8 + b];
            s[i] ^= w;
        }
        keccakf(s);
    }
    for (int i = 0; i < 32; ++i) std::printf("%02x", static_cast<unsigned>((s[i / 8] >> (8 * (i % 8))) & 0xFF));
    std::printf("\n");
    return 0;
}
