#include "Crypto.h"

#include "SafeOps.h"

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <stdio.h>

namespace {

std::string
Hex(const unsigned char* bytes, size_t size)
{
	static const char kDigits[] = "0123456789abcdef";
	std::string out;
	for (size_t i = 0; i < size; i++) {
		out += kDigits[bytes[i] >> 4];
		out += kDigits[bytes[i] & 0xf];
	}
	return out;
}


bool
DecodeBase64(const std::string& text, std::string& out)
{
	std::string clean;
	for (size_t i = 0; i < text.size(); i++) {
		char c = text[i];
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
			clean += c;
	}
	if (clean.empty() || clean.size() % 4 != 0)
		return false;
	size_t padding = 0;
	if (clean[clean.size() - 1] == '=')
		padding++;
	if (clean[clean.size() - 2] == '=')
		padding++;
	out.assign(clean.size() / 4 * 3, '\0');
	int n = EVP_DecodeBlock((unsigned char*)&out[0],
		(const unsigned char*)clean.data(), (int)clean.size());
	if (n < 0 || (size_t)n < padding)
		return false;
	out.resize(n - padding);
	return true;
}


EVP_PKEY*
ReadPublicKey(const std::string& pem)
{
	BIO* bio = BIO_new_mem_buf(pem.data(), (int)pem.size());
	if (bio == NULL)
		return NULL;
	EVP_PKEY* key = PEM_read_bio_PUBKEY(bio, NULL, NULL, NULL);
	BIO_free(bio);
	return key;
}

} // namespace


std::string
Sha256OfFile(const std::string& path)
{
	FILE* file = fopen(path.c_str(), "rb");
	if (file == NULL)
		return std::string();
	EVP_MD_CTX* context = EVP_MD_CTX_new();
	bool ok = context != NULL
		&& EVP_DigestInit_ex(context, EVP_sha256(), NULL) == 1;
	unsigned char buffer[65536];
	size_t n;
	while (ok && (n = fread(buffer, 1, sizeof(buffer), file)) > 0)
		ok = EVP_DigestUpdate(context, buffer, n) == 1;
	if (ferror(file))
		ok = false;
	fclose(file);
	unsigned char digest[EVP_MAX_MD_SIZE];
	unsigned int size = 0;
	if (ok)
		ok = EVP_DigestFinal_ex(context, digest, &size) == 1;
	EVP_MD_CTX_free(context);
	return ok ? Hex(digest, size) : std::string();
}


std::string
Sha256OfData(const std::string& data)
{
	unsigned char digest[EVP_MAX_MD_SIZE];
	unsigned int size = 0;
	if (EVP_Digest(data.data(), data.size(), digest, &size, EVP_sha256(), NULL)
			!= 1)
		return std::string();
	return Hex(digest, size);
}


bool
VerifyEd25519(const std::string& data, const std::string& signatureBase64,
	const std::string& publicKeyPEM)
{
	std::string signature;
	if (!DecodeBase64(signatureBase64, signature) || signature.size() != 64)
		return false;
	EVP_PKEY* key = ReadPublicKey(publicKeyPEM);
	if (key == NULL)
		return false;
	bool ok = false;
	if (EVP_PKEY_id(key) == EVP_PKEY_ED25519) {
		EVP_MD_CTX* context = EVP_MD_CTX_new();
		ok = context != NULL
			&& EVP_DigestVerifyInit(context, NULL, NULL, NULL, key) == 1
			&& EVP_DigestVerify(context,
				(const unsigned char*)signature.data(), signature.size(),
				(const unsigned char*)data.data(), data.size()) == 1;
		EVP_MD_CTX_free(context);
	}
	EVP_PKEY_free(key);
	return ok;
}


std::string
PublicKeyFingerprint(const std::string& publicKeyPEM)
{
	EVP_PKEY* key = ReadPublicKey(publicKeyPEM);
	if (key == NULL)
		return std::string();
	unsigned char* der = NULL;
	int size = i2d_PUBKEY(key, &der);
	EVP_PKEY_free(key);
	if (size <= 0)
		return std::string();
	std::string fingerprint = Sha256OfData(std::string((const char*)der, size));
	OPENSSL_free(der);
	return fingerprint;
}


int
VerifySignedList(const std::string& sums, const std::string& signatureBase64)
{
	for (int i = 0; i < safeops::kTrustedKeyCount; i++) {
		if (VerifyEd25519(sums, signatureBase64, safeops::kTrustedKeys[i]))
			return i;
	}
	return -1;
}
