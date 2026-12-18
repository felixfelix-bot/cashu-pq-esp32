/* Desktop benchmark harness for the Cashu NUT-501 post-quantum half.
 *
 * Uses only the plain C ABI (cashu_c.h) so the same translation unit can be
 * cross-compiled for the ESP32-S3 without touching C++.
 *
 * Measures, per batch size k in {1,2,4,8,16}:
 *   - cashu_pq_blind          (commitment from secret + r_pq)
 *   - cashu_pq_sk_sign        (mint-side UOV blind signature)
 *   - cashu_pq_pk_verify_issuance (wallet-side check of the raw signature)
 *   - cashu_pq_prove_cached   (wallet-side VOLE-in-the-Head proof generation)
 *   - cashu_pq_verify_cached  (verifier-side proof check)
 *   - proof length
 * plus one-time key expansion cost.
 *
 * Emits JSON on stdout. No interpretation, no rounding-up.
 */
#if !defined(ESP_PLATFORM)
#define _POSIX_C_SOURCE 200809L
#endif

#include <vole_mole/cashu_c.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
static uint64_t now_us(void) { return (uint64_t)esp_timer_get_time(); }
#else
#include <time.h>
static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}
#endif

#define MAX_K 16
#define REPS 5

static uint8_t sk_seed[CASHU_PQ_SK_SEED_BYTES];
static uint8_t pk_bytes[CASHU_PQ_PK_BYTES] __attribute__((aligned(64)));

static void fill_deterministic(uint8_t *dst, size_t n, uint8_t tag) {
    for (size_t i = 0; i < n; i++) dst[i] = (uint8_t)(tag + i * 7u + 1u);
}

static double median(double *v, int n) {
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (v[j] < v[i]) { double t = v[i]; v[i] = v[j]; v[j] = t; }
    return (n & 1) ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2.0;
}

int main(void) {
    fill_deterministic(sk_seed, sizeof sk_seed, 0x11);

    uint64_t t0 = now_us();
    if (cashu_pq_public_key_from_seed(sk_seed, pk_bytes) != 0) {
        fprintf(stderr, "pk from seed failed\n");
        return 1;
    }
    uint64_t t_pk_from_seed = now_us() - t0;

    t0 = now_us();
    cashu_pq_sk_t *sk = cashu_pq_sk_new(sk_seed);
    if (!sk) { fprintf(stderr, "sk_new failed\n"); return 1; }
    uint64_t t_sk_new = now_us() - t0;

    t0 = now_us();
    cashu_pq_pk_t *pk = cashu_pq_pk_new(pk_bytes);
    if (!pk) { fprintf(stderr, "pk_new failed\n"); return 1; }
    uint64_t t_pk_new = now_us() - t0;

    printf("{\n");
    printf("  \"harness\": \"cashu_pq_bench\",\n");
    printf("  \"one_time_us\": {\"pk_from_seed\": %llu, \"sk_new\": %llu, \"pk_new\": %llu},\n",
           (unsigned long long)t_pk_from_seed, (unsigned long long)t_sk_new,
           (unsigned long long)t_pk_new);
    printf("  \"batches\": [\n");

    for (int k = 1; k <= MAX_K; k <<= 1) {
        cashu_pq_note_witness_cached_t w[MAX_K];
        cashu_pq_note_public_cached_t p[MAX_K];
        uint8_t x[MAX_K][CASHU_PQ_SECRET_BYTES];
        uint8_t r[MAX_K][CASHU_PQ_BLINDING_BYTES];
        uint8_t b[MAX_K][CASHU_PQ_COMMITMENT_BYTES];
        uint8_t sig[MAX_K][CASHU_PQ_BLIND_SIG_BYTES];
        uint8_t keyset_id[CASHU_PQ_KEYSET_ID_BYTES];
        fill_deterministic(keyset_id, sizeof keyset_id, 0x03);
        keyset_id[0] = 0x03;

        double sign_us = 0, verify_issuance_us = 0;
        for (int i = 0; i < k; i++) {
            memset(x[i], 0, sizeof x[i]);
            x[i][0] = 0x02;
            x[i][1] = (uint8_t)(i + 1);
            memset(r[i], 0, sizeof r[i]);
            r[i][0] = (uint8_t)(0xA0 + i);
            cashu_pq_blind(x[i], r[i], b[i]);

            uint64_t a = now_us();
            if (cashu_pq_sk_sign(sk, keyset_id, (uint64_t)(1u << i), b[i], sig[i]) != 0) {
                fprintf(stderr, "sign failed\n"); return 1;
            }
            sign_us += (double)(now_us() - a);

            a = now_us();
            int ok = cashu_pq_pk_verify_issuance(pk, keyset_id, (uint64_t)(1u << i), b[i], sig[i]);
            verify_issuance_us += (double)(now_us() - a);
            if (ok != 1) { fprintf(stderr, "issuance verify failed\n"); return 1; }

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
        uint8_t *proof = NULL;
        if (posix_memalign((void **)&proof, 64, ((plen + 63) / 64) * 64) != 0 || !proof) {
            fprintf(stderr, "oom\n"); return 1;
        }

        double prove_us[REPS], verify_us[REPS];
        int reps = (k >= 8) ? 3 : REPS;
        for (int r_i = 0; r_i < reps; r_i++) {
            size_t got = 0;
            uint64_t a = now_us();
            if (cashu_pq_prove_cached(w, (size_t)k, NULL, proof, plen, &got) != 0) {
                fprintf(stderr, "prove failed k=%d\n", k); return 1;
            }
            prove_us[r_i] = (double)(now_us() - a);
            if (got != plen) { fprintf(stderr, "len mismatch %zu %zu\n", got, plen); return 1; }

            a = now_us();
            int ok = cashu_pq_verify_cached(p, (size_t)k, proof, got);
            verify_us[r_i] = (double)(now_us() - a);
            if (ok != 1) { fprintf(stderr, "verify failed k=%d\n", k); return 1; }
        }

        printf("    {\"k\": %d, \"proof_bytes\": %zu, "
               "\"sign_us\": %.0f, \"verify_issuance_us\": %.0f, "
               "\"prove_us_median\": %.0f, \"verify_us_median\": %.0f, \"reps\": %d}%s\n",
               k, plen, sign_us, verify_issuance_us,
               median(prove_us, reps), median(verify_us, reps), reps,
               (k << 1) <= MAX_K ? "," : "");
        free(proof);
    }

    printf("  ]\n}\n");
    cashu_pq_sk_free(sk);
    cashu_pq_pk_free(pk);
    return 0;
}
