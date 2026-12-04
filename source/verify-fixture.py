#!/usr/bin/env python3
"""Independently verify the fixture's BIP143 signature with OpenSSL."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile


def sha256(data):
    return hashlib.sha256(data).digest()


def sha256d(data):
    return sha256(sha256(data))


def main(unsigned, signed):
    original = Path(unsigned).read_bytes()
    result = Path(signed).read_bytes()
    assert result.startswith(original[:-2])
    assert result.endswith(original[-2:])
    sig_field = result[len(original) - 2:-2]
    assert sig_field[:2] == bytes([34, 2])
    assert sig_field[35] == len(sig_field[36:])
    assert sig_field[-1] == 1

    pubkey = sig_field[2:35]
    program = hashlib.new("ripemd160", sha256(pubkey)).digest()
    prev_output = original[94:125]
    assert prev_output == (10000).to_bytes(8, "little") + b"\x16\x00\x14" + program

    tx = original[8:90]
    version, outpoint, sequence = tx[:4], tx[5:41], tx[42:46]
    txout, locktime = tx[47:-4], tx[-4:]
    script_code = b"\x19\x76\xa9\x14" + program + b"\x88\xac"
    preimage = b"".join([
        version, sha256d(outpoint), sha256d(sequence), outpoint, script_code,
        prev_output[:8], sequence, sha256d(txout), locktime, b"\x01\x00\x00\x00",
    ])

    # SubjectPublicKeyInfo for a compressed secp256k1 public key.
    spki = bytes.fromhex("3036301006072a8648ce3d020106052b8104000a032200")
    with tempfile.TemporaryDirectory() as tempdir:
        directory = Path(tempdir)
        (directory / "pub.der").write_bytes(spki + pubkey)
        (directory / "sig.der").write_bytes(sig_field[36:-1])
        (directory / "message").write_bytes(sha256(preimage))
        subprocess.run(
            ["openssl", "pkey", "-pubin", "-inform", "DER", "-in", "pub.der",
             "-out", "pub.pem"],
            cwd=directory, check=True,
        )
        subprocess.run(
            ["openssl", "dgst", "-sha256", "-verify", "pub.pem",
             "-signature", "sig.der", "message"],
            cwd=directory, check=True,
        )


if __name__ == "__main__":
    main(*sys.argv[1:])
