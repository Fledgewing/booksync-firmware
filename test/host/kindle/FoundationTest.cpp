// SPDX-License-Identifier: GPL-3.0-or-later
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "Protocol.h"
#include "booksync/services/Clock.h"
#include "booksync/services/SyncOwner.h"
#include "booksync/storage/Index.h"
using namespace booksync;
using namespace booksync::storage;
using namespace booksync::posix;
using namespace booksync::ipc;
namespace {
unsigned checks = 0;
#define CHECK(x)                                                             \
  do {                                                                       \
    ++checks;                                                                \
    if (!(x)) {                                                              \
      std::fprintf(stderr, "line %d: %s (errno %d)\n", __LINE__, #x, errno); \
      std::exit(1);                                                          \
    }                                                                        \
  } while (0)
struct Fixture {
  std::string dir;
  Fixture() {
#ifdef __APPLE__
    char path[] = "/private/tmp/bsXXXXXX";
#else
    char path[] = "/tmp/bsXXXXXX";
#endif
    char* p = ::mkdtemp(path);
    CHECK(p);
    dir = p;
    CHECK(Storage.mount(dir.c_str()));
  }
  ~Fixture() {
    setFault(nullptr);
    std::filesystem::remove_all(dir);
  }
};
constexpr PublishPaths paths{"/receipt", "/receipt.tmp", "/receipt.bak"};
bool valid(FsFile& f, void*) {
  char b[4];
  return f.fileSize() == 4 && f.read(b, 4) == 4 && (!memcmp(b, "old!", 4) || !memcmp(b, "new!", 4));
}
bool publish(const char* value) {
  FilePublish p(paths, valid);
  return p.begin(4) && p.write(value, 4) && p.finish();
}
std::string selected() {
  const auto s = FilePublish::select(paths, valid);
  CHECK(s == PublishedFile::Current || s == PublishedFile::Backup);
  auto f = Storage.open(s == PublishedFile::Current ? paths.current : paths.backup);
  char b[4];
  CHECK(f.read(b, 4) == 4);
  CHECK(f.close());
  return {b, 4};
}
void raw(const char* path, const std::string& bytes) {
  auto f = Storage.open(path, O_CREAT | O_WRONLY | O_TRUNC);
  CHECK(f);
  CHECK(f.write(bytes.data(), bytes.size()) == bytes.size());
  CHECK(f.sync());
  CHECK(f.close());
  CHECK(Storage.syncParent(path));
}
void storageTest() {
  Fixture f;
  CHECK(publish("old!"));
  CHECK(publish("new!"));
  CHECK(selected() == "new!");
  CHECK(Storage.mkdir("/dir"));
  raw("/dir/one", "a");
  raw("/dir/two", "bb");
  auto d = Storage.open("/dir");
  CHECK(d.isDirectory());
  auto first = d.openNextFile();
  CHECK(first);
  char name[16];
  CHECK(first.getName(name, sizeof(name)) > 0);
  CHECK(first.close());
  auto saved = d.directoryPosition();
  auto second = d.openNextFile();
  CHECK(second);
  CHECK(second.close());
  CHECK(d.seekDirectoryPosition(saved));
  auto repeated = d.openNextFile();
  CHECK(repeated);
  CHECK(repeated.close());
  CHECK(!d.openNextFile());
  CHECK(!d.iterationFailed());
  CHECK(d.close());
  CHECK(Storage.totalBytes() > Storage.usedBytes());
  auto stale = Storage.open("/dir/one", O_WRONLY);
  CHECK(stale);
  CHECK(Storage.mount(f.dir.c_str()));
  CHECK(stale.write("x", 1) == 0);
  CHECK(!stale.sync());
  CHECK(stale.close());

  // Compile and execute the existing index against the actual POSIX handles.
  Index index({"/index", "/index.tmp", "/index.bak"}, "/slot0", "/slot1");
  CHECK(index.recover());
}
struct Short {
  bool write = false, read = false, open = false, sync = false;
};
int shortIo(Operation op, bool after, size_t& limit, void* ctx) {
  if (after) return 0;
  auto& s = *static_cast<Short*>(ctx);
  bool* once = nullptr;
  if (op == Operation::Read) once = &s.read;
  if (op == Operation::Write) once = &s.write;
  if (op == Operation::Open) once = &s.open;
  if (op == Operation::FileSync) once = &s.sync;
  if (once && !*once) {
    *once = true;
    return EINTR;
  }
  if (op == Operation::Read || op == Operation::Write) limit = std::min<size_t>(limit, 1);
  return 0;
}
void shortTest() {
  Fixture f;
  Short s;
  setFault(shortIo, &s);
  CHECK(publish("new!"));
  CHECK(selected() == "new!");
  CHECK(s.write && s.read && s.open && s.sync);
}
struct FaultPlan {
  int at = -1, seen = 0, error = EIO;
  bool crash = false;
};
int planned(Operation, bool after, size_t&, void* ctx) {
  auto& p = *static_cast<FaultPlan*>(ctx);
  if (p.crash) {
    if (p.seen++ == p.at) ::_exit(86);
  } else if (!after && p.seen++ == p.at)
    return p.error;
  return 0;
}
void failureTest() {
  int operations = 0;
  {
    Fixture f;
    CHECK(publish("old!"));
    CHECK(publish("old!"));
    FaultPlan p;
    setFault(planned, &p);
    CHECK(publish("new!"));
    operations = p.seen;
  }
  for (int error : {ENOSPC, EROFS, ENODEV, EIO}) {
    for (int at = 0; at < operations; ++at) {
      Fixture f;
      CHECK(publish("old!"));
      CHECK(publish("old!"));
      FaultPlan p{at, 0, error, false};
      setFault(planned, &p);
      const bool ok = publish("new!");
      setFault(nullptr);
      const auto value = selected();
      CHECK(value == "old!" || value == "new!");
      if (ok) CHECK(value == "new!");
    }
  }
  Fixture f;
  CHECK(publish("old!"));
  const auto moved = f.dir + "-moved";
  auto live = Storage.open("/receipt", O_WRONLY);
  CHECK(live);
  CHECK(::rename(f.dir.c_str(), moved.c_str()) == 0);
  CHECK(live.write("X", 1) == 0);
  CHECK(!live.sync());
  CHECK(live.close());
  CHECK(!Storage.ready());
  CHECK(!Storage.open("/receipt"));
  CHECK(Storage.lastError() == ENODEV);
  CHECK(::rename(moved.c_str(), f.dir.c_str()) == 0);
  CHECK(selected() == "old!");
  std::printf("failure positions: %d x 4 errno classes\n", operations);
}
void crashTest() {
  int points;
  {
    Fixture f;
    CHECK(publish("old!"));
    CHECK(publish("old!"));
    FaultPlan p{-1, 0, EIO, true};
    setFault(planned, &p);
    CHECK(publish("new!"));
    points = p.seen;
  }
  for (int at = 0; at < points; ++at) {
    Fixture f;
    CHECK(publish("old!"));
    CHECK(publish("old!"));
    const pid_t pid = ::fork();
    CHECK(pid >= 0);
    if (!pid) {
      FaultPlan p{at, 0, EIO, true};
      setFault(planned, &p);
      publish("new!");
      ::_exit(0);
    }
    int status;
    CHECK(::waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 86);
    CHECK(Storage.mount(f.dir.c_str()));
    const auto value = selected();
    CHECK(value == "old!" || value == "new!");
  }
  std::printf("crash points: %d (before/after every POSIX publication syscall)\n", points);
}
Message capture(uint64_t request = 1, uint8_t token = 1) {
  Message m;
  m.command = Command::Capture;
  m.request = request;
  m.epoch = 7;
  m.view = 11;
  m.deadline = monotonicMs64() + 2000;
  m.token[0] = token;
  m.body = {'c', 'a', 'p', 't', 'u', 'r', 'e'};
  return m;
}
Message hello() {
  Message h;
  h.request = 99;
  h.deadline = monotonicMs64() + 2000;
  h.body = helloBody("0.13.0-0.test.1", ipc::Capabilities);
  return h;
}
bool generation(unsigned n) {
  Index index({"/index", "/index.tmp", "/index.bak"}, "/slot0", "/slot1");
  IndexRecord record{};
  strcpy(record.path.data(), "/books/synthetic.epub");
  strcpy(record.title.data(), "Synthetic");
  record.source.book.bytes[0] = 1;
  record.source.edition.bytes[0] = 2;
  record.source.revision.bytes[0] = 3;
  return index.begin({n, 1, 7, 11}) && index.append(record) && index.commit();
}
void generationCrashTest() {
  int points;
  {
    Fixture f;
    CHECK(generation(1));
    FaultPlan p{-1, 0, EIO, true};
    setFault(planned, &p);
    CHECK(generation(2));
    points = p.seen;
  }
  for (int at = 0; at < points; ++at) {
    Fixture f;
    CHECK(generation(1));
    const auto pid = ::fork();
    CHECK(pid >= 0);
    if (!pid) {
      FaultPlan p{at, 0, EIO, true};
      setFault(planned, &p);
      generation(2);
      ::_exit(0);
    }
    int status;
    CHECK(::waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 86);
    Index index({"/index", "/index.tmp", "/index.bak"}, "/slot0", "/slot1");
    CHECK(index.recover());
    CHECK(index.ready() && index.count() == 1);
    CHECK(index.provenance().generation == 1 || index.provenance().generation == 2);
    IndexRecord record{};
    CHECK(index.read({index.provenance(), 0}, record));
    CHECK(!strcmp(record.title.data(), "Synthetic"));
  }
  std::printf("generation crash points: %d\n", points);
}
void journalTest() {
  Fixture f;
  LifecycleJournal j(paths);
  CHECK(j.recover() == JournalResult::Ok);
  JournalEntry entry{0, "neutral", "scope", "doc", "capture", {}};
  uint64_t id = 0;
  CHECK(j.enqueue(entry, id) == JournalResult::Ok);
  CHECK(j.enqueue(entry, id) == JournalResult::Ok);
  auto file = Storage.open(paths.current, O_WRONLY);
  CHECK(file.seekSet(file.fileSize() - 1));
  CHECK(file.write("X", 1) == 1);
  CHECK(file.sync());
  CHECK(file.close());
  LifecycleJournal restarted(paths);
  CHECK(restarted.recover() == JournalResult::RecoveryRequired);  // corrupt current retained; never forget a receipt
  Endpoint endpoint(paths, "0.13.0-0.test.1", 7);
  CHECK(!endpoint.recover());  // no token forgetting after corruption
  CHECK(Storage.exists(paths.current));
  CHECK(Storage.exists(paths.backup));
}
void pathsTest() {
  Fixture f;
  for (const char* p : {"relative", "/../x", "/a/../../x", "/a//b", "/a/./b", "/a/", "/.", "/.."}) {
    CHECK(!Storage.open(p, O_CREAT | O_WRONLY));
    CHECK(!FilePublish::syncParent(p));
  }
  CHECK(::symlink("/tmp", (f.dir + "/link").c_str()) == 0);
  CHECK(!Storage.open("/link/x", O_CREAT | O_WRONLY));
  CHECK(::symlink("missing", (f.dir + "/receipt").c_str()) == 0);
  CHECK(!publish("new!"));
  CHECK(::mkfifo((f.dir + "/fifo").c_str(), 0600) == 0);
  CHECK(!Storage.open("/fifo"));
  auto dir = Storage.open("/link");
  CHECK(!dir);
}
void lockTest() {
  Fixture f;
  ProcessLock lock;
  CHECK(lock.acquire(f.dir.c_str()));
  const pid_t pid = ::fork();
  CHECK(pid >= 0);
  if (!pid) {
    ProcessLock other;
    ::_exit(other.acquire(f.dir.c_str()) ? 1 : 0);
  }
  int status;
  CHECK(::waitpid(pid, &status, 0) == pid);
  CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  CHECK(::chmod(f.dir.c_str(), 0777) == 0);
  ProcessLock unsafe;
  CHECK(!unsafe.acquire(f.dir.c_str()));
  CHECK(::chmod(f.dir.c_str(), 0700) == 0);
  Fixture ancestor;
  CHECK(::mkdir((ancestor.dir + "/child").c_str(), 0700) == 0);
  CHECK(::chmod(ancestor.dir.c_str(), 0777) == 0);
  ProcessLock unsafeAncestor;
  CHECK(!unsafeAncestor.acquire((ancestor.dir + "/child").c_str()));
  CHECK(::chmod(ancestor.dir.c_str(), 0700) == 0);
  Fixture linked;
  CHECK(::symlink("target", (linked.dir + "/owner.lock").c_str()) == 0);
  ProcessLock reject;
  CHECK(!reject.acquire(linked.dir.c_str()));
}
class NeutralAdapter final : public ServerAdapter {
 public:
  booksync::Capabilities capabilities() const override { return {}; }
  Snapshot cachedSnapshot() const override { return {}; }
  CommandStatus deliver(const SyncWriterToken&, Intent) override { return CommandStatus::Unavailable; }
  PhaseOutcome syncPhase(const SyncWriterToken&, const PhaseRequest&) override { return PhaseOutcome::Confirmed; }
};
void ownerTest() {
  Fixture f;
  ProcessLock process;
  CHECK(process.acquire(f.dir.c_str()));
  LifecycleJournal first(paths), second(paths);
  NeutralAdapter adapter;
  std::vector<char> scratch(SyncOwner::ScratchBytes);
  SyncOwner a(first, adapter, "neutral", "scope", scratch.data(), scratch.size());
  SyncOwner b(second, adapter, "neutral", "scope", scratch.data(), scratch.size());
  CHECK(a.activate() == SyncResult::Ready);
  CHECK(b.activate() == SyncResult::Busy);
  CHECK(a.deactivate() == SyncResult::Ready);
  CHECK(b.activate() == SyncResult::Ready);
  CHECK(b.deactivate() == SyncResult::Ready);
}
void phaseCrashTest() {
  // Persist uncertainty, restart at every lifecycle phase, then ACK. Queued
  // capture survives each daemon lifetime; no remote transport is involved.
  Fixture f;
  uint64_t id = 0;
  {
    LifecycleJournal j(paths);
    CHECK(j.recover() == JournalResult::Ok);
    CHECK(j.enqueue({0, "neutral", "scope", "document", "original-capture", {}}, id) == JournalResult::Ok);
  }
  std::vector<char> scratch(SyncOwner::ScratchBytes);
  for (unsigned phase = 0; phase < 5; ++phase) {
    {
      LifecycleJournal j(paths);
      CHECK(j.recover() == JournalResult::Ok);
      CHECK(j.attempt(id, LifecyclePhase(phase)) == JournalResult::Ok);
    }
    const auto pid = ::fork();
    CHECK(pid >= 0);
    if (!pid) {
      LifecycleJournal j(paths);
      if (j.recover() != JournalResult::Ok) ::_exit(1);
      ::_exit(86);
    }
    int status;
    CHECK(::waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 86);
    LifecycleJournal j(paths);
    CHECK(j.recover() == JournalResult::Ok);
    JournalEntry e;
    CHECK(j.read(id, e, scratch.data(), scratch.size()) == JournalResult::Ok);
    CHECK(e.payload == "original-capture" && e.attempting == phase + 1);
    CHECK(j.acknowledge(id, LifecyclePhase(phase), {}) == JournalResult::Ok);
  }
}
void clockTest() {
  CHECK(monotonicMs64() > 0);
  const auto before = monotonicMs64();
  ::usleep(2000);
  CHECK(monotonicMs64() >= before + 1);
  CHECK(wallClock() > 0);
  uint8_t a[32]{}, b[32]{};
  CHECK(entropy(a, sizeof(a), nullptr));
  CHECK(entropy(b, sizeof(b), nullptr));
  CHECK(memcmp(a, b, sizeof(a)) != 0);
  CHECK(!entropy(nullptr, 1, nullptr));
  CHECK(!projectClock(ClockEvidence::Unknown, wallClock(), {}).known());
}
void codecTest() {
  auto m = capture();
  std::array<uint8_t, HeaderBytes> header{};
  CHECK(encodeHeader(m, header));
  Message decoded;
  size_t n;
  CHECK(decodeHeader(header, decoded, n));
  CHECK(n == m.body.size());
  CHECK(decoded.request == m.request && decoded.token == m.token);
  auto bad = header;
  bad[8] = 0xff;
  bad[9] = 0xff;
  CHECK(!decodeHeader(bad, decoded, n));
  bad = header;
  bad[6] = 0xff;
  CHECK(!decodeHeader(bad, decoded, n));
  bad = header;
  bad[4] = 2;
  CHECK(!decodeHeader(bad, decoded, n));
  bad = header;
  bad[68] = 1;
  CHECK(!decodeHeader(bad, decoded, n));
  bad = header;
  bad[12] = 2;
  CHECK(!decodeHeader(bad, decoded, n));
  // Every possible truncated header and payload boundary, through real sockets.
  const size_t full = HeaderBytes + m.body.size();
  std::vector<uint8_t> frame(header.begin(), header.end());
  frame.insert(frame.end(), m.body.begin(), m.body.end());
  for (size_t cut = 0; cut < full; ++cut) {
    int pair[2];
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    CHECK(::write(pair[0], frame.data(), cut) == static_cast<ssize_t>(cut));
    CHECK(::shutdown(pair[0], SHUT_WR) == 0);
    CHECK(!receive(pair[1], decoded, monotonicMs64() + 100));
    ::close(pair[0]);
    ::close(pair[1]);
  }
  int pair[2];
  CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
  CHECK(!receive(pair[1], decoded, monotonicMs64() + 5));
  CHECK(errno == ETIMEDOUT);
  ::close(pair[0]);
  ::close(pair[1]);
}
int connectTo(const std::string& dir) {
  int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  CHECK(fd >= 0);
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  const auto path = dir + "/library.sock";
  CHECK(path.size() < sizeof(addr.sun_path));
  memcpy(addr.sun_path, path.c_str(), path.size() + 1);
  CHECK(::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
  return fd;
}
struct Slow {
  int dirs = 0;
};
int slowCommit(Operation op, bool after, size_t&, void* ctx) {
  auto& s = *static_cast<Slow*>(ctx);
  if (op == Operation::DirectorySync && after && ++s.dirs == 2) ::usleep(500000);
  return 0;
}
Message exchange(Fixture& f, Message m, bool lose = false, bool slow = false) {
  int ready[2];
  CHECK(::pipe(ready) == 0);
  const auto pid = ::fork();
  CHECK(pid >= 0);
  if (!pid) {
    ::close(ready[0]);
    Endpoint endpoint(paths, "0.13.0-0.test.1", 7);
    SocketServer server(endpoint);
    const char success = endpoint.recover() && server.start(f.dir.c_str()) ? 1 : 0;
    if (::write(ready[1], &success, 1) != 1 || !success) ::_exit(2);
    ::close(ready[1]);
    Slow delay;
    if (slow) setFault(slowCommit, &delay);
    server.serveOnce(monotonicMs64() + 2500);
    ::_exit(0);
  }
  ::close(ready[1]);
  char success = 0;
  CHECK(::read(ready[0], &success, 1) == 1 && success);
  ::close(ready[0]);
  const int fd = connectTo(f.dir);
  auto h = hello();
  CHECK(send(fd, h, h.deadline));
  Message reply;
  CHECK(receive(fd, reply, h.deadline));
  CHECK(reply.result == Result::Ok && reply.epoch == 7 &&
        reply.body == helloBody("0.13.0-0.test.1", ipc::Capabilities));
  m.deadline = monotonicMs64() + (slow ? 250 : 2000);
  CHECK(send(fd, m, m.deadline));
  if (slow) {
    CHECK(!receive(fd, reply, m.deadline));
  } else if (!lose) {
    CHECK(receive(fd, reply, m.deadline));
    CHECK(reply.request == m.request && reply.view == m.view);
  }
  ::close(fd);
  int status;
  CHECK(::waitpid(pid, &status, 0) == pid);
  CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  return reply;
}
void ipcTest() {
  Fixture f;
  auto m = capture();
  auto a = exchange(f, m);
  CHECK(a.result == Result::Ok && a.body.size() == 8);
  const auto b = exchange(f, m);
  CHECK(b.result == Result::Ok && b.body == a.body);
  m.body.push_back('x');
  CHECK(exchange(f, m).result == Result::Conflict);
  m = capture(2, 2);
  m.epoch = 8;
  CHECK(exchange(f, m).result == Result::StaleAccount);
  m = capture(3, 3);
  m.command = Command::Status;
  m.body.clear();
  m.token.fill(0);
  CHECK(exchange(f, m).result == Result::Ok);
  Endpoint endpoint(paths, "0.13.0-0.test.1", 7);
  CHECK(endpoint.recover());
  auto h = hello();
  h.body = helloBody("wrong-product", 0);
  CHECK(endpoint.hello(h).result == Result::VersionMismatch);
  h = hello();
  h.body = helloBody("0.13.0-0.test.1", 4);
  CHECK(endpoint.hello(h).result == Result::VersionMismatch);
  Fixture unsafe;
  CHECK(::symlink("target", (unsafe.dir + "/library.sock").c_str()) == 0);
  SocketServer reject(endpoint);
  CHECK(!reject.start(unsafe.dir.c_str()));
}
void restartTest() {
  Fixture f;
  exchange(f, capture(100, 1), true);  // Commit with no ACK read; process dies normally.
  auto retry = exchange(f, capture(1, 1));
  CHECK(retry.result == Result::Ok);
  auto reordered = exchange(f, capture(90, 2));
  CHECK(reordered.result == Result::Ok && reordered.body != retry.body);
  CHECK(exchange(f, capture(3, 1)).body == retry.body);
  Endpoint endpoint(paths, "0.13.0-0.test.1", 7);
  CHECK(endpoint.recover());
  auto status = capture();
  status.command = Command::Status;
  status.token.fill(0);
  status.body.clear();
  auto answer = endpoint.handle(status);
  CHECK(answer.result == Result::Ok && answer.body[0] == 2);
  // Account switch isolates old scope; no deletion of retained old receipts.
  Endpoint switched(paths, "0.13.0-0.test.1", 8);
  CHECK(switched.recover());
  auto m = capture();
  CHECK(switched.handle(m).result == Result::StaleAccount);
  m.epoch = 8;
  CHECK(switched.handle(m).result == Result::Ok);
}
void timeoutTest() {
  {
    Fixture socketFixture;
    exchange(socketFixture, capture(), false, true);
    auto replay = exchange(socketFixture, capture(2, 1));
    CHECK(replay.result == Result::Ok);
    Endpoint check(paths, "0.13.0-0.test.1", 7);
    CHECK(check.recover());
    auto status = capture();
    status.command = Command::Status;
    status.body.clear();
    status.token.fill(0);
    CHECK(check.handle(status).body[0] == 1);
  }
  Fixture f;
  Endpoint endpoint(paths, "0.13.0-0.test.1", 7);
  CHECK(endpoint.recover());
  auto m = capture();
  m.deadline = monotonicMs64() + 250;
  Slow s;
  setFault(slowCommit, &s);
  const auto committed = endpoint.handle(m);
  setFault(nullptr);
  CHECK(committed.result == Result::Ok);
  CHECK(monotonicMs64() >= m.deadline);
  Endpoint restarted(paths, "0.13.0-0.test.1", 7);
  CHECK(restarted.recover());
  m.deadline = monotonicMs64() + 1000;
  CHECK(restarted.handle(m).body == committed.body);
  m.deadline = monotonicMs64() - 1;
  CHECK(restarted.handle(m).result == Result::Expired);
}
struct FinalBarrierFailure {
  unsigned directories = 0;
};
int finalBarrier(Operation op, bool after, size_t&, void* ctx) {
  auto& state = *static_cast<FinalBarrierFailure*>(ctx);
  return op == Operation::DirectorySync && !after && ++state.directories == 2 ? EIO : 0;
}
void uncertainTest() {
  Fixture f;
  Endpoint endpoint(paths, "0.13.0-0.test.1", 7);
  CHECK(endpoint.recover());
  FinalBarrierFailure failure;
  setFault(finalBarrier, &failure);
  auto m = capture();
  CHECK(endpoint.handle(m).result == Result::StorageError);
  setFault(nullptr);
  CHECK(Storage.exists(paths.current));
  m.request = 2;
  auto replay = endpoint.handle(m);
  CHECK(replay.result == Result::Ok);
  Endpoint restarted(paths, "0.13.0-0.test.1", 7);
  CHECK(restarted.recover());
  CHECK(restarted.handle(m).body == replay.body);
  auto status = m;
  status.command = Command::Status;
  status.token.fill(0);
  status.body.clear();
  CHECK(restarted.handle(status).body[0] == 1);
}
struct Quota {
  size_t left = 12;
};
int quota(Operation op, bool after, size_t& limit, void* ctx) {
  if (op != Operation::Write || after) return 0;
  auto& q = *static_cast<Quota*>(ctx);
  if (!q.left) return ENOSPC;
  limit = std::min(limit, q.left);
  q.left -= limit;
  return 0;
}
void capacityTest() {
  Fixture f;
  Endpoint endpoint(paths, "0.13.0-0.test.1", 7, {4096, 1});
  CHECK(endpoint.recover());
  const auto first = endpoint.handle(capture());
  CHECK(first.result == Result::Ok);
  CHECK(endpoint.handle(capture(2, 2)).result == Result::Capacity);
  CHECK(endpoint.handle(capture(3, 1)).body == first.body);
  Fixture full;
  raw("/retained", "original");
  Endpoint empty(paths, "0.13.0-0.test.1", 7);
  CHECK(empty.recover());
  Quota q;
  setFault(quota, &q);
  CHECK(empty.handle(capture()).result == Result::StorageError);
  setFault(nullptr);
  auto retained = Storage.open("/retained");
  char bytes[8]{};
  CHECK(retained.read(bytes, 8) == 8);
  CHECK(!memcmp(bytes, "original", 8));
  CHECK(retained.close());
  CHECK(empty.recover());
  CHECK(empty.handle(capture()).result == Result::Ok);  // staging prefix is never replayed
}
}  // namespace
int main(int argc, char** argv) {
  if (argc != 2) return 2;
  const std::string name = argv[1];
  if (name == "storage")
    storageTest();
  else if (name == "short_io")
    shortTest();
  else if (name == "faults")
    failureTest();
  else if (name == "crashes")
    crashTest();
  else if (name == "generations")
    generationCrashTest();
  else if (name == "journal")
    journalTest();
  else if (name == "paths")
    pathsTest();
  else if (name == "lock")
    lockTest();
  else if (name == "clock")
    clockTest();
  else if (name == "owner")
    ownerTest();
  else if (name == "phases")
    phaseCrashTest();
  else if (name == "codec")
    codecTest();
  else if (name == "ipc")
    ipcTest();
  else if (name == "restart")
    restartTest();
  else if (name == "timeout")
    timeoutTest();
  else if (name == "uncertain")
    uncertainTest();
  else if (name == "capacity")
    capacityTest();
  else
    return 2;
  std::printf("%s: %u checks passed\n", name.c_str(), checks);
}
