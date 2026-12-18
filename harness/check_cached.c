/* Minimal k=1..4 check of the cached prove/verify path on a given build.
 * Mirrors the ESP32 probe exactly (same inputs, same sequence) so a failure
 * here reproduces a failure there. */
#if !defined(ESP_PLATFORM)
#define _POSIX_C_SOURCE 200809L
#endif
#include <vole_mole/cashu_c.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fill_det(uint8_t *d, size_t n, uint8_t tag)
{
    for (size_t i = 0; i < n; i++) d[i] = (uint8_t)(tag + i * 7u + 1u);
}

int main(void)
{
    uint8_t sk_seed[CASHU_PQ_SK_SEED_BYTES];
    fill_det(sk_seed, sizeof sk_seed, 0x11);

    uint8_t *pk_bytes = malloc(CASHU_PQ_PK_BYTES);
    if (cashu_pq_public_key_from_seed(sk_seed, pk_bytes) != 0) { puts("pk fail"); return 1; }
    cashu_pq_sk_t *sk = cashu_pq_sk_new(sk_seed);
    cashu_pq_pk_t *pk = cashu_pq_pk_new(pk_bytes);
    if (!sk || !pk) { puts("handle fail"); return 1; }

    for (int k = 1; k <= 4; k <<= 1) {
        cashu_pq_note_witness_cached_t w[4];
        cashu_pq_note_public_cached_t p[4];
        uint8_t x[4][CASHU_PQ_SECRET_BYTES], r[4][CASHU_PQ_BLINDING_BYTES];
        uint8_t b[4][CASHU_PQ_COMMITMENT_BYTES], sig[4][CASHU_PQ_BLIND_SIG_BYTES];
        uint8_t keyset_id[CASHU_PQ_KEYSET_ID_BYTES];
        fill_det(keyset_id, sizeof keyset_id, 0x03);
        keyset_id[0] = 0x03;

        for (int i = 0; i < k; i++) {
            memset(x[i], 0, sizeof x[i]); x[i][0] = 0x02; x[i][1] = (uint8_t)(i + 1);
            memset(r[i], 0, sizeof r[i]); r[i][0] = (uint8_t)(0xA0 + i);
            if (cashu_pq_blind(x[i], r[i], b[i]) != 0) { puts("blind fail"); return 1; }
            if (cashu_pq_sk_sign(sk, keyset_id, (uint64_t)(1u << i), b[i], sig[i]) != 0) {
                puts("sign fail"); return 1;
            }
            int ok = cashu_pq_pk_verify_issuance(pk, keyset_id, (uint64_t)(1u << i), b[i], sig[i]);
            if (ok != 1) { printf("issuance verify failed k=%d ok=%d\n", k, ok); return 1; }

            w[i].pk = pk; memcpy(w[i].keyset_id, keyset_id, sizeof keyset_id);
            w[i].amount = (uint64_t)(1u << i);
            memcpy(w[i].secret, x[i], sizeof x[i]);
            memcpy(w[i].r_pq, r[i], sizeof r[i]);
            memcpy(w[i].blind_sig, sig[i], sizeof sig[i]);
            p[i].pk = pk; memcpy(p[i].keyset_id, keyset_id, sizeof keyset_id);
            p[i].amount = (uint64_t)(1u << i);
            memcpy(p[i].secret, x[i], sizeof x[i]);
        }

        size_t plen = cashu_pq_proof_bytes((size_t)k);
        uint8_t *proof = malloc(plen);
        size_t got = 0;
        /* fixed 16-byte prove seed => deterministic proof bytes, so the
         * device and desktop can be compared byte-for-byte */
        uint8_t seed[CASHU_PQ_PROVE_SEED_BYTES];
        for (int i = 0; i < CASHU_PQ_PROVE_SEED_BYTES; i++) seed[i] = (uint8_t)(0x5A ^ i);
        int rc = cashu_pq_prove_cached(w, (size_t)k, seed, proof, plen, &got);
        if (rc != 0) { printf("prove fail k=%d rc=%d\n", k, rc); return 1; }
        int vok = cashu_pq_verify_cached(p, (size_t)k, proof, got);
        unsigned long long h = 1469598103934665603ULL;
        for (size_t i = 0; i < got; i++) { h ^= proof[i]; h *= 1099511628211ULL; }
        printf("k=%d proof_bytes=%zu got=%zu verify=%d fnv1a=%016llx\n",
               k, plen, got, vok, h);
        if (vok != 1) { printf("VERIFY FAILED at k=%d\n", k); return 2; }
        free(proof);
    }
    puts("ALL OK");
    return 0;
}
