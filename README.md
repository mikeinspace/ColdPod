# ColdPod

ColdPod is a Bitcoin signing proof of concept for the fifth-generation iPod Video (5G and 5.5G). The signer
runs as a Rockbox plugin and derives the first native SegWit address at
`m/84'/0'/0'/0/0` from a 12-, 18-, or 24-word English BIP39 phrase with an empty
passphrase. It uses one Bitcoin mainnet P2WPKH input and one P2WPKH output. The
transaction spends the whole input, minus the fee, with no change.

The iPod reads `unsigned.psbt` from its top-level folder. It shows the full
recipient address, amount, and fee on its own screen. Hold **Play** for one
second to sign. The confirmation screen displays **Saved signed.psbt**. The computer handles file transfer and
broadcast. USB is disconnected while the seed is entered and while signing.

## Install

1. Back up the iPod. If you have yet to install the Rockbox bootloader, use
   Rockbox Utility and select **iPod Video**. The iPod storage must be FAT32.
   Restoring or reformatting a device can erase files.
2. Use the matching Rockbox firmware included in this kit. This demo build
   packages the signer as its only plugin. Back up an existing `.rockbox`
   folder first so you can restore your previous build and settings.
   Extract the firmware ZIP to the top level of the iPod volume so its
   `.rockbox` folder is directly inside that volume. Safely eject, unplug, and
   reboot into Rockbox.
3. In Rockbox, open **Plugins → Apps → ColdPod**. If you launch it from the
   file browser instead, the plugin is at
   `/.rockbox/rocks/apps/ColdPod.rock`.
   The welcome screen advances automatically. Press **Center** to skip it.
   Use **Center** for 12 words, **Left** for 18, or **Right** for 24.
   For each word, spin the wheel to choose the next letter and press **Center**
   to add it. As soon as the complete word shown matches your phrase, press
   **Play** to confirm it. **Left** removes a letter or returns to the previous
   word. The last confirmation opens the deposit screen.

