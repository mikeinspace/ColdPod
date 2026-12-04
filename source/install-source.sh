#!/bin/sh
set -eu
if [ "$#" -ne 3 ]; then
    echo 'Usage: install-source.sh ROCKBOX_TREE TREZOR_CRYPTO_DIR SECP256K1_TREE' >&2
    exit 2
fi
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
plugins="$1/apps/plugins"
destination="$plugins/ipod_signer"
mkdir -p "$destination/trezor" "$destination/secp256k1" "$destination/qrcode"
cp "$here/ipod_signer.c" "$here/signer.c" "$here/signer.h" \
    "$here/ipod_signer.make" "$here/SOURCES" "$here/crypto-compat.h" "$destination/"
cp "$here/qrcode/qrcodegen.c" "$here/qrcode/qrcodegen.h" "$destination/qrcode/"
for file in bip39.c bip39.h bip39_english.c byte_order.h hmac.c hmac.h \
    memzero.c memzero.h options.h pbkdf2.c pbkdf2.h rand.h \
    ripemd160.c ripemd160.h segwit_addr.c segwit_addr.h sha2.c sha2.h; do
    cp "$2/$file" "$destination/trezor/"
done
cp -R "$3/include" "$3/src" "$destination/secp256k1/"
if ! grep -qx 'ipod_signer' "$plugins/SUBDIRS"; then
    cat >> "$plugins/SUBDIRS" <<'SUBDIR'
#if defined(IPOD_VIDEO)
ipod_signer
#endif
SUBDIR
fi
if ! grep -qx 'ipod_signer,apps' "$plugins/CATEGORIES"; then
    printf '%s\n' 'ipod_signer,apps' >> "$plugins/CATEGORIES"
fi
