"""Root certificate bundle of the update from GitHub (scripts/cert_bundle.py).

The firmware checks GitHub's TLS chain against this bundle: a malformed or
unsorted bundle would make every update check fail on the turret, where it
cannot be debugged. These tests read the real certs/cacert.pem.
"""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch
import warnings

from cryptography import x509
from cryptography.utils import CryptographyDeprecationWarning
from cryptography.hazmat.primitives import serialization

PROJECT = Path(__file__).resolve().parents[2]
with patch.object(sys, "path", [str(PROJECT / "scripts"), *sys.path]):
    import cert_bundle

# One Mozilla root has a non-positive serial number: accepted by mbedTLS, only
# a warning here.
warnings.filterwarnings("ignore", category=CryptographyDeprecationWarning)

PEM = (PROJECT / "certs" / "cacert.pem").read_text(encoding="ascii")

# Roots GitHub's servers chained to on 14.12.2026 (openssl s_client).
GITHUB_ROOTS = {
    "github.com": "USERTrust ECC Certification Authority",
    "release-assets.githubusercontent.com": "ISRG Root X1",
}


class CertBundleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.certificates = cert_bundle.read_pem(PEM)
        cls.bundle = cert_bundle.build_bundle(cls.certificates)
        cls.entries = cert_bundle.read_bundle(cls.bundle)

    def test_every_certificate_is_in_the_bundle(self):
        self.assertGreater(len(self.certificates), 100)
        self.assertEqual(len(self.entries), len(self.certificates))
        self.assertEqual(int.from_bytes(self.bundle[:2], "big"), len(self.certificates))

    def test_sorted_by_subject_for_the_binary_search(self):
        names = [name for name, _ in self.entries]
        self.assertEqual(names, sorted(names))

    def test_same_fields_as_an_independent_parser(self):
        # ESP-IDF's gen_crt_bundle.py takes the subject and the public key with
        # the cryptography package: the bundle must hold the same bytes.
        expected = sorted(
            (cert.subject.public_bytes(),
             cert.public_key().public_bytes(serialization.Encoding.DER,
                                            serialization.PublicFormat.SubjectPublicKeyInfo))
            for cert in (x509.load_der_x509_certificate(der) for der in self.certificates))
        self.assertEqual(self.entries, expected)

    def test_github_roots_are_present(self):
        subjects = {x509.load_der_x509_certificate(der).subject.rfc4514_string() for der in self.certificates}
        for host, common_name in GITHUB_ROOTS.items():
            with self.subTest(host=host):
                self.assertTrue(any(f"CN={common_name}" in subject for subject in subjects), common_name)

    def test_build_is_deterministic(self):
        self.assertEqual(cert_bundle.build_bundle(list(reversed(self.certificates))), self.bundle)

    def test_malformed_input_is_rejected(self):
        der = self.certificates[0]
        for broken in (b"\x31" + der[1:], der[:40], b"\x30\x85" + der[2:]):
            with self.subTest(broken=broken[:4]):
                with self.assertRaises((ValueError, IndexError)):
                    cert_bundle.subject_and_key(broken)
        with self.assertRaises(ValueError):
            cert_bundle.read_bundle(self.bundle + b"\x00")


if __name__ == "__main__":
    unittest.main()
