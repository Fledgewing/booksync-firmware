// SPDX-License-Identifier: GPL-3.0-or-later
#include "PhaseHttp.h"

#include <Logging.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
namespace booksync::server {
namespace {
bool digest(std::string_view value) {
  if (value.size() != 32) return false;
  for (char c : value)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  return true;
}
__attribute__((noinline)) bool once(uint32_t& seen, unsigned field) {
  const uint32_t bit = uint32_t(1) << field;
  if (seen & bit) return false;
  seen |= bit;
  return true;
}
bool text(PhaseJson& json, std::string_view& out, size_t limit) {
  if (json.isNull()) {
    out = {};
    return json.null();
  }
  return json.text(out, limit);
}
bool integer(PhaseJson& json, uint64_t& out) {
  if (json.isNull()) {
    out = 0;
    return json.null();
  }
  return json.integer(out);
}
std::string_view route(AnnotationKind kind, bool ack) {
  if (kind == AnnotationKind::Bookmark)
    return ack ? "/koreader/plugin/bookmarks/exchange-ack" : "/koreader/plugin/bookmarks/exchange";
  return ack ? "/koreader/plugin/annotations/exchange-ack" : "/koreader/plugin/annotations/exchange";
}
unsigned phaseResultField(std::string_view key) {
  static constexpr std::string_view names[] = {
      "hash",      "accepted", "duplicates",    "watermark",  "statusSet", "status", "statusUpdatedAt",
      "ratingSet", "rating",   "reviewNoteSet", "reviewNote", "toApply",   "more",   "acked"};
  for (unsigned i = 0; i < 14; ++i)
    if (names[i] == key) return i;
  return 14;
}
MatchResult statusResult(int status) {
  return status == 0 || status >= 500 || status == 408 ? MatchResult::Uncertain : MatchResult::Unavailable;
}
}  // namespace
PhaseHttp::~PhaseHttp() {
  rowsFile_.close();
  http_.close();
}
bool PhaseHttp::begin() {
  unmatched_ = matchAbsent_ = false;
  http_.close();
  rowsFile_.close();
  payload_.close();
  json_.reset();
  count_ = next_ = 0;
  replyOffset_ = 0;
  more_ = rejected_ = false;
  status_ = 0;
  stats_ = {};
  state_ = {};
  row_ = {};
  if (!arena_ || capacity_ < ScratchBytes || !permitted_ || !permitted_() || login_.kind != LoginKind::Sync ||
      device_.id.empty() || device_.id.size() > 100 || device_.time.size() > 19)
    return false;
  for (char c : device_.id)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-')) return false;
  return payload_.begin();
}
bool PhaseHttp::envelope() {
  if (!payload_.textField("{\"deviceId\":", device_.id) ||
      !payload_.raw(",\"deviceModel\":\"BookSync\",\"pluginVersion\":\"booksync-fw-1\""))
    return false;
  return device_.time.empty() || (payload_.raw(",\"deviceTime\":") && payload_.text(device_.time));
}
bool PhaseHttp::book(std::string_view hash) {
  hash_ = hash;
  return digest(hash) && envelope() && payload_.raw(",\"books\":[{\"hash\":") && payload_.text(hash);
}
bool PhaseHttp::finishPayload() { return payload_.raw("}]}") && payload_.seal(); }
int PhaseHttp::read(void* raw, char* out, size_t size) { return static_cast<PhaseHttp*>(raw)->http_.read(out, size); }
bool PhaseHttp::writeRecord(void* raw, std::string_view value) {
  auto& self = *static_cast<PhaseHttp*>(raw);
  return self.permitted_() && self.rowsFile_.write(value.data(), value.size()) == value.size();
}
MatchResult PhaseHttp::perform(std::string_view path, ReplyKind kind) {
  if (!permitted_()) return MatchResult::Unavailable;
  status_ = http_.openStream(login_, "POST", path, payload_.body(), Catalog::MaxPageBytes);
  recordMutation();
  payload_.close();
  if (status_ != 200 && status_ != 201) {
    const auto result = statusResult(status_);
    http_.close();
    return result;
  }
  if (kind == ReplyKind::Annotations) {
    rowsFile_ = Storage.open(ReplyPath, O_WRONLY | O_CREAT | O_TRUNC);
    if (!rowsFile_) {
      LOG_ERR("BPH", "Cannot create phase reply spool");
      http_.close();
      return MatchResult::Uncertain;
    }
  }
  auto& json = json_;
  const bool decoded = decode(json, kind) && json.done();
  const bool framed = decoded && http_.finish() == status_;
  const bool closed = rowsFile_.close();
  http_.close();
  if (!decoded || !framed || !closed || !permitted_()) {
    LOG_ERR("BPH", "Incomplete phase reply");
    return MatchResult::Uncertain;
  }
  matchAbsent_ = kind == ReplyKind::Match && !count_ && (!rejected_ || unmatched_);
  return rejected_ ? MatchResult::Unavailable : MatchResult::Ok;
}
bool PhaseHttp::decode(PhaseJson& json, ReplyKind kind) {
  if (!json.expect('{')) return false;
  bool first = true, found = false;
  uint32_t seen = 0;
  std::string_view key;
  while (json.next(first, '}')) {
    if (!json.key(key)) return false;
    if (key == (kind == ReplyKind::Match ? "matches" : "results")) {
      if (!once(seen, 0) || !results(json, kind)) return false;
      found = true;
    } else if (key == "unmatched" || key == "positionIncompatible") {
      const unsigned field = key == "unmatched" ? 1 : 2;
      if (!once(seen, field) || !json.expect('[')) return false;
      bool item = true;
      while (json.next(item, ']')) {
        if (kind == ReplyKind::Match && key == "unmatched") {
          std::string_view missing;
          if (unmatched_ || !json.text(missing, 32) || missing != hash_) return false;
          unmatched_ = true;
        } else if (!json.skip())
          return false;
        rejected_ = true;
      }
    } else if (!json.skip())
      return false;
  }
  return json.good() && found && !(kind == ReplyKind::Match && count_ && unmatched_);
}
bool PhaseHttp::results(PhaseJson& json, ReplyKind kind) {
  if (!json.expect('[')) return false;
  bool first = true;
  unsigned rows = 0;
  while (json.next(first, ']')) {
    if (++rows > (kind == ReplyKind::Match ? LifecycleMatch::MaxRows : 1)) return false;
    if (kind == ReplyKind::Match ? !match(json) : !result(json, kind)) return false;
  }
  return json.good() && (rows > 0 || kind == ReplyKind::Match);
}
bool PhaseHttp::match(PhaseJson& json) {
  if (count_ == matches_.size() || !json.expect('{')) return false;
  auto& value = matches_[count_];
  value = {};
  bool first = true;
  uint32_t seen = 0;
  std::string_view key;
  while (json.next(first, '}')) {
    if (!json.key(key)) return false;
    if (key == "hash") {
      if (!once(seen, 0) || !json.text(value.hash, 32) || value.hash != hash_) return false;
    } else if (key == "bookId") {
      if (!once(seen, 1) || !json.integer(value.bookId) || !value.bookId || value.bookId > INT64_MAX) return false;
    } else if (key == "bookFileId") {
      if (!once(seen, 2) || !json.integer(value.bookFileId) || !value.bookFileId || value.bookFileId > INT64_MAX)
        return false;
    } else if (key == "positionCompatible") {
      if (!once(seen, 3) || !json.boolean(value.positionCompatible)) return false;
    } else if (!json.skip())
      return false;
  }
  ++count_;
  return json.good() && (seen & 7) == 7;
}
bool PhaseHttp::result(PhaseJson& json, ReplyKind kind) {
  if (!json.expect('{')) return false;
  bool first = true;
  uint32_t seen = 0;
  uint64_t value = 0;
  std::string_view key, field;
  bool statusSet = false, ratingSet = false, reviewSet = false;
  while (json.next(first, '}')) {
    if (!json.key(key)) return false;
    const unsigned tag = phaseResultField(key);
    if (tag == 0) {
      if (!once(seen, 0) || !json.text(field, 32) || field != hash_) return false;
    } else if (kind == ReplyKind::Stats && tag >= 1 && tag <= 3) {
      if (!once(seen, tag) || !json.integer(value) || (tag != 3 && value > UINT32_MAX)) return false;
      if (tag == 1)
        stats_.accepted = uint32_t(value);
      else if (tag == 2)
        stats_.duplicates = uint32_t(value);
      else
        stats_.watermark = value;
    } else if (kind == ReplyKind::State && tag >= 4 && tag <= 10) {
      if (!once(seen, tag - 3)) return false;
      switch (tag) {
        case 4:
          if (!json.boolean(statusSet)) return false;
          break;
        case 5:
          if (!text(json, state_.status, 32)) return false;
          break;
        case 6:
          if (!text(json, state_.statusModified, 64)) return false;
          break;
        case 7:
          if (!json.boolean(ratingSet)) return false;
          break;
        case 8:
          if (!integer(json, value) || value > 5) return false;
          state_.rating = uint8_t(value);
          break;
        case 9:
          if (!json.boolean(reviewSet)) return false;
          break;
        case 10:
          if (!text(json, state_.reviewNote, LifecycleState::MaxReviewBytes)) return false;
          break;
      }
    } else if (kind == ReplyKind::Annotations && tag == 11) {
      if (!once(seen, 1) || !changes(json)) return false;
    } else if (kind == ReplyKind::Annotations && tag == 12) {
      if (!once(seen, 2) || !json.boolean(more_)) return false;
    } else if (kind == ReplyKind::Ack && tag == 13) {
      if (!once(seen, 1) || !json.integer(value)) return false;
    } else if (!json.skip())
      return false;
  }
  if (!json.good() || !(seen & 1)) return false;
  if (kind == ReplyKind::Stats) return (seen & 15) == 15;
  if (kind == ReplyKind::Annotations) return (seen & 7) == 7;
  if (kind == ReplyKind::Ack) return (seen & 3) == 3;
  state_.statusKnown = statusSet;
  state_.statusModified = state_.statusModified.substr(0, 10);
  state_.ratingKnown = seen & (uint32_t(1) << 4);
  if (!ratingSet) state_.rating = 0;
  state_.reviewKnown = seen & (uint32_t(1) << 6);
  state_.reviewSet = reviewSet;
  if (!reviewSet) state_.reviewNote = {};
  return (!statusSet || !state_.status.empty()) && (!ratingSet || (seen & (uint32_t(1) << 5))) &&
         (!reviewSet || (seen & (uint32_t(1) << 7)));
}
MatchReply PhaseHttp::check(const SyncWriterToken&, const MatchQuery& query, bool) {
  if (!begin() || !digest(query.hash) || query.title.size() > 2048 || query.authors.size() > 2048 || !envelope() ||
      !payload_.textField(",\"hashes\":[", query.hash) || !payload_.textField("],\"books\":[{\"hash\":", query.hash) ||
      !payload_.textField(",\"title\":", query.title) || !payload_.textField(",\"authors\":", query.authors) ||
      !payload_.raw(",\"source\":\"current_file\""))
    return {};
  hash_ = query.hash;
  if (query.lastOpen && (!payload_.integerField(",\"lastOpen\":", query.lastOpen))) return {};
  if (!finishPayload()) return {};
  const auto result = perform("/koreader/plugin/match-check", ReplyKind::Match);
  return {result, result == MatchResult::Ok ? matches_.data() : nullptr, result == MatchResult::Ok ? count_ : 0,
          matchAbsent_};
}
StatsReply PhaseHttp::upload(const SyncWriterToken&, const StatsQuery& query, bool) {
  if (!begin() || !query.events || !query.count || query.count > LifecycleStats::Batch || !query.bookFileId ||
      !book(query.hash) || !payload_.integerField(",\"bookFileId\":", query.bookFileId) ||
      !payload_.raw(",\"events\":["))
    return {};
  for (size_t i = 0; i < query.count; ++i) {
    const auto& e = query.events[i];
    if (!e.startTime || !e.totalPages || e.page > e.totalPages || e.durationSeconds > 86400 ||
        (i && !payload_.raw(",")) || !payload_.integerField("{\"page\":", e.page) ||
        !payload_.integerField(",\"startTime\":", e.startTime) ||
        !payload_.integerField(",\"durationSeconds\":", e.durationSeconds) ||
        !payload_.integerField(",\"totalPages\":", e.totalPages) || !payload_.raw("}"))
      return {};
  }
  if (!payload_.raw("]") || !finishPayload()) return {};
  const auto result = perform("/koreader/plugin/page-stats", ReplyKind::Stats);
  stats_.result = result == MatchResult::Ok          ? StatsResult::Ok
                  : result == MatchResult::Uncertain ? StatsResult::Uncertain
                                                     : StatsResult::Unavailable;
  stats_.hash = query.hash;
  return stats_;
}
StateReply PhaseHttp::exchange(const SyncWriterToken&, const StateQuery& query, bool reconcile) {
  const bool mutate =
      !query.status.empty() || query.rating || query.ratingCleared || query.reviewPresent || query.reviewCleared;
  if (reconcile && mutate) return {StateResult::Uncertain, {}};
  if (!begin() || query.rating > 5 || query.status.size() > 32 || query.statusModified.size() > 64 ||
      query.reviewModified.size() > 64 || query.reviewNote.size() > LifecycleState::MaxReviewBytes || !book(query.hash))
    return {};
  if (!query.status.empty() &&
      (!payload_.textField(",\"status\":", query.status) ||
       (!query.statusModified.empty() && (!payload_.textField(",\"statusModified\":", query.statusModified)))))
    return {};
  if (query.rating && (!payload_.integerField(",\"rating\":", query.rating))) return {};
  if (query.ratingCleared && !payload_.raw(",\"ratingCleared\":true")) return {};
  if (query.reviewPresent && (!payload_.textField(",\"reviewNote\":", query.reviewNote))) return {};
  if (query.reviewCleared && !payload_.raw(",\"reviewCleared\":true")) return {};
  if ((query.reviewPresent || query.reviewCleared) && !query.reviewModified.empty() &&
      (!payload_.textField(",\"reviewModified\":", query.reviewModified)))
    return {};
  if (!finishPayload()) return {};
  const auto result = perform("/koreader/plugin/book-states", ReplyKind::State);
  return {result == MatchResult::Ok          ? StateResult::Ok
          : result == MatchResult::Uncertain ? StateResult::Uncertain
                                             : StateResult::Unavailable,
          state_};
}
ProgressReply PhaseHttp::request(const SyncWriterToken&, std::string_view method, std::string_view path,
                                 const ProgressQuery& query, bool reconcile) {
  if (query.deliver && reconcile) return {ProgressResult::Uncertain, {}};
  if (!begin() || !digest(query.hash)) return {};
  if (query.deliver) {
    if (!query.capturedAt || query.capturedAt > INT64_MAX || !std::isfinite(query.percentage) || query.percentage < 0 ||
        query.percentage > 1 || query.position.size() > LifecycleProgress::MaxPositionBytes ||
        !payload_.textField("{\"document\":", query.hash) || !payload_.raw(",\"percentage\":") ||
        !payload_.number(query.percentage) || !payload_.textField(",\"progress\":", query.position) ||
        !payload_.textField(",\"device\":\"BookSync\",\"device_id\":", device_.id) ||
        !payload_.integerField(",\"timestamp\":", query.capturedAt) || !payload_.raw("}") || !payload_.seal())
      return {};
    status_ = http_.openStream(login_, "PUT", path, payload_.body(), Catalog::MaxPageBytes);
    recordMutation();
  } else {
    payload_.close();
    status_ = http_.open(login_, "GET", path, {}, Catalog::MaxPageBytes);
  }
  payload_.close();
  if (status_ != 200 && status_ != 201 && !(status_ == 404 && !query.deliver)) {
    const auto result = statusResult(status_);
    http_.close();
    return {result == MatchResult::Uncertain ? ProgressResult::Uncertain : ProgressResult::Unavailable, {}};
  }
  if (status_ == 404 && !query.deliver) {
    // Error envelopes may contain an ISO timestamp, unrelated to position.
    // Absence comes from the complete status, never from decoding that body.
    int bytes = 0;
    do {
      bytes = http_.read(arena_, 128);
    } while (bytes > 0 && permitted_());
    const bool complete = bytes == 0 && http_.finish() == 404 && permitted_();
    http_.close();
    return {complete ? ProgressResult::Ok : ProgressResult::Uncertain, {}};
  }
  auto& json = json_;
  ProgressValues value;
  uint32_t seen = 0;
  std::string_view key, device, id;
  bool first = true;
  bool ok = json.expect('{');
  while (ok && json.next(first, '}')) {
    ok = json.key(key);
    if (!ok) break;
    if (key == "progress")
      ok = once(seen, 0) && text(json, value.position, LifecycleProgress::MaxPositionBytes);
    else if (key == "percentage") {
      ok = once(seen, 1);
      if (ok && json.isNull())
        ok = json.null();
      else if (ok) {
        ok = json.number(value.percentage) && value.percentage >= 0 && value.percentage <= 1;
        value.percentagePresent = true;
      }
    } else if (key == "timestamp")
      ok = once(seen, 2) && integer(json, value.timestamp) && value.timestamp <= INT64_MAX;
    else if (key == "device")
      ok = once(seen, 3) && text(json, device, 100);
    else if (key == "device_name")
      ok = once(seen, 4) && text(json, value.label, 100);
    else if (key == "device_id")
      ok = once(seen, 5) && text(json, id, 100);
    else
      ok = json.skip();
  }
  ok = ok && json.done() && http_.finish() == status_ && permitted_();
  http_.close();
  if (!ok) return {ProgressResult::Uncertain, {}};
  if (status_ == 404) return {ProgressResult::Ok, {}};
  value.present = true;
  value.web = device == "web";
  value.reset = id == "bookorbit-web" && value.percentagePresent && value.percentage == 0;
  if (value.label.empty()) value.label = device;
  return {ProgressResult::Ok, value};
}
bool PhaseHttp::emit(const AnnotationRow& row, AnnotationKind kind) {
  if (!payload_.textField("{\"datetime\":", row.datetime)) return false;
  if (!row.updated.empty() && (!payload_.textField(",\"datetimeUpdated\":", row.updated))) return false;
  if (!payload_.raw(kind == AnnotationKind::Bookmark ? ",\"pos\":" : ",\"pos0\":") || !payload_.text(row.start))
    return false;
  if (kind == AnnotationKind::Highlight) {
    if (!payload_.raw(",\"posFormat\":") || !payload_.text(row.format == "page" ? "pdf" : row.format)) return false;
  }
  const auto note = kind == AnnotationKind::Bookmark && (row.fields & Title) ? row.title : row.note;
  if (!payload_.textField(",\"note\":", note)) return false;
  struct Field {
    std::string_view prefix;
    std::string_view AnnotationRow::* value;
    bool highlight;
  };
  static constexpr Field fields[] = {
      {",\"pos1\":", &AnnotationRow::end, true},         {",\"drawer\":", &AnnotationRow::drawer, true},
      {",\"color\":", &AnnotationRow::color, true},      {",\"text\":", &AnnotationRow::text, true},
      {",\"chapter\":", &AnnotationRow::chapter, false},
  };
  for (const auto& field : fields) {
    const auto value = row.*field.value;
    if (!value.empty() && (!field.highlight || kind == AnnotationKind::Highlight) &&
        !payload_.textField(field.prefix, value))
      return false;
  }
  if (row.page && (!payload_.integerField(",\"pageno\":", row.page))) return false;
  return payload_.raw("}");
}
AnnotationReply PhaseHttp::exchange(const SyncWriterToken&, AnnotationKind kind, std::string_view hash,
                                    const AnnotationBatch& batch, bool complete, bool) {
  if (!begin() || batch.count > LifecycleAnnotations::MaxChanges || batch.keyCount > LifecycleAnnotations::MaxKeys ||
      (batch.count && !batch.rowReader && !batch.changes) ||
      (batch.keyCount && (!batch.keysIncluded || (!batch.keyReader && !batch.keys))) || !book(hash))
    return {};
  annotationKind_ = kind;
  if (batch.keysIncluded) {
    if (!payload_.raw(",\"keys\":[")) return {};
    for (size_t i = 0; i < batch.keyCount; ++i) {
      const auto* key = batch.keyReader ? batch.keyReader->at(i) : batch.keys + i;
      if (!key || !digest(key->key) || key->datetime.size() != 19 || (i && !payload_.raw(",")) ||
          !payload_.raw("{\"k\":") || !payload_.text(key->key) || !payload_.raw(",\"dt\":") ||
          !payload_.text(key->datetime) || !payload_.raw("}"))
        return {};
    }
    if (!payload_.raw("]")) return {};
  } else if (!payload_.raw(",\"keys\":[]"))
    return {};
  if (complete && batch.keysIncluded && !payload_.raw(",\"sidecarState\":\"known\"")) return {};
  if (!payload_.raw(",\"keysComplete\":") || !payload_.boolean(complete && batch.keysIncluded) ||
      !payload_.raw(",\"changes\":["))
    return {};
  for (size_t i = 0; i < batch.count; ++i) {
    const auto* row = batch.rowReader ? batch.rowReader->at(i) : batch.changes + i;
    if (!row || (i && !payload_.raw(",")) || !emit(*row, kind)) return {};
  }
  if (!payload_.raw("]") || !finishPayload()) return {};
  const auto result = perform(route(kind, false), ReplyKind::Annotations);
  return {result, nullptr, result == MatchResult::Ok ? count_ : 0, more_,
          result == MatchResult::Ok && count_ ? this : nullptr};
}
bool PhaseHttp::changes(PhaseJson& json) {
  if (!json.expect('{')) return false;
  bool first = true;
  uint32_t seen = 0;
  std::string_view key;
  while (json.next(first, '}')) {
    if (!json.key(key)) return false;
    const unsigned op = key == "add" ? 0 : key == "edit" ? 1 : key == "delete" ? 2 : 3;
    if (op == 3) {
      if (!json.skip()) return false;
      continue;
    }
    if (!once(seen, op) || !json.expect('[')) return false;
    bool item = true;
    while (json.next(item, ']'))
      if (count_ == LifecycleAnnotations::MaxRemoteChanges || !annotation(json, static_cast<AnnotationOp>(op)))
        return false;
  }
  return json.good();
}
bool PhaseHttp::annotation(PhaseJson& json, AnnotationOp op) {
  json.resetArena();
  row_ = {};
  row_.origin = AnnotationOrigin::Remote;
  row_.change.op = op;
  auto& row = row_.change.row;
  row.fields = 0;
  if (!json.expect('{')) return false;
  bool first = true;
  uint32_t seen = 0;
  uint64_t value = 0;
  std::string_view key;
  struct Field {
    std::string_view name;
    std::string_view AnnotationRow::* value;
    uint16_t flag, maximum;
    uint8_t bit;
  };
  // One flash-backed descriptor table shares bounded nullable-string decoding
  // instead of duplicating the same parser/duplicate-field branch per field.
  static constexpr Field fields[] = {
      {"datetime", &AnnotationRow::datetime, Date, 19, 2},
      {"datetimeUpdated", &AnnotationRow::updated, Updated, 19, 3},
      {"pos0", &AnnotationRow::start, Start, 4000, 4},
      {"pos", &AnnotationRow::start, Start, 4000, 4},
      {"pos1", &AnnotationRow::end, End, 4000, 5},
      {"posFormat", &AnnotationRow::format, Format, 32, 6},
      {"drawer", &AnnotationRow::drawer, Drawer, 32, 7},
      {"color", &AnnotationRow::color, Color, 32, 8},
      {"text", &AnnotationRow::text, Text, 10000, 9},
      {"note", &AnnotationRow::note, 0, 5000, 10},
      {"chapter", &AnnotationRow::chapter, Chapter, 500, 11},
      {"title", &AnnotationRow::title, Title, 500, 13},
      {"key", &AnnotationRow::key, 0, 32, 14},
  };
  while (json.next(first, '}')) {
    if (!json.key(key)) return false;
    if (key == "serverId") {
      if (!once(seen, 0) || !json.integer(row.serverId) || !row.serverId || row.serverId > INT64_MAX) return false;
    } else if (key == "version") {
      if (!once(seen, 1) || !integer(json, row.version) || row.version > INT64_MAX) return false;
    } else if (key == "pageno") {
      if (!once(seen, 12) || !integer(json, value) || value > UINT32_MAX) return false;
      row.page = uint32_t(value);
      row.fields |= Page;
    } else {
      const Field* selected = nullptr;
      for (const auto& field : fields)
        if (field.name == key) {
          selected = &field;
          break;
        }
      if (!selected) {
        if (!json.skip()) return false;
        continue;
      }
      if (!once(seen, selected->bit) || !text(json, row.*selected->value, selected->maximum)) return false;
      row.fields |= selected->flag;
      if (selected->flag == Format && row.format == "pdf") row.format = "page";
    }
  }
  if (!json.good() || !(seen & 1) || (op == AnnotationOp::Add && row.start.empty())) return false;
  char header[AnnotationRecordCodec::Header];
  if (!AnnotationRecordCodec::write(row_, {this, writeRecord}, header, sizeof(header))) return false;
  ++count_;
  return true;
}
const AnnotationChange* PhaseHttp::at(size_t index) {
  if (index == 0) {
    next_ = 0;
    replyOffset_ = 0;
  }
  if (index != next_ || index >= count_ || !permitted_()) return nullptr;
  auto file = Storage.open(ReplyPath, O_RDONLY);
  if (!file) return nullptr;
  bool ok = file.seekSet(replyOffset_) && file.read(arena_, 8) == 8;
  uint32_t size = 0;
  if (ok)
    for (unsigned i = 0; i < 4; ++i) size |= uint32_t(uint8_t(arena_[4 + i])) << (8 * i);
  ok = ok && size >= AnnotationRecordCodec::Header && size <= capacity_ &&
       size <= file.fileSize() - std::min<uint64_t>(replyOffset_, file.fileSize());
  if (ok) ok = file.read(arena_ + 8, size - 8) == static_cast<int>(size - 8);
  const bool closed = file.close();
  if (!ok || !closed || !permitted_() || !AnnotationRecordCodec::decode({arena_, size}, row_)) return nullptr;
  replyOffset_ += size;
  ++next_;
  return &row_.change;
}
bool PhaseHttp::receipt(const AnnotationReceipt& receipt, AnnotationKind kind) {
  if (!receipt.change || !receipt.change->row.serverId) return false;
  const auto& row = receipt.change->row;
  if (!payload_.integerField("{\"serverId\":", row.serverId) || !payload_.raw(",\"status\":") ||
      !payload_.text(receipt.applied ? "applied" : "failed"))
    return false;
  if (receipt.change->op != AnnotationOp::Delete) {
    if (kind == AnnotationKind::Highlight) {
      if (!payload_.integerField(",\"version\":", row.version) || !payload_.raw(",\"verified\":") ||
          !payload_.boolean(receipt.applied && receipt.verified))
        return false;
      if (!row.start.empty() && (!payload_.textField(",\"pos0\":", row.start))) return false;
      if (!row.end.empty() && (!payload_.textField(",\"pos1\":", row.end))) return false;
      if (!row.updated.empty() && (!payload_.textField(",\"datetimeUpdated\":", row.updated))) return false;
    } else {
      if (!row.key.empty() && (!payload_.textField(",\"key\":", row.key))) return false;
      if (!row.datetime.empty() && (!payload_.textField(",\"datetime\":", row.datetime))) return false;
      if (!row.start.empty() && (!payload_.textField(",\"pos\":", row.start))) return false;
    }
  }
  return payload_.raw("}");
}
MatchResult PhaseHttp::acknowledge(const SyncWriterToken&, AnnotationKind kind, std::string_view hash,
                                   const AnnotationApplied& applied) {
  if (applied.count > LifecycleAnnotations::MaxRemoteChanges || (applied.count && !applied.reader && !applied.rows))
    return MatchResult::Unavailable;
  // Both protocol acknowledgement arrays have a 200-row limit. Every complete
  // prefix is safe to repeat after a cut; the workspace retains ALL receipts
  // until every chunk succeeds. Never retire a partially acknowledged reply.
  constexpr size_t Batch = 200;
  for (size_t start = 0; start < std::max<size_t>(1, applied.count); start += Batch) {
    if (!begin() || !book(hash)) return start ? MatchResult::Uncertain : MatchResult::Unavailable;
    const size_t end = std::min(applied.count, start + Batch);
    for (unsigned group = 0; group < 2; ++group) {
      if (!payload_.raw(group ? "],\"deleted\":[" : ",\"applied\":[")) return MatchResult::Unavailable;
      bool first = true;
      // at(0) rewinds a durable receipt reader; walk a bounded prefix before
      // selecting this chunk instead of assuming random-access reader storage.
      for (size_t i = 0; i < end; ++i) {
        const auto* row = applied.reader ? applied.reader->at(i) : applied.rows + i;
        if (!row || !row->change) return MatchResult::Unavailable;
        if (i < start || (row->change->op == AnnotationOp::Delete) != (group == 1)) continue;
        if ((!first && !payload_.raw(",")) || !receipt(*row, kind)) return MatchResult::Unavailable;
        first = false;
      }
    }
    if (!payload_.raw("]") || !finishPayload()) return MatchResult::Unavailable;
    const auto result = perform(route(kind, true), ReplyKind::Ack);
    if (result != MatchResult::Ok) return result;
  }
  return MatchResult::Ok;
}
}  // namespace booksync::server
namespace booksync::server {
namespace {
std::string_view statusName(ReadingStatus status) {
  switch (status) {
    case ReadingStatus::Unread:
      return "unread";
    case ReadingStatus::Reading:
      return "reading";
    case ReadingStatus::Finished:
      return "read";
    case ReadingStatus::OnHold:
      return "on_hold";
    case ReadingStatus::Abandoned:
      return "abandoned";
    case ReadingStatus::WantToRead:
      return "want_to_read";
    default:
      return {};
  }
}
bool statusValue(std::string_view text, ReadingStatus& out) {
  if (text.empty()) {
    out = ReadingStatus::Unknown;
    return true;
  }
  for (auto status : {ReadingStatus::Unread, ReadingStatus::Reading, ReadingStatus::Finished, ReadingStatus::OnHold,
                      ReadingStatus::Abandoned, ReadingStatus::WantToRead, ReadingStatus::Rereading}) {
    if (statusName(status) == text) {
      out = status;
      return true;
    }
  }
  if (text == "rereading") {
    out = ReadingStatus::Rereading;
    return true;
  }
  return false;
}
}  // namespace
bool PhaseHttp::finishRoute(uint64_t book, std::string_view suffix, bool device) {
  if (!book || book > INT64_MAX) return false;
  const int n = std::snprintf(finishRoute_.data(), finishRoute_.size(), "/koreader/plugin/catalog/books/%llu",
                              static_cast<unsigned long long>(book));
  if (n <= 0 || size_t(n) + suffix.size() + device_.id.size() + 12 >= finishRoute_.size()) return false;
  size_t at = size_t(n);
  std::memcpy(finishRoute_.data() + at, suffix.data(), suffix.size());
  at += suffix.size();
  if (device) {
    constexpr std::string_view key = "?deviceId=";
    std::memcpy(finishRoute_.data() + at, key.data(), key.size());
    at += key.size();
    std::memcpy(finishRoute_.data() + at, device_.id.data(), device_.id.size());
    at += device_.id.size();
  }
  finishRoute_[at] = 0;
  return true;
}
FinishRemote PhaseHttp::finishReply(bool requireStatus, bool requireRating, uint64_t expectedBook) {
  if (status_ != 200 && status_ != 201) {
    const auto result = statusResult(status_);
    http_.close();
    return {result, {}};
  }
  auto& json = json_;
  FinishValues value;
  uint32_t seen = 0;
  uint64_t number = 0;
  std::string_view key, status;
  bool first = true;
  bool ok = json.expect('{');
  while (ok && json.next(first, '}')) {
    ok = json.key(key);
    if (!ok) break;
    if (key == "id")
      ok = once(seen, 0) && json.integer(number) && (!expectedBook || number == expectedBook);
    else if (key == "readStatus")
      ok = once(seen, 1) && text(json, status, 32) && statusValue(status, value.status);
    else if (key == "rating") {
      ok = once(seen, 2) && integer(json, number) && number <= 5;
      value.ratingKnown = ok;
      value.rating = uint8_t(number);
    } else
      ok = json.skip();
  }
  ok = ok && json.done() && http_.finish() == status_ && permitted_() && (!requireStatus || (seen & 2)) &&
       (!requireRating || (seen & 4));
  http_.close();
  return {ok ? MatchResult::Ok : MatchResult::Uncertain, value};
}
FinishRemote PhaseHttp::finishDetail(const SyncWriterToken&, uint64_t book) {
  if (!begin() || !finishRoute(book, {}, true)) return {};
  payload_.close();
  status_ = http_.open(login_, "GET", finishRoute_.data(), {}, Catalog::MaxPageBytes);
  return finishReply(true, false, book);
}
MatchResult PhaseHttp::finishStatus(const SyncWriterToken&, uint64_t book, ReadingStatus desired) {
  const auto status = statusName(desired);
  if (status.empty() || !begin() || !finishRoute(book, "/read-status", false) ||
      !payload_.textField("{\"status\":", status) || !payload_.raw("}") || !payload_.seal())
    return MatchResult::Unavailable;
  status_ = http_.openStream(login_, "PUT", finishRoute_.data(), payload_.body(), Catalog::MaxPageBytes);
  recordMutation();
  payload_.close();
  const auto reply = finishReply(true, false, 0);
  return reply.result == MatchResult::Ok && reply.value.status != desired ? MatchResult::Uncertain : reply.result;
}
MatchResult PhaseHttp::finishRating(const SyncWriterToken&, uint64_t book, uint8_t rating) {
  if (rating > 5 || !begin() || !finishRoute(book, "/rating", false) || !payload_.raw("{\"rating\":") ||
      !(rating ? payload_.integer(rating) : payload_.raw("null")) || !payload_.raw("}") || !payload_.seal())
    return MatchResult::Unavailable;
  status_ = http_.openStream(login_, "PUT", finishRoute_.data(), payload_.body(), Catalog::MaxPageBytes);
  recordMutation();
  payload_.close();
  const auto reply = finishReply(false, true, 0);
  return reply.result == MatchResult::Ok && reply.value.rating != rating ? MatchResult::Uncertain : reply.result;
}
}  // namespace booksync::server
