#include "KOReaderCredentialStore.h"

#include <Logging.h>
#include <MD5Builder.h>
#include <Memory.h>
#include <ObfuscationUtils.h>

#include <cstring>

namespace {
// Default sync server URL. crosspoint-sync speaks the full KOSync protocol, so
// pointing at any other kosync server (e.g. https://sync.koreader.rocks:443)
// still works via the custom server URL setting.
constexpr char DEFAULT_SERVER_URL[] = "https://sync.crosspointreader.com";

// Default before config version 2. Configs saved without a version stamp and an
// empty serverUrl were implicitly syncing here — they get pinned on upgrade.
constexpr char LEGACY_DEFAULT_SERVER_URL[] = "https://sync.koreader.rocks:443";

// Bumped when a change to defaults would alter behavior for existing configs.
constexpr uint8_t CONFIG_VERSION = 3;
}  // namespace

void KOReaderCredentialStore::toJson(JsonDocument& doc) const {
  doc["cfgVersion"] = CONFIG_VERSION;
  if (accountSession) {
    const auto& s = *accountSession;
    auto session = doc["accountSession"].to<JsonObject>();
    session["version"] = 1;
    session["server"] = s.server.data();
    session["user"] = s.user.data();
    const auto wrap = [&](const char* token) {
      std::string scoped(s.server.data());
      scoped += '\n';
      scoped += token;
      auto encoded = obfuscation::obfuscateToBase64(scoped);
      for (auto& c : scoped) *static_cast<volatile char*>(&c) = 0;
      return encoded;
    };
    session["access_obf"] = wrap(s.access.data());
    session["refresh_obf"] = wrap(s.refresh.data());
    session["accessExpires"] = s.accessExpires.data();
    session["refreshExpires"] = s.refreshExpires.data();
    session["sessionId"] = s.sessionId;
    session["userId"] = s.userId;
  }
  // Serialize fields directly: public getters lazy-load and saveToFile() already
  // holds the store mutex. Calling a getter here could recursively load while locked.
  doc["username"] = username;
  doc["password_obf"] = obfuscation::obfuscateToBase64(password);
  doc["serverUrl"] = serverUrl;
  doc["serverType"] = static_cast<uint8_t>(serverType);
  auto headers = doc["headers"].to<JsonArray>();
  for (const auto& header : customHeaders) {
    auto entry = headers.add<JsonObject>();
    entry["name"] = header.name;
    entry["value_obf"] = obfuscation::obfuscateToBase64(header.value);
  }
  doc["matchMethod"] = static_cast<uint8_t>(matchMethod);
  doc["sendMetadata"] = sendMetadata;
  doc["syncStats"] = syncStats;
  doc["syncClippings"] = syncClippings;
  if (serverSupport != SyncServerSupport::UNKNOWN && !serverSupportUrl.empty()) {
    doc["serverSupport"] = static_cast<uint8_t>(serverSupport);
    doc["serverSupportUrl"] = serverSupportUrl;
  }
  doc["syncBehavior"] = static_cast<uint8_t>(syncBehavior);
}

