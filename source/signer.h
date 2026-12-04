#ifndef IPOD_SIGNER_H
#define IPOD_SIGNER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PSBT_MAX 8192
#define ADDRESS_SIZE 43
#define MNEMONIC_SIZE 220

struct wallet {
    uint8_t secret[32];
    uint8_t public_key[33];
    uint8_t program[20];
    char address[ADDRESS_SIZE];
};

struct sweep {
    char recipient[ADDRESS_SIZE];
    uint64_t amount;
    uint64_t fee;
};

bool mnemonic_normalize(char phrase[MNEMONIC_SIZE], size_t size);
bool wallet_open(struct wallet *wallet, const char *mnemonic);
void wallet_close(struct wallet *wallet);
bool sweep_review(const struct wallet *wallet, const uint8_t *psbt,
                  size_t size, struct sweep *review);
size_t sweep_sign(const struct wallet *wallet, const uint8_t *psbt,
                  size_t size, uint8_t *output, size_t capacity);

#endif
