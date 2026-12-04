#include "signer.h"

#include <string.h>

#include "bip39.h"
#include "hmac.h"
#include "memzero.h"
#include "ripemd160.h"
#include "secp256k1.h"
#include "secp256k1_preallocated.h"
#include "segwit_addr.h"
#include "sha2.h"

#define HARDENED UINT32_C(0x80000000)
#define MAX_MONEY UINT64_C(2100000000000000)

/* This plugin runs one operation at a time. Keep the context off its stack. */
static union {
    uint64_t align;
    uint8_t bytes[4096];
} context_memory;

static secp256k1_context *new_context(const uint8_t secret[32])
{
    if (secp256k1_context_preallocated_size(SECP256K1_CONTEXT_NONE) >
        sizeof(context_memory.bytes)) {
        return NULL;
    }
    secp256k1_context *context = secp256k1_context_preallocated_create(
        context_memory.bytes, SECP256K1_CONTEXT_NONE);
    if (!secp256k1_context_randomize(context, secret)) {
        secp256k1_context_preallocated_destroy(context);
        memzero(&context_memory, sizeof(context_memory));
        return NULL;
    }
    return context;
}

static void close_context(secp256k1_context *context)
{
    secp256k1_context_preallocated_destroy(context);
    memzero(&context_memory, sizeof(context_memory));
}

static bool public_key(const secp256k1_context *context, const uint8_t key[32],
                       uint8_t out[33])
{
    secp256k1_pubkey point;
    size_t size = 33;
    return secp256k1_ec_pubkey_create(context, &point, key) &&
           secp256k1_ec_pubkey_serialize(context, out, &size, &point,
                                        SECP256K1_EC_COMPRESSED);
}

bool mnemonic_normalize(char phrase[MNEMONIC_SIZE], size_t size)
{
    if (size >= MNEMONIC_SIZE) {
        return false;
    }
    size_t used = 0;
    bool after_space = false;
    for (size_t i = 0; i < size; ++i) {
        char ch = phrase[i];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            after_space = used > 0;
            continue;
        }
        if (ch < 'a' || ch > 'z') {
            return false;
        }
        if (after_space) {
            phrase[used++] = ' ';
        }
        phrase[used++] = ch;
        after_space = false;
    }
    phrase[used] = '\0';
    return used > 0;
}

bool wallet_open(struct wallet *wallet, const char *mnemonic)
{
    static const uint32_t path[] = {
        84 | HARDENED, 0 | HARDENED, 0 | HARDENED, 0, 0
    };
    static const uint8_t master_key[] = "Bitcoin seed";
    uint8_t seed[64];
    uint8_t node[64];
    uint8_t input[37] = {0};
    uint8_t digest[32];
    bool ok = false;

    wallet_close(wallet);
    if (!mnemonic_check(mnemonic)) {
        return false;
    }
    mnemonic_to_seed(mnemonic, "", seed, NULL);
    hmac_sha512(master_key, sizeof(master_key) - 1, seed, sizeof(seed), node);
    secp256k1_context *context = new_context(seed);
    memzero(seed, sizeof(seed));
    if (context == NULL) {
        goto done;
    }

    memcpy(wallet->secret, node, 32);
    for (size_t i = 0; i < sizeof(path) / sizeof(path[0]); ++i) {
        if (path[i] & HARDENED) {
            input[0] = 0;
            memcpy(input + 1, wallet->secret, 32);
        } else if (!public_key(context, wallet->secret, input)) {
            goto close;
        }
        input[33] = path[i] >> 24;
        input[34] = path[i] >> 16;
        input[35] = path[i] >> 8;
        input[36] = path[i];
        hmac_sha512(node + 32, 32, input, sizeof(input), node);
        if (!secp256k1_ec_seckey_tweak_add(context, wallet->secret, node)) {
            goto close;
        }
    }

    if (public_key(context, wallet->secret, wallet->public_key)) {
        sha256_Raw(wallet->public_key, 33, digest);
        ripemd160(digest, sizeof(digest), wallet->program);
        ok = segwit_addr_encode(wallet->address, "bc", 0, wallet->program, 20);
    }
close:
    close_context(context);
done:
    memzero(node, sizeof(node));
    memzero(input, sizeof(input));
    if (!ok) {
        wallet_close(wallet);
    }
    return ok;
}

void wallet_close(struct wallet *wallet)
{
    memzero(wallet, sizeof(*wallet));
}

struct span {
    const uint8_t *data;
    size_t size;
};

struct parsed {
    const uint8_t *tx;
    const uint8_t *utxo;
    const uint8_t *input_end;
};

static bool take(struct span *span, size_t size, const uint8_t **data)
{
    if (size > span->size) {
        return false;
    }
    *data = span->data;
    span->data += size;
    span->size -= size;
    return true;
}

static bool compact_size(struct span *span, size_t *value)
{
    const uint8_t *data;
    if (!take(span, 1, &data)) {
        return false;
    }
    *value = data[0];
    if (*value < 253) {
        return true;
    }
    if (*value != 253 || !take(span, 2, &data)) {
        return false;
    }
    *value = data[0] | (size_t)data[1] << 8;
    return *value >= 253;
}

static bool field(struct span *span, struct span *key, struct span *value)
{
    if (!compact_size(span, &key->size) || !take(span, key->size, &key->data)) {
        return false;
    }
    if (key->size == 0) {
        return true;
    }
    return compact_size(span, &value->size) && take(span, value->size, &value->data);
}

