#ifndef RIW_CRYPTO_H
#define RIW_CRYPTO_H

#include <string>

// SHA-256 and the Ed25519 signature check, done in the app with libcrypto
// (which it links for https anyway) rather than with the openssl command,
// which not every system has. No Haiku API: tests/safety_test.cpp runs this
// on a development host.

// SHA-256 of a file, lower-case hex; empty when it cannot be read.
std::string Sha256OfFile(const std::string& path);

// SHA-256 of a string, lower-case hex.
std::string Sha256OfData(const std::string& data);

// Whether the base64 Ed25519 signature `signatureBase64` (whitespace
// allowed) over `data` holds for the PEM public key `publicKeyPEM`.
bool VerifyEd25519(const std::string& data, const std::string& signatureBase64,
	const std::string& publicKeyPEM);

// SHA-256 of a PEM public key's DER form, lower-case hex: the fingerprint the
// README gives. Empty when the PEM is not a key.
std::string PublicKeyFingerprint(const std::string& publicKeyPEM);

// Checks a SHA256SUMS list against its signature with each of the keys that
// sign pkgman.rainygirl.com (SafeOps.h: kTrustedKeys). Returns the index of
// the key that verified it (0 the signing key, 1 the backup), or -1.
int VerifySignedList(const std::string& sums, const std::string& signatureBase64);

#endif
