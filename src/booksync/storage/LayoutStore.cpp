// SPDX-License-Identifier: GPL-3.0-or-later
#include "LayoutStore.h"

#include <Logging.h>

#include "SettingsGeneration.h"
namespace booksync::storage {
bool LayoutStore::validateFile(FsFile& file, void* context) {
  auto& self = *static_cast<LayoutStore*>(context);
  // The HAL's size_t accessor can wrap above 4 GiB on ESP32. Check the full
  // size before narrowing; native profiles already have a 64-bit size_t.
#if SIZE_MAX < UINT64_MAX
  const auto bytes = file.fileSize64();
#else
  const auto bytes = file.fileSize();
#endif
  if (!bytes || bytes > Layout::MaxBytes) {
    LOG_ERR("BSL", "Layout file exceeds byte budget or is empty");
    return false;
  }
  LayoutInput input{[](void* p, size_t offset, void* out, size_t n) {
                      auto& f = *static_cast<FsFile*>(p);
                      return f.seekSet(offset) && f.read(out, n) == static_cast<int>(n);
                    },
                    &file, static_cast<size_t>(bytes)};
  return self.validator_.validate(input, self.device_, self.spans_, self.context_);
}
LayoutSource LayoutStore::load() {
  selected_ = nullptr;
  if (ownedSettings_ && !ownedSettings().paths(SettingsFile::Layout, paths_)) return LayoutSource::Default;
  switch (FilePublish::select(paths_, validateFile, this)) {
    case PublishedFile::Current:
      selected_ = paths_.current;
      return LayoutSource::Current;
    case PublishedFile::Backup:
      selected_ = paths_.backup;
      return LayoutSource::Backup;
    default:
      firstRun_ = !Storage.exists(paths_.current) && !Storage.exists(paths_.backup);
      LOG_INF("BSL", "Using default Home layout; saved bytes retained");
      return LayoutSource::Default;
  }
}
bool LayoutStore::save(LayoutInput input) {
  if (ownedSettings_ && !ownedSettings().paths(SettingsFile::Layout, paths_)) return false;
  const bool validInput = validator_.validate(input, device_, spans_, context_);
  if (input.release && !input.release(input.context)) {
    LOG_ERR("BSL", "Cannot close layout input reader");
    return false;
  }
  if (!validInput) return false;
  // Do not overwrite even a damaged primary on an explicit save. Recovery is
  // read-only; a future recovery flow can preserve damaged bytes before repair.
  if (Storage.exists(paths_.current)) {
    FsFile old = Storage.open(paths_.current, O_RDONLY);
    if (!old) {
      LOG_ERR("BSL", "Layout open failed");
      return false;
    }
    const bool valid = validateFile(old, this);
    const bool closed = old.close();
    if (!valid || !closed) {
      LOG_ERR("BSL", "Layout source invalid or close failed; bytes retained");
      return false;
    }
  }
  // A failed publication can have renamed either candidate: require load() to
  // reconcile before exposing another selected path.
  selected_ = nullptr;
  FilePublish writer(paths_, validateFile, this);
  if (!writer.begin(input.bytes)) return false;
  for (size_t offset = 0; offset < input.bytes;) {
    const size_t n = input.bytes - offset < sizeof(copy_) ? input.bytes - offset : sizeof(copy_);
    if (!input.read(input.context, offset, copy_, n)) {
      LOG_ERR("BSL", "Layout source read failed");
      return false;
    }
    if (!writer.write(copy_, n)) return false;
    offset += n;
  }
  if (input.release && !input.release(input.context)) {
    LOG_ERR("BSL", "Cannot close layout input reader");
    return false;
  }
  if (!writer.finish()) return false;
  selected_ = paths_.current;
  return true;
}
}  // namespace booksync::storage

namespace booksync::storage {
bool LayoutStore::project(uint8_t page, HomePage& output) {
  if (!selected_) return validator_.project(fallback(), device_, page, output);
  FsFile file = Storage.open(selected_, O_RDONLY);
  if (!file) {
    LOG_ERR("BSL", "Cannot open selected layout projection");
    return false;
  }
  LayoutInput input{[](void* context, size_t offset, void* bytes, size_t count) {
                      auto& source = *static_cast<FsFile*>(context);
                      return source.seekSet(offset) && source.read(bytes, count) == static_cast<int>(count);
                    },
                    &file, static_cast<size_t>(file.fileSize())};
  const bool ok = validator_.project(input, device_, page, output);
  file.close();
  return ok;
}
}  // namespace booksync::storage

namespace booksync::storage {
LayoutEditStatus LayoutStore::edit(LayoutEditor& editor, LayoutEdit request) {
  load();
  // One lazy read handle, explicitly closed before validating the same path
  // or renaming it. A source and staging writer may coexist on different paths.
  struct Source {
    const char* path;
    FsFile file;
    bool close() { return file.close(); }
  } source{selected_, {}};
  LayoutInput input = fallback();
  if (source.path) {
    source.file = Storage.open(source.path, O_RDONLY);
    if (!source.file) {
      LOG_ERR("BSL", "Cannot read editor source");
      return LayoutEditStatus::StorageError;
    }
    input = {[](void* context, size_t offset, void* out, size_t n) {
               auto& s = *static_cast<Source*>(context);
               if (!s.file) s.file = Storage.open(s.path, O_RDONLY);
               return s.file && s.file.seekSet(offset) && s.file.read(out, n) == static_cast<int>(n);
             },
             &source, static_cast<size_t>(source.file.fileSize()),
             [](void* context) { return static_cast<Source*>(context)->close(); }};
  }
  auto result = editor.prepare(input, device_, request);
  if (!source.close()) {
    LOG_ERR("BSL", "Cannot close editor source");
    result = LayoutEditStatus::StorageError;
  }
  if (result == LayoutEditStatus::Saved) {
    result = save(editor.output()) ? LayoutEditStatus::Saved : LayoutEditStatus::StorageError;
    source.close();
  }
  if (result != LayoutEditStatus::Saved) LOG_ERR("BSL", "Home edit rejected (%u)", unsigned(result));
  load();
  return result;
}
}  // namespace booksync::storage
