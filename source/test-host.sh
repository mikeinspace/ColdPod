#!/bin/sh
set -eu
if [ "$#" -ne 2 ]; then
    echo 'Usage: test-host.sh TREZOR_CRYPTO_DIR SECP256K1_TREE' >&2
    exit 2
fi
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
trezor=$1
secp=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
case "$(uname -s)" in
    Darwin) gc=-Wl,-dead_strip ;;
    *) gc=-Wl,--gc-sections ;;
esac
${CC:-cc} -std=c99 -O2 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE \
    -DUSE_BIP39_CACHE=0 -DECMULT_WINDOW_SIZE=4 -DCOMB_BLOCKS=2 -DCOMB_TEETH=5 \
    -ffunction-sections -fdata-sections "$gc" -I"$trezor" -I"$secp/include" \
    "$here/host-test.c" "$here/signer.c" \
    "$trezor/bip39.c" "$trezor/bip39_english.c" "$trezor/hmac.c" "$trezor/memzero.c" "$trezor/pbkdf2.c" \
    "$trezor/ripemd160.c" "$trezor/segwit_addr.c" "$trezor/sha2.c" \
    "$secp/src/secp256k1.c" "$secp/src/precomputed_ecmult.c" \
    "$secp/src/precomputed_ecmult_gen.c" -o "$tmp/host-test"
python3 "$here/make-sweep.py" \
    --txid 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef \
    --vout 1 --input-sat 10000 --fee-sat 250 \
    --source bc1qcr8te4kr609gcawutmrza0j4xv80jy8z306fyu \
    --destination bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4 \
    --output "$tmp/unsigned.psbt"
"$tmp/host-test" "$tmp/unsigned.psbt" "$tmp/signed.psbt"
python3 "$here/verify-fixture.py" "$tmp/unsigned.psbt" "$tmp/signed.psbt"
