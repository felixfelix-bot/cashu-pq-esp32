/*
 * ESP32-S3 timing probe for the NUT-501 VOLE-in-the-Head prove/verify path.
 *
 * Uses only the plain C ABI (vole_mole/cashu_c.h). The library is built with
 * the scalar FAEST backend (-DFAEST_FORCE_SCALAR), because the x86 AVX2 and
 * aarch64 backends do not exist for Xtensa.
 *
 * Measures:
 *   - one-time: pk_from_seed, sk_new, pk_new
 *   - per k:    blind, sk_sign, verify_issuance, prove_cached, verify_cached
 * Emits JSON lines on stdout (the capture script parses them).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"

#include "vole_mole/cashu_c.h"

#define MAX_K 2
#define BIG_CAP (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

static uint64_t now_us(void) { return (uint64_t)esp_timer_get_time(); }

static void fill_det(uint8_t *dst, size_t n, uint8_t tag)
{
    for (size_t i = 0; i < n; i++) dst[i] = (uint8_t)(tag + i * 7u + 1u);
}

static int median_u32(uint32_t *v, int n)
{
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (v[j] < v[i]) { uint32_t t = v[i]; v[i] = v[j]; v[j] = t; }
    return (int)((n & 1) ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2u);
}

void app_main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("{\n");
    printf("  \"harness\": \"cashu_pq_voleith_esp32s3\",\n");
    printf("  \"free_heap_start\": %u,\n", (unsigned)esp_get_free_heap_size());

    uint8_t sk_seed[CASHU_PQ_SK_SEED_BYTES];
    fill_det(sk_seed, sizeof sk_seed, 0x11);

    uint8_t *pk_bytes = (uint8_t *)heap_caps_malloc(CASHU_PQ_PK_BYTES, BIG_CAP);
    if (!pk_bytes) { printf("  \"error\": \"pk alloc\"\n}\n"); return; }

    uint64_t t0 = now_us();
    int rc = cashu_pq_public_key_from_seed(sk_seed, pk_bytes);
    uint64_t t_pk_from_seed = now_us() - t0;
    printf("  \"pk_from_seed_rc\": %d, \"pk_from_seed_us\": %llu,\n", rc,
           (unsigned long long)t_pk_from_seed);
    if (rc != 0) { printf("  \"error\": \"pk_from_seed\"\n}\n"); return; }

    t0 = now_us();
    cashu_pq_sk_t *sk = cashu_pq_sk_new(sk_seed);
    uint64_t t_sk_new = now_us() - t0;
    printf("  \"sk_new_us\": %llu, \"sk_ok\": %d,\n", (unsigned long long)t_sk_new, sk != NULL);
    if (!sk) { printf("  \"error\": \"sk_new\"\n}\n"); return; }

    t0 = now_us();
    cashu_pq_pk_t *pk = cashu_pq_pk_new(pk_bytes);
    uint64_t t_pk_new = now_us() - t0;
    printf("  \"pk_new_us\": %llu, \"pk_ok\": %d,\n", (unsigned long long)t_pk_new, pk != NULL);
    if (!pk) { printf("  \"error\": \"pk_new\"\n}\n"); return; }

    printf("  \"batches\": [\n");
    for (int k = 1; k <= MAX_K; k <<= 1) {
        cashu_pq_note_witness_cached_t w[MAX_K];
        cashu_pq_note_public_cached_t p[MAX_K];
        uint8_t x[MAX_K][CASHU_PQ_SECRET_BYTES];
        uint8_t r[MAX_K][CASHU_PQ_BLINDING_BYTES];
        uint8_t b[MAX_K][CASHU_PQ_COMMITMENT_BYTES];
        uint8_t sig[MAX_K][CASHU_PQ_BLIND_SIG_BYTES];
        uint8_t keyset_id[CASHU_PQ_KEYSET_ID_BYTES];
        fill_det(keyset_id, sizeof keyset_id, 0x03);
        keyset_id[0] = 0x03;

        uint64_t sign_us = 0, verify_issuance_us = 0;
        for (int i = 0; i < k; i++) {
            memset(x[i], 0, sizeof x[i]);
            x[i][0] = 0x02;
            x[i][1] = (uint8_t)(i + 1);
            memset(r[i], 0, sizeof r[i]);
            r[i][0] = (uint8_t)(0xA0 + i);
            cashu_pq_blind(x[i], r[i], b[i]);

            uint64_t a = now_us();
            if (cashu_pq_sk_sign(sk, keyset_id, (uint64_t)(1u << i), b[i], sig[i]) != 0) {
                printf("  \"error\": \"sign k=%d\"\n  ]\n}\n", k); return;
            }
            sign_us += now_us() - a;

            a = now_us();
            int ok = cashu_pq_pk_verify_issuance(pk, keyset_id, (uint64_t)(1u << i), b[i], sig[i]);
            verify_issuance_us += now_us() - a;
            if (ok != 1) { printf("  \"error\": \"verify_issuance k=%d\"\n  ]\n}\n", k); return; }

            w[i].pk = pk;
            memcpy(w[i].keyset_id, keyset_id, sizeof keyset_id);
            w[i].amount = (uint64_t)(1u << i);
            memcpy(w[i].secret, x[i], sizeof x[i]);
            memcpy(w[i].r_pq, r[i], sizeof r[i]);
            memcpy(w[i].blind_sig, sig[i], sizeof sig[i]);

            p[i].pk = pk;
            memcpy(p[i].keyset_id, keyset_id, sizeof keyset_id);
            p[i].amount = (uint64_t)(1u << i);
            memcpy(p[i].secret, x[i], sizeof x[i]);
        }

        size_t plen = cashu_pq_proof_bytes((size_t)k);
        uint8_t *proof = (uint8_t *)heap_caps_malloc(plen, BIG_CAP);
        if (!proof) { printf("  \"error\": \"proof alloc %u\"\n  ]\n}\n", (unsigned)plen); return; }

        size_t got = 0;
        /* fixed 16-byte prove seed => deterministic proof bytes; must match
         * harness/check_cached.c on x86-64 for the same k. */
        uint8_t seed[CASHU_PQ_PROVE_SEED_BYTES];
        for (int i = 0; i < CASHU_PQ_PROVE_SEED_BYTES; i++) seed[i] = (uint8_t)(0x5A ^ i);
        uint64_t a = now_us();
        rc = cashu_pq_prove_cached(w, (size_t)k, seed, proof, plen, &got);
        uint64_t t_prove = now_us() - a;
        if (rc != 0) {
            printf("  \"error\": \"prove k=%d rc=%d\"\n  ]\n}\n", k, rc); return;
        }

        a = now_us();
        int ok = cashu_pq_verify_cached(p, (size_t)k, proof, got);
        uint64_t t_verify = now_us() - a;

        unsigned long long h = 1469598103934665603ULL;
        for (size_t i = 0; i < got; i++) { h ^= proof[i]; h *= 1099511628211ULL; }

        printf("    {\"k\": %d, \"proof_bytes\": %u, \"got\": %u, "
               "\"sign_us\": %llu, \"verify_issuance_us\": %llu, "
               "\"prove_us\": %llu, \"verify_us\": %llu, \"verify_ok\": %d, "
               "\"fnv1a\": \"%016llx\"}%s\n",
               k, (unsigned)plen, (unsigned)got,
               (unsigned long long)sign_us, (unsigned long long)verify_issuance_us,
               (unsigned long long)t_prove, (unsigned long long)t_verify, ok, h,
               (k << 1) <= MAX_K ? "," : "");
        heap_caps_free(proof);
    }
    printf("  ],\n");
    printf("  \"free_heap_end\": %u\n", (unsigned)esp_get_free_heap_size());
    printf("}\n");

    cashu_pq_sk_free(sk);
    cashu_pq_pk_free(pk);
    heap_caps_free(pk_bytes);
}
