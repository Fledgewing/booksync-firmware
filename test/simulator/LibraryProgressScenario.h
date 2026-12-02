// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <ArduinoJson.h>
#include <KOReaderDocumentId.h>
#include <Logging.h>
#include <TrustedTime.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include "CrossPointSettings.h"
#include "activities/Activity.h"
#include "activities/reader/BookReadingStats.h"
#include "activities/reader/GlobalReadingStats.h"
#include "booksync/reader/Completion.h"
#include "booksync/server/bookorbit/LiveAdapter.h"
#include "booksync/server/bookorbit/LiveSync.h"
#include "booksync/services/Account.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/system/CatalogScreen.h"
#include "booksync/system/LibrarySync.h"
#include "booksync/system/NetworkPhase.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace libraryProgressScenario {
using namespace booksync;
inline constexpr const char* names[] = {"Alpha progress", "Beta complete", "Gamma finished", "Delta absent"};
struct Http final : server::HttpPort {
  std::array<std::string, 4> hashes;
  std::array<unsigned, 4> progress{}, states{}, writes{};
  std::string response;
  size_t offset = 0;
  int status = 200;
  unsigned unexpected = 0;
  bool lowerCompletion = false;
  Http() {
    for (unsigned i = 0; i < 4; ++i) hashes[i] = KOReaderDocumentId::calculate(std::string("/") + names[i] + ".txt");
  }
  int open(const server::HttpLogin&, const char* method, std::string_view route, std::string_view body,
           size_t) override {
    offset = 0;
    status = 200;
    JsonDocument json;
    if (!body.empty() && deserializeJson(json, body.data(), body.size())) {
      ++unexpected;
      return 400;
    }
    if (route == "/koreader/plugin/catalog/dashboard") {
      // #125 asks for the same catalog's bounded browse totals. Model that
      // neutral read without weakening the per-book sync/unexpected-call checks.
      response = R"({"totalBooks":4,"browseCounts":{"authors":0,"series":0,"collections":0,"libraries":0,"smartScopes":0,"inProgress":4}})";
    } else if (route.find("/catalog/manifest") != route.npos || route.find("/catalog/books?") != route.npos) {
      response = "{\"items\":[";
      for (unsigned i = 0; i < 4; ++i) {
        if (i) response += ',';
        response += "{\"id\":" + std::to_string(i + 1) + ",\"title\":\"" + names[i] +
                    "\",\"readStatus\":\"reading\",\"hasCover\":false}";
      }
      response += "],\"total\":4,\"hasNext\":false}";
    } else if (route.find("/syncs/progress/") != route.npos) {
      const auto hash = route.substr(route.rfind('/') + 1);
      unsigned i = 0;
      for (; i < 4 && hash != hashes[i]; ++i) {
      }
      if (i == 4) {
        ++unexpected;
        return 400;
      }
      ++progress[i];
      if (i == 3) {
        status = 404;
        response = "{}";
      } else
        response = "{\"percentage\":" + std::string(i == 1 ? (lowerCompletion ? "0.2" : "1.0") : "0.45") +
                   ",\"progress\":\"/remote/anchor\",\"timestamp\":1735689900}";
    } else {
      const char* raw = json["books"][0]["hash"] | "";
      std::string hash(raw);
      unsigned i = 0;
      for (; i < 4 && hash != hashes[i]; ++i) {
      }
      if (route.find("/match-check") != route.npos) {
        if (i == 4)
          response = "{\"matches\":[],\"unmatched\":[\"" + hash + "\"]}";
        else
          response = "{\"matches\":[{\"hash\":\"" + hash + "\",\"bookId\":" + std::to_string(i + 1) +
                     ",\"bookFileId\":" + std::to_string(i + 11) + "}]}";
      } else if (i == 4) {
        ++unexpected;
        return 400;
      } else {
        std::string fields;
        if (route.find("/book-states") != route.npos) {
          if (json["books"][0]["status"].isNull() && json["books"][0]["rating"].isNull() &&
              json["books"][0]["ratingCleared"].isNull() && json["books"][0]["reviewCleared"].isNull() &&
              json["books"][0]["reviewNote"].isNull())
            ++states[i];
          else
            ++writes[i];
          fields = "\"statusSet\":true,\"status\":\"" +
                   std::string(i == 2   ? "finished"
                               : i == 3 ? "unread"
                                        : "reading") +
                   "\",\"statusUpdatedAt\":\"2025-01-01\",\"ratingSet\":false,\"rating\":null,\"reviewNoteSet\":false,"
                   "\"reviewNote\":null";
        } else if (route.find("exchange-ack") != route.npos)
          fields = "\"acked\":0";
        else if (route.find("/exchange") != route.npos)
          fields = "\"toApply\":{\"add\":[],\"edit\":[],\"delete\":[]},\"more\":false";
        else if (route.find("page-stats") != route.npos)
          fields = "\"accepted\":0,\"duplicates\":0,\"watermark\":0";
        else {
          ++unexpected;
          return 400;
        }
        response = "{\"results\":[{\"hash\":\"" + hash + "\"," + fields + "}]}";
      }
    }
    if (std::string_view(method) == "PUT") ++unexpected;
    return status;
  }
  int openStream(const server::HttpLogin& login, const char* method, std::string_view route, server::HttpBody body,
                 size_t maximum) override {
    std::string bytes;
    bytes.reserve(body.size);
    std::array<uint8_t, 128> chunk{};
    for (size_t at = 0; at < body.size;) {
      const auto n = body.read(body.context, at, chunk.data(), std::min(chunk.size(), body.size - at));
      if (!n) return 0;
      bytes.append(reinterpret_cast<char*>(chunk.data()), n);
      at += n;
    }
    return open(login, method, route, bytes, maximum);
  }
  int read(char* out, size_t capacity) override {
    const auto n = std::min(capacity, response.size() - offset);
    std::memcpy(out, response.data() + offset, n);
    offset += n;
    return int(n);
  }
  int finish() override { return offset == response.size() ? status : 0; }
  void close() override {}
};
inline bool synchronize(booksync::Library& library) {
  if (library.submit(Intent::Sync) != CommandStatus::Accepted) return false;
  bool started = false;
  const auto begin = std::chrono::steady_clock::now();
  while (std::chrono::steady_clock::now() - begin < std::chrono::seconds(90)) {
    networkAdmissionTick();
    librarySyncTick();
    started = started || librarySyncBusy();
    if (started && !librarySyncBusy() && !networkAdmission().busy()) return library.catalogSummary().online;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return false;
}
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_NORMAL_PROGRESS_SCENARIO");
  if (!output) return false;
  static unsigned frame = 0;
  static Http* http = nullptr;
  static Account* account = nullptr;
  static bool good = true;
  mappedInputManager.simulatorClearInputFrame();
  if (++frame == 1) {
    Storage.mkdir("/.crosspoint");
    for (const auto* title : names) {
      const std::string book =
          "/" + std::string(title) +
          (std::getenv("BOOKSYNC_NORMAL_PROGRESS_COMPLETION_ONLY") && title == names[0] ? ".TXT" : ".txt");
      const std::string cache = "/.crosspoint/txt_" + std::to_string(std::hash<std::string>{}(book));
      Storage.mkdir(cache.c_str());
      const auto progressPath = cache + "/progress.bin";
      if (Storage.exists(progressPath.c_str())) continue;
      auto position = Storage.open(progressPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
      const uint8_t bytes[] = {7, 0, 19, 0, 0, 0};  // Native TXT page 7, byte offset 19.
      good = good && position && position.write(bytes, sizeof(bytes)) == sizeof(bytes) && position.close();
    }
    if (std::getenv("BOOKSYNC_NORMAL_PROGRESS_COMPLETION_ONLY")) {
      SETTINGS.trackReadingStats = 1;
      const std::string book = "/" + std::string(names[0]) + ".TXT";
      good = good && reader::receiveCompletion(book) && reader::receiveCompletion(book) &&
             reader::bookCompleted(book) && GlobalReadingStats::load().completedBooks == 1;
      LOG_INF("BST", "BookSync incoming completion reboot %s", good ? "PASS" : "FAIL");
      std::fflush(nullptr);
      std::_Exit(good ? 0 : 10);
    }
    static Http transport;
    http = &transport;
    static server::LiveAdapter adapter(transport, server::runLiveSync);
    static Account identity(adapter);
    account = &identity;
    CredentialCapture capture;
    char secret[] = "0123456789abcdef0123456789abcdef";
    good = good && capture.capture(LoginKind::Sync, "synthetic-origin", "fixture", secret, 32, true) &&
           identity.restoreLogin(capture, identity.snapshot().ticket) == AuthError::None;
    AccountView view;
    view.ticket = identity.snapshot().ticket;
    view.available = view.syncSupported = view.syncReady = true;
    view.service = 1;
    publishAccountView(view);
    initializeLibrarySync(identity, adapter);
    enterLocalLibrary();
    setNetworkReading(false);
    trustedtime::adopt(1735689600);
    SETTINGS.trackReadingStats = 1;
    good = good && offlineLibrary().selectService({view.ticket, 1}) == CommandStatus::Accepted;
    good = good && synchronize(offlineLibrary());
    for (unsigned i = 0; i < 4; ++i) good = good && http->progress[i] == 1 && http->states[i] == 1 && http->writes[i] == 0;
    http->lowerCompletion = true;  // A later lower reply must never un-finish Beta.
    http->progress.fill(0);
    http->states.fill(0);
    good = good && synchronize(offlineLibrary());  // Normal repeated sync, not Full.
    for (unsigned i = 0; i < 4; ++i) good = good && http->progress[i] == 1 && http->states[i] == 1;
    good = good && http->unexpected == 0 && GlobalReadingStats::load().completedBooks == 2;
    if (!good) {
      LOG_ERR("BST", "Progress sync fixture failed before presentation: unexpected=%u completed=%lu",
              http->unexpected, static_cast<unsigned long>(GlobalReadingStats::load().completedBooks));
      std::_Exit(3);
    }
    showCatalogScene(renderer, mappedInputManager, offlineLibrary());
  }
  if (frame == 5) {
    RenderLock lock;
    auto* scene = catalogSceneController();
    if (!scene) std::_Exit(4);
    scene->browseCatalog(CatalogRoot::All);
  }
  if (frame < 40) return true;
  {
    RenderLock lock;
    workLocalLibrary();
    auto* scene = catalogSceneController();
    if (!scene) std::_Exit(5);
    scene->pollCatalog();
    const auto& result = scene->catalogResult();
    if (result.pending || result.availability != Availability::Ready) {
      if (frame > 500) std::_Exit(6);
      return true;
    }
    good = result.count == 4;
    unsigned finished = 0, percent = 0, absent = 0;
    for (unsigned i = 0; i < result.count; ++i) {
      const auto& e = result.entries[i];
      if (e.status == QueryShow::Finished && e.book.finished) ++finished;
      if (std::string_view(e.book.title.data()) == names[0] && e.book.progressKnown && e.book.progressPercent == 45)
        ++percent;
      if (std::string_view(e.book.title.data()) == names[3] && !e.book.progressKnown) ++absent;
    }
    good = good && finished == 2 && percent == 1 && absent == 1;
  }
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(7);
  {
    RenderLock lock;
    std::filesystem::create_directories(output);
    const auto path = std::filesystem::path(output) / "normal-sync-progress.pgm";
    auto* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(8);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
    // Same F20 port as EpubReaderActivity, twice: no duplicated global effect.
    const std::string book = "/" + std::string(names[0]) + ".txt";
    good = good && reader::receiveCompletion(book) && reader::receiveCompletion(book) &&
           GlobalReadingStats::load().completedBooks == 3;
  }
  LOG_INF("BST",
          "BookSync normal progress scenario %s: four matched, one unmatched, once per sync, two finished badges",
          good ? "PASS" : "FAIL");
  std::fflush(nullptr);
  std::_Exit(good ? 0 : 9);
}
}  // namespace libraryProgressScenario