[Rockbox installation documentation](https://github.com/Rockbox/rockbox/blob/54a7d69773d6b48eb4217a9a08571a8bcff04d40/manual/getting_started/installation.tex)

### Update the existing demo build

Extract `ColdPod-Update.zip` at the top level of the iPod. It places the
plugin and its fonts inside `.rockbox`. If upgrading an earlier demo, remove
`Bitcoin Signer.rock` or `ipod_signer.rock` from `/.rockbox/rocks/apps/` if
present so the menu has a single entry.

## Rehearse with no funds

1. Copy `demo/unsigned.psbt` and `demo/seed.txt` to the top level of the iPod,
   then eject and unplug it. Move an older `signed.psbt` off the iPod if you
   already ran the rehearsal.
2. Open the signer, press **Play** to choose **Load seed.txt**, and press
   **Center** to confirm. The file contains the **public** BIP84 test phrase
   below, which you can also enter with the click wheel. Never fund an address
   derived from this phrase.

   ```text
   abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon about
   ```

3. The iPod should show receiving address
   `bc1qcr8te4kr609gcawutmrza0j4xv80jy8z306fyu`.
   Press **Play** to enlarge the QR, then **Menu** to return. Press **Center**
   to open the transaction. Confirm a send of **9,750 sat** and a fee of
   **250 sat**, then hold **Play** until **Saved signed.psbt** appears. The transaction uses a fictional
   previous output.
4. Exit the plugin. Copy `signed.psbt` from the iPod to the kit folder and run
   the following on a computer with Python 3 and OpenSSL. Expect `Verified OK`.

   ```sh
   python3 source/verify-fixture.py demo/unsigned.psbt signed.psbt
   ```

## Upload a seed file

Put `seed.txt` at the top level of the iPod, beside `unsigned.psbt`. Use plain
text with 12, 18, or 24 lowercase English BIP39 words. Spaces and line breaks
are accepted. Leave the optional BIP39 passphrase empty. Eject and unplug the
iPod, open the signer, and press **Play** to open the import screen. Press
**Center** to load the file, or **Play** to reveal up to eight words at a time.
Use the wheel to change pages and **Menu** to hide them and return to import.
Compare the deposit address with the first native SegWit receive address from
your seed before sending anything to it.

The file contains the full spending secret in plaintext and stays on the iPod
after import. Deleting it later may leave recoverable copies on the iPod or
computer. Use the bundled public file for the rehearsal and a separate,
disposable seed for any funded demo. For a seed you intend to keep using, use
the click wheel or a dedicated hardware signer. Never share a real seed here.

## Use saved recipients

Keep a plain-text `recipients.tsv` file on your computer with one name and
address per line, separated by a single tab. Names use 1–24 printable ASCII
characters. Addresses must be 42-character mainnet `bc1q` P2WPKH addresses.
See `demo/recipients.tsv` for the format.

For the supplied rehearsal, run `./demo/choose-recipient.sh` from the kit.
Choose **Nora Chen**, **Mateo Rivera**, or **Priya Shah** by number. These are
fictional names paired with public test addresses. Nora is the recipient in
the bundled `demo/unsigned.psbt`. The script saves your choice as `unsigned.psbt`
in your current directory. Copy that file to the iPod beside `recipients.tsv`,
and move the previous `signed.psbt` to an archive name before repeating.

For your own file, pass `--choose-recipient --recipients recipients.tsv` or
`--recipient "My wallet" --recipients recipients.tsv` to
`source/make-sweep.py` in place of `--destination RECEIVING_ADDRESS`. The helper
looks up the address and puts it in the transaction. Copy the same list to
the top level of the iPod to see matching names in the review screen. The
iPod always shows the full address committed by the transaction. Verify
that address, amount, and fee before signing. The list provides labels and
does not change a transaction that has already been prepared.

### Choose on the iPod

For the rehearsal, copy `demo/unsigned/` and `demo/recipients.tsv` to the
top level of the iPod so the paths are `/unsigned/` and `/recipients.tsv`.
After loading the rehearsal seed, press **Center** from Receive. Use the
wheel to select Nora, Mateo, or Priya and press **Center** to review.

The chooser opens each prepared transaction to verify it belongs to the
loaded seed before listing it. Each option comes from its own PSBT. A signed
copy goes to the top level as `signed-` plus the original filename, for
example `signed-01 - Nora Chen.psbt`. ColdPod keeps existing signed files.

You can prepare your own drafts with `source/make-sweep.py` and put them in
`/unsigned/`. ColdPod lists up to 12 eligible `.psbt` files with filenames up
to 40 bytes, and falls back to the top-level `unsigned.psbt` when the folder
contains no eligible drafts. The iPod needs one prepared transaction per
choice. The recipient list alone supplies display names.

The supplied drafts spend the same fictional output. Use them only for the
no-funds rehearsal. For a real transaction, select the one draft you intend
to sign and broadcast.

## Run the small mainnet demo

1. Generate a fresh English BIP39 seed with a trusted offline wallet and back
   it up. Use an empty BIP39 passphrase for this demo. Enter the words directly
   on the disconnected iPod. Record the deposit address and compare it with
   the first native SegWit receive address in the trusted offline wallet.
   This also confirms your backup can recover the key. Exit the plugin.
2. Fund that address with one small output. Record the funding transaction ID,
   output index and exact value in satoshis. Use a receiving address you
   control in a separate wallet. For this demo its address must be a 42-character
   mainnet `bc1q` address. Choose a fee in satoshis that leaves a spendable output.
3. Prepare the unsigned transaction with the included helper. Substitute the
   values for the funding output and destination. The helper takes public
   information only.

   ```sh
   python3 source/make-sweep.py \
     --txid FUNDING_TRANSACTION_ID --vout OUTPUT_INDEX \
     --input-sat FUNDED_AMOUNT --source IPOD_ADDRESS \
     --destination RECEIVING_ADDRESS --fee-sat FEE_AMOUNT
   ```

4. Copy the resulting `unsigned.psbt` to the iPod's top-level folder. Move any
   existing `signed.psbt` off the iPod so the new signature has its own file.
   Eject and unplug the iPod. Open the plugin, enter the seed again, and press
   Center on the deposit screen. Check the full recipient address, amount, and
   fee. Hold **Play** for one second to sign. Wait for **Saved signed.psbt**.
5. Copy `signed.psbt` back to your computer. Open it in a PSBT-capable wallet
   that can finalize and broadcast it, or use a synced Bitcoin Core node.
   With Bitcoin Core, convert the binary file to the Base64 input its RPC
   expects.

   ```sh
   PSBT=$(python3 -c 'import base64; print(base64.b64encode(open("signed.psbt", "rb").read()).decode())')
   bitcoin-cli finalizepsbt "$PSBT"
   ```

   Expect `"complete": true`. Copy the returned `hex` and check it with
   `bitcoin-cli testmempoolaccept '["YOUR_TRANSACTION_HEX"]'`. If it reports
   `"allowed": true` and the transaction details match what you approved, use
   `bitcoin-cli sendrawtransaction YOUR_TRANSACTION_HEX` to broadcast.

   [Finalize a PSBT](https://bitcoincore.org/en/doc/30.0.0/rpc/rawtransactions/finalizepsbt/) ·
   [Check before broadcasting](https://bitcoincore.org/en/doc/30.0.0/rpc/rawtransactions/testmempoolaccept/)

## Scope and verification

The plugin accepts the narrow PSBT v0 format produced by the included helper.
It checks that the previous output script belongs to the derived key and
signs with SIGHASH_ALL. The signature commits to the supplied input amount.
Bitcoin nodes require that amount to match the actual previous output for the
signature to validate. The receiving address can be presented as a Bitcoin
URI QR code. Transaction files transfer over USB.

The plugin erases its seed input buffer, cryptographic worker stack and key
structure after use. Rockbox and the iPod hardware have not been audited as a
wallet. The phrase is visible during entry. Use a dedicated seed for the demo.

Verification included a BIP84 reference address check, malformed and truncated
PSBT checks, and independent OpenSSL verification of the BIP143 signature for
the bundled fixture. The plugin was cross-compiled for the iPod Video. Physical
hardware operation and a live mainnet transaction were not tested.

## Build from source

Use the `source/` directory in this kit. The firmware was built from
[Rockbox commit 54a7d69773d6](https://github.com/Rockbox/rockbox/tree/54a7d69773d6b48eb4217a9a08571a8bcff04d40),
with [Trezor Crypto core/v2.9.3](https://github.com/trezor/trezor-firmware/tree/core/v2.9.3/crypto)
and [libsecp256k1 v0.7.1](https://github.com/bitcoin-core/secp256k1/tree/v0.7.1).
The source includes the [Nayuki QR encoder v1.8.0](https://github.com/nayuki/QR-Code-generator/tree/v1.8.0/c).
Use the corresponding source trees and Rockbox's ARM toolchain. From the kit
directory, with the source trees beside it:

```sh
./source/test-host.sh ../trezor-firmware/crypto ../secp256k1
./source/install-source.sh ../rockbox ../trezor-firmware/crypto ../secp256k1
mkdir ipod-build
cd ipod-build
../../rockbox/tools/configure --target=ipodvideo --type=n --plugins=ipod_signer
make -j8 "$PWD/sysfont.h" "$PWD/lang_enum.h"
make -j8 "$PWD/apps/core_asmdefs.h"
make -j8 zip
cd ..
./source/pack-rockbox.sh ../rockbox ipod-build .
```

The packaging step creates the full firmware and the update ZIP under
the **ColdPod** menu name. The plug-in
source is GPL-2.0-or-later. The imported libraries retain their upstream
licenses.
