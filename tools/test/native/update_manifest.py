"""Cases for update_manifest.cpp. The keys are made here, used once and never stored."""
import hashlib
import random
import sys

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

ORDER = 2**252 + 27742317777372353535851937790883648493
out = sys.stdout


def case(kind, good, key, signature, message):
    print(kind, int(good), key.hex(), signature.hex(), message.hex() or "-", file=out)


# RFC 8032, 7.1, tests 1 to 3.
for key, message, signature in (
    ("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
     "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"),
    ("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
     "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"),
    ("fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
     "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"),
):
    case("sig", True, bytes.fromhex(key), bytes.fromhex(signature), bytes.fromhex(message))

rng = random.Random(2026)
for length in list(range(0, 300, 7)) + [1000, 5000]:
    private = Ed25519PrivateKey.generate()
    key = private.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
    message = rng.randbytes(length)
    signature = private.sign(message)
    case("sig", True, key, signature, message)
    case("sig", False, key, signature, message + b"x")
    for target in ("key", "signature"):
        changed = bytearray(key if target == "key" else signature)
        changed[rng.randrange(len(changed))] ^= 1 << rng.randrange(8)
        case("sig", False, bytes(changed) if target == "key" else key,
             bytes(changed) if target == "signature" else signature, message)
    # The same signature with S + order must not pass as a second valid one.
    s = int.from_bytes(signature[32:], "little") + ORDER
    case("sig", False, key, signature[:32] + s.to_bytes(32, "little"), message)

private = Ed25519PrivateKey.generate()
key = private.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
sha = hashlib.sha256(b"abc").hexdigest()
head = "hydrothunder-update 1\nversion 2.1.0\n"
win = f"file windows-x64 3 {sha}\n"
good = head + win + f"file linux-x64 5 {sha}\n"
for ok, text in (
    (True, good), (True, head + win),
    (False, head), (False, good.rstrip("\n")), (False, good.replace("\n", "\r\n")),
    (False, good.replace("update 1", "update 2")), (False, good.replace("2.1.0", "v2.1.0")),
    (False, good.replace("2.1.0", "2.1")), (False, good.replace("2.1.0", "2.1.0-beta")),
    (False, head + win + win), (False, good + "run calc.exe\n"), (False, good + "\n"),
    (False, good.replace(" 3 ", " 0 ")), (False, good.replace(" 3 ", " -3 ")),
    (False, good.replace(" 3 ", " 99999999999999999999 ")), (False, good.replace(sha, sha.upper())),
    (False, good.replace(sha, sha[:-1])), (False, good.replace(sha, sha + " extra")),
    (False, "x" * 70000),
):
    data = text.encode()
    case("manifest", ok, key, private.sign(data), data)
case("manifest", False, key, private.sign(good.encode()), good.replace("2.1.0", "2.2.0").encode())
other = Ed25519PrivateKey.generate()
case("manifest", False, key, other.sign(good.encode()), good.encode())
case("manifest", False, bytes(32), private.sign(good.encode()), good.encode())
