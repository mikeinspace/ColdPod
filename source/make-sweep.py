#!/usr/bin/env python3
"""Prepare the narrow PSBT accepted by the iPod signer. Uses public data only."""
import argparse
from pathlib import Path
import re
import struct

CHARSET = "qpzry9x8gf2tvdw0s3jn54khce6mua7l"
MAX_MONEY = 21_000_000 * 100_000_000
RECIPIENT_LIST_MAX = 4096


def p2wpkh_script(address):
    if not address.startswith("bc1q") or len(address) != 42:
        raise ValueError("expected a lowercase mainnet bc1q P2WPKH address")
    try:
        data = [CHARSET.index(char) for char in address[3:]]
    except ValueError:
        raise ValueError("invalid Bech32 character") from None
    check = 1
    for value in [3, 3, 0, 2, 3] + data:
        top = check >> 25
        check = ((check & 0x1FFFFFF) << 5) ^ value
        for bit, polynomial in enumerate(
            (0x3B6A57B2, 0x26508E6D, 0x1EA119FA, 0x3D4233DD, 0x2A1462B3)
        ):
            if top & (1 << bit):
                check ^= polynomial
    if check != 1:
        raise ValueError("invalid Bech32 address checksum")
    program = 0
    for value in data[1:-6]:
        program = (program << 5) | value
    return b"\x00\x14" + program.to_bytes(20, "big")


def make_psbt(txid, vout, input_sat, source, destination, fee_sat):
    if not re.fullmatch(r"[0-9a-fA-F]{64}", txid):
        raise ValueError("txid must have 64 hex characters")
    if not 0 <= vout <= 0xFFFFFFFE:
        raise ValueError("invalid output index")
    if not 0 < fee_sat < input_sat <= MAX_MONEY:
        raise ValueError("fee and input amount must be positive, with fee below input")
    source_script = p2wpkh_script(source)
    dest_script = p2wpkh_script(destination)
    outpoint = bytes.fromhex(txid)[::-1] + struct.pack("<I", vout)
    txout = struct.pack("<QB", input_sat - fee_sat, len(dest_script)) + dest_script
    witness_utxo = struct.pack("<QB", input_sat, len(source_script)) + source_script
    tx = (
        struct.pack("<IB", 2, 1)
        + outpoint
        + b"\x00"
        + struct.pack("<I", 0xFFFFFFFD)
        + b"\x01"
        + txout
        + struct.pack("<I", 0)
    )
    return b"psbt\xff\x01\x00" + bytes([len(tx)]) + tx + b"\x00\x01\x01" + bytes(
        [len(witness_utxo)]
    ) + witness_utxo + b"\x00\x00"


def load_recipients(path):
    with path.open("rb") as source:
        data = source.read(RECIPIENT_LIST_MAX + 1)
    if len(data) > RECIPIENT_LIST_MAX:
        raise ValueError("recipient list exceeds 4096 bytes")
    records = {}
    addresses = set()
    for number, row in enumerate(data.decode("ascii").split("\n"), 1):
        row = row.removesuffix("\r")
        if not row:
            continue
        parts = row.split("\t")
        if len(parts) != 2 or not re.fullmatch(r"[ -~]{1,24}", parts[0]):
            raise ValueError(f"recipient list line {number} needs a name and address separated by a tab")
        label, address = parts
        if label in records or address in addresses:
            raise ValueError(f"duplicate name or address on recipient list line {number}")
        p2wpkh_script(address)
        records[label] = address
        addresses.add(address)
    if not records:
        raise ValueError("recipient list is empty")
    return records


def saved_destination(path, name):
    records = load_recipients(path)
    if name is None:
        for position, label in enumerate(records, 1):
            print(f"{position}. {label}  {records[label]}")
        try:
            selected = int(input("Recipient number: "))
        except (EOFError, ValueError):
            raise ValueError("enter a recipient number from the list") from None
        if not 1 <= selected <= len(records):
            raise ValueError("recipient number is outside the list")
        name = list(records)[selected - 1]
    if name not in records:
        raise ValueError(f"recipient {name!r} is absent from the list")
    return records[name]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--txid", required=True)
    parser.add_argument("--vout", required=True, type=int)
    parser.add_argument("--input-sat", required=True, type=int)
    parser.add_argument("--source", required=True, help="address shown by the iPod")
    destination_arg = parser.add_mutually_exclusive_group(required=True)
    destination_arg.add_argument("--destination")
    destination_arg.add_argument("--recipient", help="exact name from the recipient list")
    destination_arg.add_argument("--choose-recipient", action="store_true",
                                 help="show saved names and choose by number")
    parser.add_argument("--recipients", type=Path, default=Path("recipients.tsv"),
                        help="tab-separated recipient list, default recipients.tsv")
    parser.add_argument("--fee-sat", required=True, type=int)
    parser.add_argument("--output", type=Path, default=Path("unsigned.psbt"))
    args = parser.parse_args()
    try:
        destination = (args.destination if args.destination is not None else
                       saved_destination(args.recipients, args.recipient))
        psbt = make_psbt(args.txid, args.vout, args.input_sat, args.source,
                         destination, args.fee_sat)
        with args.output.open("xb") as target:
            target.write(psbt)
    except (ValueError, OSError) as exc:
        parser.error(str(exc))
    print(f"Created {args.output}. Confirm the recipient, amount and fee on the iPod.")


if __name__ == "__main__":
    main()
