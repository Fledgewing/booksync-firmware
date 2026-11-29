// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "booksync/server/bookorbit/NativeTrust.h"
#include "booksync/server/bookorbit/TransportTrust.h"
inline void runNativeTrustScenario() {
  const char* expected = std::getenv("BOOKSYNC_NATIVE_TRUST_EXPECT");
  if (!expected) return;
  using namespace booksync::server;
  const char* url = std::getenv("BOOKSYNC_NATIVE_TRUST_ORIGIN");
  const bool allowed = std::getenv("BOOKSYNC_NATIVE_TRUST_DENIED") == nullptr;
  NativeTrust trust;
  const auto permit = [] { return std::getenv("BOOKSYNC_NATIVE_TRUST_DENIED") == nullptr; };
  const bool prepared = url && trust.prepare(url, permit);
  bool ok = prepared == allowed;
  const auto state = std::strcmp(expected, "retained") == 0   ? TrustEvidence::RetainedAnchor
                     : std::strcmp(expected, "rejected") == 0 ? TrustEvidence::RejectedAnchor
                                                              : TrustEvidence::PublicRoots;
  ok = ok && trust.evidence() == state;
  if (state == TrustEvidence::RetainedAnchor) {
    const auto base = std::strlen(defaultTransportRoots());
    ok = ok && std::strncmp(trust.selectedRoots(), defaultTransportRoots(), base) == 0 &&
         std::strlen(trust.selectedRoots()) > base;
    NativeTrust other;
    ok = ok && other.prepare(url, permit) && std::strcmp(other.selectedRoots(), trust.selectedRoots()) == 0;
    trust.reset();
    ok = ok && other.evidence() == TrustEvidence::RetainedAnchor;
  } else {
    ok = ok && std::strcmp(trust.selectedRoots(), defaultTransportRoots()) == 0;
  }
  std::puts(ok ? "BookSync retained trust scenario PASS" : "BookSync retained trust scenario FAIL");
  std::fflush(stdout);
  std::_Exit(ok ? 0 : 1);
}
