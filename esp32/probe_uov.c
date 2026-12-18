/*
 * ESP32-S3 timing probe for the UOV (ov-Ip-pkc) half of Cashu NUT-501.
 *
 * Measures, on the live device:
 *   - expand_pk: compressed 46,591-byte public key -> expanded map
 *   - ov_publicmap_ct: public map evaluation (issuance verification)
 *   - ov_derive_preimage (mint-side signing, needs sk_t)
 *   - keccak p800 rounds used for B_pq and signing target
 *
 * Not a full NUT-501 prover: the VOLEitH proof path needs a scalar
 * faest backend that does not exist for Xtensa yet.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"

#include "params.h"
#include "api.h"
#include "ov.h"
#include "ov_keypair.h"

/* pqov symbols are namespaced by the build flags; declare the mangled names. */
extern void pqov_uov_Ip_pkc_ref_ov_publicmap_ct(unsigned char* z, const unsigned char* pk,
                                                const unsigned char* w);
extern int pqov_uov_Ip_pkc_ref_ov_derive_preimage(uint8_t* preimage, const void* sk,
                                                  const uint8_t* target);
extern int pqov_uov_Ip_pkc_ref_generate_keypair_pkc(void* cpk, void* sk,
                                                    const unsigned char* sk_seed);
extern int pqov_uov_Ip_pkc_ref_expand_pk(void* pk, const void* cpk);

#include "esp_random.h"
/* pqov expects the application to supply randombytes(); use the hardware RNG. */
void pqov_uov_Ip_pkc_ref_randombytes(unsigned char* x, unsigned long long xlen) {
    esp_fill_random(x, (size_t)xlen);
}

static uint64_t now_us(void) { return (uint64_t)esp_timer_get_time(); }

static size_t free_heap(void) { return (size_t)esp_get_free_heap_size(); }

static void hex_head(const char* label, const uint8_t* p, size_t n) {
    printf("%s: ", label);
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
    printf("\n");
}

void app_main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("{\n");
    printf("  \"probe\": \"nut501_uov_esp32s3\",\n");
    printf("  \"chip\": \"%s\",\n", CONFIG_IDF_TARGET);
    printf("  \"free_heap_start\": %u,\n", (unsigned)free_heap());

    const size_t cpk_bytes = sizeof(cpk_t);
    const size_t sk_bytes = sizeof(sk_t);
    const size_t pk_expanded = (size_t)_PK_P1_BYTE + _PK_P2_BYTE + _PK_P3_BYTE;
    printf("  \"sizes\": {\"cpk\": %u, \"sk\": %u, \"expanded_pk\": %u, \"sig\": %u},\n",
           (unsigned)cpk_bytes, (unsigned)sk_bytes, (unsigned)pk_expanded,
           (unsigned)OV_SIGNATUREBYTES);

    /* Big buffers in PSRAM where available. */
    cpk_t* cpk = (cpk_t*)heap_caps_malloc(cpk_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    sk_t* sk = (sk_t*)heap_caps_malloc(sk_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    pk_t* pk = (pk_t*)heap_caps_malloc(pk_expanded, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t* sig = (uint8_t*)heap_caps_malloc((size_t)_PUB_N, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t* target = (uint8_t*)heap_caps_malloc((size_t)_PUB_M, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    printf("  \"alloc_ok\": %d,\n", cpk && sk && pk && sig && target);
    if (!cpk || !sk || !pk || !sig || !target) { printf("}\n"); return; }

    uint8_t seed[32];
    for (int i = 0; i < 32; i++) seed[i] = (uint8_t)(0x11 + i * 7);

    uint64_t t0 = now_us();
    int rc = pqov_uov_Ip_pkc_ref_generate_keypair_pkc(cpk, sk, seed);
    uint64_t t_keygen = now_us() - t0;
    printf("  \"keygen_rc\": %d, \"keygen_us\": %llu,\n", rc, (unsigned long long)t_keygen);
    printf("  \"free_heap_after_keygen\": %u,\n", (unsigned)free_heap());

    t0 = now_us();
    rc = pqov_uov_Ip_pkc_ref_expand_pk(pk, cpk);
    uint64_t t_expand = now_us() - t0;
    printf("  \"expand_rc\": %d, \"expand_us\": %llu,\n", rc, (unsigned long long)t_expand);

    /* Sign: derive a preimage for a fixed target. */
    memset(target, 0x42, (size_t)_PUB_M);
    t0 = now_us();
    rc = pqov_uov_Ip_pkc_ref_ov_derive_preimage(sig, sk, target);
    uint64_t t_sign = now_us() - t0;
    printf("  \"derive_preimage_rc\": %d, \"derive_preimage_us\": %llu, sig_head_hex\": \"",
           rc, (unsigned long long)t_sign);
    for (int i = 0; i < 8; i++) printf("%02x", sig[i]);
    printf("\",\n");

    /* Verify: evaluate the public map at the preimage. */
    uint8_t out[64];
    memset(out, 0, sizeof out);
    t0 = now_us();
    pqov_uov_Ip_pkc_ref_ov_publicmap_ct(out, (const unsigned char*)pk, sig);
    uint64_t t_verify = now_us() - t0;
    printf("  \"publicmap_us\": %llu, \"verify_matches_target\": %d,\n",
           (unsigned long long)t_verify, memcmp(out, target, (size_t)_PUB_M) == 0);

    /* Repeat verify a few times for a stable number. */
    uint64_t best = 0;
    for (int i = 0; i < 3; i++) {
        t0 = now_us();
        pqov_uov_Ip_pkc_ref_ov_publicmap_ct(out, (const unsigned char*)pk, sig);
        uint64_t d = now_us() - t0;
        if (best == 0 || d < best) best = d;
    }
    printf("  \"publicmap_us_best3\": %llu,\n", (unsigned long long)best);
    printf("  \"free_heap_end\": %u\n", (unsigned)free_heap());
    printf("}\n");

    heap_caps_free(cpk); heap_caps_free(sk); heap_caps_free(pk);
    heap_caps_free(sig); heap_caps_free(target);
}
