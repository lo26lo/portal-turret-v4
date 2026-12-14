"""Root certificate bundle for the update from GitHub (web/Updater.cpp).

Builds the bundle that WiFiClientSecure::setCACertBundle() reads (arduino-esp32
2.0.x, libraries/WiFiClientSecure/src/esp_crt_bundle.c; same format as
ESP-IDF 4.4's gen_crt_bundle.py):

    u16 count (big-endian)
    count times: u16 name length, u16 key length, subject (DER), SubjectPublicKeyInfo (DER)

sorted by subject, since the firmware looks up the issuer of the server's last
certificate by binary search (memcmp). Only the standard library: a minimal
DER reader takes the raw subject and key out of each certificate, as mbedTLS
compares the raw issuer bytes.
"""
import base64
import re

PEM_BLOCK = re.compile(r"-----BEGIN CERTIFICATE-----\s*(.*?)\s*-----END CERTIFICATE-----", re.S)


def read_pem(text):
    """The DER of every certificate in a PEM text, in order."""
    return [base64.b64decode("".join(block.split())) for block in PEM_BLOCK.findall(text)]


def _tlv(data, pos):
    """(tag, start of the value, end of the element) of the DER element at pos."""
    tag = data[pos]
    length = data[pos + 1]
    start = pos + 2
    if length & 0x80:
        count = length & 0x7F
        if not 1 <= count <= 4:
            raise ValueError("unsupported DER length at %d" % pos)
        length = int.from_bytes(data[start:start + count], "big")
        start += count
    end = start + length
    if end > len(data):
        raise ValueError("DER element past the end at %d" % pos)
    return tag, start, end


def subject_and_key(der):
    """Raw subject Name and SubjectPublicKeyInfo of an X.509 certificate."""
    tag, start, _ = _tlv(der, 0)
    if tag != 0x30:
        raise ValueError("not a certificate")
    tag, pos, end = _tlv(der, start)  # tbsCertificate
    if tag != 0x30:
        raise ValueError("no tbsCertificate")
    fields = []
    while pos < end:
        tag, _, next_pos = _tlv(der, pos)
        fields.append((tag, pos, next_pos))
        pos = next_pos
    if fields and fields[0][0] == 0xA0:  # [0] version
        fields = fields[1:]
    # serialNumber, signature, issuer, validity, subject, subjectPublicKeyInfo
    if len(fields) < 6 or fields[4][0] != 0x30 or fields[5][0] != 0x30:
        raise ValueError("unexpected tbsCertificate layout")
    return der[fields[4][1]:fields[4][2]], der[fields[5][1]:fields[5][2]]


def build_bundle(certificates):
    """The bundle bytes for a list of DER certificates."""
    entries = sorted(subject_and_key(der) for der in certificates)
    if len(entries) > 0xFFFF:
        raise ValueError("too many certificates")
    out = bytearray(len(entries).to_bytes(2, "big"))
    for name, key in entries:
        out += len(name).to_bytes(2, "big") + len(key).to_bytes(2, "big") + name + key
    return bytes(out)


def read_bundle(bundle):
    """[(subject, key)] read back from bundle bytes, as the firmware does."""
    count = int.from_bytes(bundle[:2], "big")
    pos, entries = 2, []
    for _ in range(count):
        name_len = int.from_bytes(bundle[pos:pos + 2], "big")
        key_len = int.from_bytes(bundle[pos + 2:pos + 4], "big")
        pos += 4
        entries.append((bundle[pos:pos + name_len], bundle[pos + name_len:pos + name_len + key_len]))
        pos += name_len + key_len
    if pos != len(bundle):
        raise ValueError("trailing bytes in the bundle")
    return entries
