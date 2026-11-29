#pragma once
#include <openssl/pem.h>
#include <openssl/sha.h>

#include <memory>
#include <string>
#include <vector>

#include "booksync/server/bookorbit/NativeTrust.h"
#include "booksync/server/bookorbit/TransportTrust.h"
namespace trust_fixture {
inline std::string pem(size_t ordinal = 0) {
  std::string roots(booksync::server::defaultTransportRoots());
  const std::string end = "-----END CERTIFICATE-----\n";
  size_t start = 0;
  while (ordinal--) {
    const auto next = roots.find(end, start);
    if (next == roots.npos) return {};
    start = next + end.size();
  }
  const auto finish = roots.find(end, start);
  return finish == roots.npos ? std::string{} : roots.substr(start, finish + end.size() - start);
}
inline std::string record(std::string host, size_t ordinal = 0) {
  const auto certificate = pem(ordinal);
  auto bio =
      std::unique_ptr<BIO, decltype(&BIO_free)>(BIO_new_mem_buf(certificate.data(), certificate.size()), BIO_free);
  auto cert =
      std::unique_ptr<X509, decltype(&X509_free)>(PEM_read_bio_X509(bio.get(), nullptr, nullptr, nullptr), X509_free);
  if (!cert) return {};
  const int size = i2d_X509(cert.get(), nullptr);
  if (size <= 0) return {};
  std::vector<unsigned char> der(size);
  auto* next = der.data();
  if (i2d_X509(cert.get(), &next) != size) return {};
  unsigned char hash[32]{};
  SHA256(der.data(), der.size(), hash);
  std::string text(booksync::server::NativeTrust::RecordHeader);
  text += host + '\n';
  for (auto value : hash) {
    constexpr char hex[] = "0123456789abcdef";
    text += hex[value >> 4];
    text += hex[value & 15];
  }
  return text + '\n' + certificate;
}
}  // namespace trust_fixture
