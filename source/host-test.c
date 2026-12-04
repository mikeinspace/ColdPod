#include "signer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    static const char mnemonic[] =
        "abandon abandon abandon abandon abandon abandon "
        "abandon abandon abandon abandon abandon about";
    static const char source[] = "bc1qcr8te4kr609gcawutmrza0j4xv80jy8z306fyu";
    static const char destination[] = "bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4";
    struct wallet wallet;
    struct sweep review;
    uint8_t input[PSBT_MAX];
    uint8_t output[PSBT_MAX + 110];
    char imported[MNEMONIC_SIZE];

    assert(argc == 3);
    assert(!wallet_open(&wallet, "abandon abandon abandon"));
    int bytes = snprintf(imported, sizeof(imported), "\t %s \r\n", mnemonic);
    assert(bytes > 0 && (size_t)bytes < sizeof(imported));
    assert(mnemonic_normalize(imported, bytes));
    assert(strcmp(imported, mnemonic) == 0);
    assert(wallet_open(&wallet, imported));
    assert(strcmp(wallet.address, source) == 0);
    memcpy(imported, "abandon\0about", sizeof("abandon\0about"));
    assert(!mnemonic_normalize(imported, sizeof("abandon\0about") - 1));
    assert(!mnemonic_normalize(imported, sizeof(imported)));
    memcpy(imported, "\r\n\t ", 4);
    assert(!mnemonic_normalize(imported, 4));
    memcpy(imported, "abandon\tabout", 13);
    assert(mnemonic_normalize(imported, 13));
    assert(strcmp(imported, "abandon about") == 0);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    size_t length = fread(input, 1, sizeof(input), file);
    assert(feof(file) && fclose(file) == 0);

    assert(sweep_review(&wallet, input, length, &review));
    assert(strcmp(review.recipient, destination) == 0);
    assert(review.amount == 9750 && review.fee == 250);
    for (size_t i = 0; i < length; ++i) {
        assert(!sweep_review(&wallet, input, i, &review));
    }
    /* Duplicate/extra input field, and a previous output belonging to another key. */
    input[length - 2] = 1;
    assert(!sweep_review(&wallet, input, length, &review));
    input[length - 2] = 0;
    input[length - 3] ^= 1;
    assert(!sweep_review(&wallet, input, length, &review));
    input[length - 3] ^= 1;

    assert(sweep_sign(&wallet, input, length, output, length) == 0);
    size_t signed_size = sweep_sign(&wallet, input, length, output, sizeof(output));
    assert(signed_size > length);
    assert(!sweep_review(&wallet, output, signed_size, &review));
    wallet_close(&wallet);
    const struct wallet cleared = {0};
    assert(memcmp(&wallet, &cleared, sizeof(wallet)) == 0);
    file = fopen(argv[2], "wb");
    assert(file && fwrite(output, 1, signed_size, file) == signed_size);
    assert(fclose(file) == 0);
    puts("Seed import, BIP84 address, sweep review, malformed PSBTs and signing passed");
    return 0;
}