bool KOReaderCredentialStore::fromJson(JsonVariantConst doc) {
  accountSession.reset();
  accountSessionUnreadable = false;
  auto saved = doc["accountSession"];
  if (saved.is<JsonObjectConst>() && saved["version"] == 1) {
    // <=2048 bytes, present-session lifetime; absent accounts cost one pointer.
    auto session = makeUniqueNoThrow<AccountSession>();
    bool valid = bool(session);
    const auto copy = [&](auto& out, const char* value) {
      if (!value || std::strlen(value) >= out.size()) return false;
      std::memcpy(out.data(), value, std::strlen(value));
      return true;
    };
    obfuscation::DecodeStatus accessStatus{}, refreshStatus{};
    auto accessWrapped = obfuscation::deobfuscateScopedTokenFromBase64(saved["access_obf"] | "", 1537, &accessStatus);
    auto refreshWrapped = obfuscation::deobfuscateScopedTokenFromBase64(saved["refresh_obf"] | "", 769, &refreshStatus);
    const std::string_view origin = saved["server"] | "";
    const auto unwrap = [&](const std::string& wrapped) -> std::string_view {
      if (wrapped.size() <= origin.size() || wrapped.compare(0, origin.size(), origin) ||
          wrapped[origin.size()] != '\n')
        return {};
      return std::string_view(wrapped).substr(origin.size() + 1);
    };
    const auto access = unwrap(accessWrapped), refresh = unwrap(refreshWrapped);
    if (valid) {
      valid = accessStatus == obfuscation::DecodeStatus::VALIDATED &&
              refreshStatus == obfuscation::DecodeStatus::VALIDATED && !access.empty() && !refresh.empty() &&
              access.find_first_of(std::string_view("\r\n\0", 3)) == access.npos &&
              refresh.find_first_of(std::string_view("\r\n\0", 3)) == refresh.npos &&
              copy(session->server, saved["server"] | "") && session->server[0] &&
              copy(session->user, saved["user"] | "") && session->user[0] &&
              copy(session->access, accessWrapped.c_str() + origin.size() + 1) &&
              copy(session->refresh, refreshWrapped.c_str() + origin.size() + 1) &&
              copy(session->accessExpires, saved["accessExpires"] | "") &&
              copy(session->refreshExpires, saved["refreshExpires"] | "");
      session->sessionId = saved["sessionId"] | uint64_t(0);
      session->userId = saved["userId"] | uint64_t(0);
      valid = valid && session->sessionId && session->userId;
    }
    for (auto& c : accessWrapped) *static_cast<volatile char*>(&c) = 0;
    for (auto& c : refreshWrapped) *static_cast<volatile char*>(&c) = 0;
    if (valid)
      accountSession = std::move(session);
    else {
      accountSessionUnreadable = true;
      LOG_ERR("KRS", "Account session unavailable or unreadable");
    }
  }
  if (!saved.isNull() && !accountSession) accountSessionUnreadable = true;
  std::string user = doc["username"] | "";

  bool needsResave = false;
  obfuscation::DecodeStatus status = obfuscation::DecodeStatus::INVALID;
  std::string pass = obfuscation::deobfuscateFromBase64(doc["password_obf"] | "", &status);
  if (status == obfuscation::DecodeStatus::LEGACY && !pass.empty()) {
    needsResave = true;
  }
  if (status == obfuscation::DecodeStatus::INVALID || status == obfuscation::DecodeStatus::EMPTY || pass.empty()) {
    pass = doc["password"] | "";
    if (!pass.empty()) needsResave = true;
  }
  if (status == obfuscation::DecodeStatus::INVALID && pass.empty()) {
    LOG_ERR("KRS", "Ignoring unreadable KOReader password");
  }

  setCredentials(user, pass);
  setServerUrl(doc["serverUrl"] | "");

  // The default server changed in config v2 (sync.koreader.rocks -> crosspoint-sync).
  // A pre-v2 config with credentials and no explicit URL was actively syncing
  // against the old default — pin that URL so the upgrade doesn't switch servers
  // out from under the user. Fresh setups get the new default.
  const uint8_t cfgVersion = doc["cfgVersion"] | (uint8_t)1;
  if (cfgVersion < 2) {
    if (getServerUrl().empty() && hasCredentials()) {
      LOG_DBG("KRS", "Pre-v2 config used the old default server; pinning %s", LEGACY_DEFAULT_SERVER_URL);
      setServerUrl(LEGACY_DEFAULT_SERVER_URL);
    }
    needsResave = true;  // stamp cfgVersion so this migration runs once
  }

  const auto type = doc["serverType"];
  if (cfgVersion < 3 || type.isNull()) {
    serverType = usesCrossPointSyncServer() ? KOReaderServerType::CROSSPOINT : KOReaderServerType::KOSYNC;
    needsResave = true;
  } else if (type.is<unsigned>() && type.as<unsigned>() <= 2) {
    serverType = static_cast<KOReaderServerType>(type.as<unsigned>());
  } else {
    serverType = KOReaderServerType::KOSYNC;
    needsResave = true;
  }
  customHeaders = {};
  size_t headerIndex = 0;
  for (JsonObjectConst entry : doc["headers"].as<JsonArrayConst>()) {
    if (headerIndex == customHeaders.size()) break;
    setCustomHeader(headerIndex++, entry["name"] | "", obfuscation::deobfuscateFromBase64(entry["value_obf"] | ""));
  }

  uint8_t method = doc["matchMethod"] | (uint8_t)0;
  if (method <= static_cast<uint8_t>(DocumentMatchMethod::BINARY)) {
    setMatchMethod(static_cast<DocumentMatchMethod>(method));
  } else {
    LOG_DBG("KRS", "Invalid matchMethod %u in JSON, resetting to FILENAME", method);
    setMatchMethod(DocumentMatchMethod::FILENAME);
  }
  setSendMetadata(doc["sendMetadata"] | usesCrossPointSyncServer());
  setSyncStats(doc["syncStats"] | false);
  setSyncClippings(doc["syncClippings"] | false);
  const uint8_t support = doc["serverSupport"] | (uint8_t)0;
  serverSupportUrl = doc["serverSupportUrl"] | "";
  serverSupport = support <= static_cast<uint8_t>(SyncServerSupport::UNSUPPORTED)
                      ? static_cast<SyncServerSupport>(support)
                      : SyncServerSupport::UNKNOWN;

  const JsonVariantConst behaviorValue = doc["syncBehavior"];
  const bool missingBehavior = behaviorValue.isNull();
  uint8_t behavior = behaviorValue | static_cast<uint8_t>(KOReaderSyncBehavior::ASK_EVERY_TIME);
  if (behavior <= static_cast<uint8_t>(KOReaderSyncBehavior::SMART)) {
    setSyncBehavior(static_cast<KOReaderSyncBehavior>(behavior));
    needsResave = needsResave || missingBehavior;
  } else {
    LOG_DBG("KRS", "Invalid syncBehavior %u in JSON, resetting to ASK_EVERY_TIME", behavior);
    setSyncBehavior(KOReaderSyncBehavior::ASK_EVERY_TIME);
    needsResave = true;
  }

  if (needsResave && !accountSessionUnreadable) {
    LOG_DBG("KRS", "Resaving KOReader credentials to update format");
    requestResave();
  }

  return !accountSessionUnreadable;
}