static uint64_t read_amount(const uint8_t *data)
{
    uint64_t amount = 0;
    for (int i = 7; i >= 0; --i) {
        amount = (amount << 8) | data[i];
    }
    return amount;
}

/*
 * Accepted PSBT v0 subset: one unsigned transaction, one witness UTXO,
 * empty output map. The unsigned transaction has one input and one P2WPKH
 * output, with no change. Reject all other metadata and signing modes.
 */
static bool parse(const struct wallet *wallet, const uint8_t *psbt, size_t size,
                  struct parsed *parsed, struct sweep *review)
{
    struct span rest = {psbt, size};
    struct span key;
    struct span value;
    const uint8_t *magic;

    if (size > PSBT_MAX || !take(&rest, 5, &magic) ||
        memcmp(magic, "psbt\xff", 5) != 0 ||
        !field(&rest, &key, &value) || key.size != 1 || key.data[0] != 0 ||
        value.size != 82) {
        return false;
    }
    const uint8_t *tx = value.data;
    if ((tx[0] != 1 && tx[0] != 2) || tx[1] || tx[2] || tx[3] ||
        tx[4] != 1 || tx[41] != 0 || tx[46] != 1 ||
        tx[55] != 22 || tx[56] != 0 || tx[57] != 20) {
        return false;
    }
    if (!field(&rest, &key, &value) || key.size ||
        !field(&rest, &key, &value) || key.size != 1 || key.data[0] != 1 ||
        value.size != 31) {
        return false;
    }
    const uint8_t *utxo = value.data;
    if (utxo[8] != 22 || utxo[9] != 0 || utxo[10] != 20 ||
        memcmp(utxo + 11, wallet->program, 20) != 0) {
        return false;
    }
    const uint8_t *input_end = rest.data;
    if (!field(&rest, &key, &value) || key.size ||
        !field(&rest, &key, &value) || key.size || rest.size) {
        return false;
    }

    uint64_t input_amount = read_amount(utxo);
    review->amount = read_amount(tx + 47);
    if (input_amount > MAX_MONEY || review->amount == 0 ||
        review->amount > input_amount ||
        !segwit_addr_encode(review->recipient, "bc", 0, tx + 58, 20)) {
        return false;
    }
    review->fee = input_amount - review->amount;
    *parsed = (struct parsed){tx, utxo, input_end};
    return true;
}

bool sweep_review(const struct wallet *wallet, const uint8_t *psbt,
                  size_t size, struct sweep *review)
{
    struct parsed parsed;
    return parse(wallet, psbt, size, &parsed, review);
}

static void double_sha256(const uint8_t *input, size_t size, uint8_t hash[32])
{
    uint8_t first[32];
    sha256_Raw(input, size, first);
    sha256_Raw(first, sizeof(first), hash);
}

static void signing_hash(const struct parsed *parsed, uint8_t hash[32])
{
    const uint8_t *tx = parsed->tx;
    uint8_t preimage[182] = {0};
    static const uint8_t script_prefix[] = {25, 0x76, 0xa9, 20};

    memcpy(preimage, tx, 4);
    double_sha256(tx + 5, 36, preimage + 4);
    double_sha256(tx + 42, 4, preimage + 36);
    memcpy(preimage + 68, tx + 5, 36);
    memcpy(preimage + 104, script_prefix, sizeof(script_prefix));
    memcpy(preimage + 108, parsed->utxo + 11, 20);
    preimage[128] = 0x88;
    preimage[129] = 0xac;
    memcpy(preimage + 130, parsed->utxo, 8);
    memcpy(preimage + 138, tx + 42, 4);
    double_sha256(tx + 47, 31, preimage + 142);
    memcpy(preimage + 174, tx + 78, 4);
    preimage[178] = 1; /* SIGHASH_ALL */
    double_sha256(preimage, sizeof(preimage), hash);
}

size_t sweep_sign(const struct wallet *wallet, const uint8_t *psbt,
                  size_t size, uint8_t *output, size_t capacity)
{
    struct parsed parsed;
    struct sweep review;
    uint8_t hash[32];
    uint8_t der[72];
    size_t der_size = sizeof(der);
    secp256k1_ecdsa_signature signature;

    if (!parse(wallet, psbt, size, &parsed, &review)) {
        return 0;
    }
    signing_hash(&parsed, hash);
    secp256k1_context *context = new_context(wallet->secret);
    if (context == NULL) {
        return 0;
    }
    bool ok = secp256k1_ecdsa_sign(context, &signature, hash, wallet->secret,
                                  NULL, NULL) &&
              secp256k1_ecdsa_signature_serialize_der(context, der, &der_size,
                                                       &signature);
    close_context(context);

    const size_t extra = 37 + der_size;
    if (!ok || capacity < size + extra) {
        return 0;
    }
    const size_t prefix = parsed.input_end - psbt;
    memcpy(output, psbt, prefix);
    uint8_t *field_start = output + prefix;
    field_start[0] = 34;
    field_start[1] = 2; /* PSBT_IN_PARTIAL_SIG */
    memcpy(field_start + 2, wallet->public_key, 33);
    field_start[35] = der_size + 1;
    memcpy(field_start + 36, der, der_size);
    field_start[36 + der_size] = 1; /* SIGHASH_ALL */
    memcpy(field_start + extra, parsed.input_end, size - prefix);
    return size + extra;
}
