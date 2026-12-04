#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/../source/make-sweep.py" \
    --txid 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef \
    --vout 1 --input-sat 10000 --source bc1qcr8te4kr609gcawutmrza0j4xv80jy8z306fyu \
    --choose-recipient --recipients "$here/recipients.tsv" --fee-sat 250 \
    --output "${1:-unsigned.psbt}"