void KOReaderCredentialStore::setCredentials(const std::string& user, const std::string& pass) {
  ensureLoaded();
  username = user;
  password = pass;
}

std::string KOReaderCredentialStore::getMd5Password() const {
  ensureLoaded();
  if (password.empty()) {
    return "";
  }

  // Calculate MD5 hash of password using ESP32's MD5Builder
  MD5Builder md5;
  md5.begin();
  md5.add(password.c_str());
  md5.calculate();

  return md5.toString().c_str();
}

bool KOReaderCredentialStore::hasCredentials() const {
  ensureLoaded();
  return !username.empty() && !password.empty();
}

void KOReaderCredentialStore::setServerUrl(const std::string& url) {
  ensureLoaded();
  serverUrl = url;
}

std::string KOReaderCredentialStore::getBaseUrl() const {
  ensureLoaded();
  std::string url;
  if (serverUrl.empty()) {
    url = DEFAULT_SERVER_URL;
  } else if (serverUrl.find("://") == std::string::npos) {
    // Normalize URL: add http:// if no protocol specified (local servers typically don't have SSL)
    url = "http://" + serverUrl;
  } else {
    url = serverUrl;
  }

  // Strip trailing slashes to avoid double-slash in API paths
  while (!url.empty() && url.back() == '/') {
    url.pop_back();
  }

  return url;
}

bool KOReaderCredentialStore::usesCrossPointSyncServer() const { return getBaseUrl() == DEFAULT_SERVER_URL; }

