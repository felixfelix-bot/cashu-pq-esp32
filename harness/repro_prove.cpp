/* Minimal reproducer: does cashu::prove() crash on this build, and where?
 *
 * Uses only the C++ API, mirrors examples/cashu.cpp step by step, and prints a
 * breadcrumb before each call so the last line printed tells us which operation
 * died. No timing, no measurement - this is a crash triage tool.
 */
#include <vole_mole/cashu.hpp>
#include <vole_mole/uov.hpp>

#include <cstdio>
#include <cstdint>
#include <vector>

int main() {
    using namespace vole_mole;
    std::fprintf(stderr, "1 generating key\n");
    const uov::SecretKey sk(uov::generate_secret_key_bytes());
    const uov::PublicKey pk(sk.public_key_bytes());

    cashu::KeysetId keyset_id{};
    keyset_id[0] = 0x03;
    for (size_t i = 1; i < keyset_id.size(); ++i) keyset_id[i] = (uint8_t)i;

    cashu::Secret x{};
    x[0] = 0x02; x[1] = 0x01;
    cashu::BlindingFactor r_pq{};
    r_pq[0] = 0xA0;

    std::fprintf(stderr, "2 blind\n");
    const auto b_pq = cashu::blind(x, r_pq);

    std::fprintf(stderr, "3 sign\n");
    const auto c_pq_ = cashu::sign(sk, keyset_id, 8, b_pq);

    std::fprintf(stderr, "4 verify_issuance\n");
    if (!cashu::verify_issuance(pk, keyset_id, 8, b_pq, c_pq_)) {
        std::fprintf(stderr, "issuance verify FAILED\n");
        return 1;
    }

    cashu::NoteWitness w{&pk, keyset_id, 8, x, r_pq, c_pq_};
    cashu::NotePublic p{&pk, keyset_id, 8, x};

    std::fprintf(stderr, "5 prove (k=1) - expect 9109 bytes\n");
    const auto proof = cashu::prove(std::span<const cashu::NoteWitness>(&w, 1));
    std::fprintf(stderr, "6 prove returned %zu bytes\n", proof.size());

    std::fprintf(stderr, "7 verify (k=1)\n");
    const bool ok = cashu::verify(std::span<const cashu::NotePublic>(&p, 1), proof);
    std::fprintf(stderr, "8 verify = %d\n", (int)ok);
    return ok ? 0 : 2;
}
