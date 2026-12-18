// Standalone check of the scalar AES backend against the FIPS-197 vector.
#include <cstdio>
#include <cstring>
#include <cstdint>

#include "aes.hpp"

using namespace faest;

static int hexcmp(const uint8_t* a, const uint8_t* b, int n, const char* why)
{
    int bad = 0;
    for (int i = 0; i < n; ++i)
        if (a[i] != b[i]) { bad = 1; break; }
    if (bad)
    {
        printf("FAIL %s: got ", why);
        for (int i = 0; i < n; ++i) printf("%02x", a[i]);
        printf(" want ");
        for (int i = 0; i < n; ++i) printf("%02x", b[i]);
        printf("\n");
        return 0;
    }
    printf("ok %s\n", why);
    return 1;
}

int main()
{
    // FIPS-197 Appendix B (AES-128)
    uint8_t key[16] = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,
                       0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
    uint8_t pt[16]  = {0x32,0x43,0xf6,0xa8,0x88,0x5a,0x30,0x8d,
                       0x31,0x31,0x98,0xa2,0xe0,0x37,0x07,0x34};
    uint8_t ct[16]  = {0x39,0x25,0x84,0x1d,0x02,0xdc,0x09,0xfb,
                       0xdc,0x11,0x85,0x97,0x19,0x6a,0x0b,0x32};

    aes_round_keys<secpar::s128> rk;
    aes_keygen<secpar::s128>(&rk, block128::load(key));

    // Walk rounds using aes_round_function to reproduce full encryption:
    // round 0: AddRoundKey only; 1..9: enc; 10: enclast
    block128 st = block128::load(pt) ^ rk.keys[0];
    for (size_t r = 1; r < AES_ROUNDS<secpar::s128>; ++r)
    {
        block128 after;
        aes_round_function<secpar::s128>(&rk, &st, &after, r);
        // aes_round_function does: after_sbox then state = aesenc(state, rk->keys[round])
        // Note it starts from `state` (not after_sbox) - that is the same as aesenc.
    }
    // Now final round via round = AES_ROUNDS
    {
        block128 after;
        aes_round_function<secpar::s128>(&rk, &st, &after, AES_ROUNDS<secpar::s128>);
    }
    uint8_t out[16];
    st.store(out);
    int ok = hexcmp(out, ct, 16, "FIPS-197 Appendix B AES-128 encrypt");

    // Key schedule check: the last round key of the FIPS vector is
    // d014f9a8c9ee2589e13f0cc8b6630ca6
    uint8_t lastk[16];
    rk.keys[10].store(lastk);
    uint8_t want_last[16] = {0xd0,0x14,0xf9,0xa8,0xc9,0xee,0x25,0x89,
                             0xe1,0x3f,0x0c,0xc8,0xb6,0x63,0x0c,0xa6};
    ok &= hexcmp(lastk, want_last, 16, "AES-128 last round key");
    return ok ? 0 : 1;
}