SyncServerSupport KOReaderCredentialStore::getServerSupport() const {
  ensureLoaded();
  const std::string base = getBaseUrl();
  if (base == DEFAULT_SERVER_URL) return SyncServerSupport::SUPPORTED;
  // A changed URL (from the device or the web portal) invalidates what was learned.
  return base == serverSupportUrl ? serverSupport : SyncServerSupport::UNKNOWN;
}

void KOReaderCredentialStore::setServerSupport(const SyncServerSupport support) {
  ensureLoaded();
  std::string base = getBaseUrl();
  if (base == DEFAULT_SERVER_URL) return;  // Always supported; nothing to learn or persist.
  if (support == serverSupport && base == serverSupportUrl) return;
  serverSupport = support;
  serverSupportUrl = std::move(base);
  LOG_INF("KRS", "Sync server extensions: %s",
          support == SyncServerSupport::SUPPORTED     ? "supported"
          : support == SyncServerSupport::UNSUPPORTED ? "unsupported"
                                                      : "unknown");
  if (!saveToFile()) LOG_ERR("KRS", "Cannot save sync server support");
}

bool KOReaderCredentialStore::getSyncStats() const {
  ensureLoaded();
  return syncStats && getServerSupport() != SyncServerSupport::UNSUPPORTED;
}

bool KOReaderCredentialStore::getSyncClippings() const {
  ensureLoaded();
  return syncClippings && getServerSupport() != SyncServerSupport::UNSUPPORTED;
}

void KOReaderCredentialStore::setSyncStats(const bool enabled) {
  ensureLoaded();
  syncStats = enabled;
}

void KOReaderCredentialStore::setSyncClippings(const bool enabled) {
  ensureLoaded();
  syncClippings = enabled;
}

void KOReaderCredentialStore::setMatchMethod(DocumentMatchMethod method) {
  ensureLoaded();
  matchMethod = method;
}

void KOReaderCredentialStore::setSendMetadata(bool enabled) {
  ensureLoaded();
  sendMetadata = enabled;
}

void KOReaderCredentialStore::setSyncBehavior(KOReaderSyncBehavior behavior) {
  ensureLoaded();
  if (static_cast<uint8_t>(behavior) > static_cast<uint8_t>(KOReaderSyncBehavior::SMART)) {
    behavior = KOReaderSyncBehavior::ASK_EVERY_TIME;
  }
  syncBehavior = behavior;
}

void KOReaderCredentialStore::setServerType(KOReaderServerType type) {
  ensureLoaded();
  serverType = static_cast<unsigned>(type) <= 2 ? type : KOReaderServerType::KOSYNC;
}

bool KOReaderCredentialStore::setCustomHeader(size_t index, const std::string& name, const std::string& value) {
  ensureLoaded();
  if (index >= customHeaders.size() || !isValidHttpHeader(name, value)) {
    LOG_ERR("KRS", "Invalid custom HTTP header");
    return false;
  }
  customHeaders[index] = {name, name.empty() ? std::string{} : value};
  return true;
}

bool KOReaderCredentialStore::commitAccountSession(std::unique_ptr<AccountSession>& candidate) {
  ensureLoaded();
  std::lock_guard<std::mutex> lock(storeMutex);
  if (accountSessionUnreadable) return false;
  auto previous = std::move(accountSession);
  accountSession = std::move(candidate);
  JsonDocument doc;
  toJson(doc);
  if (writeDocToFile(getFilePath(), doc)) return true;
  candidate = std::move(accountSession);
  accountSession = std::move(previous);
  LOG_ERR("KRS", "Account session checkpoint failed");
  return false;
}

bool KOReaderCredentialStore::saveToFile() const {
  ensureLoaded();
  std::lock_guard<std::mutex> lock(storeMutex);
  if (accountSessionUnreadable) {
    LOG_ERR("KRS", "Unreadable credential store preserved");
    return false;
  }
  JsonDocument doc;
  toJson(doc);
  return writeDocToFile(getFilePath(), doc);
}
