// SPDX-License-Identifier: GPL-3.0-or-later
#include <Logging.h>
#include <Memory.h>

#include "AnnotationLocator.h"
#include "LiveBookStatus.h"
#include "booksync/services/BookFileAccess.h"
namespace booksync::server {
std::unique_ptr<BookStatusSource> liveBookStatus(LiveAdapter& adapter) {
  return liveBookStatus(
      adapter, [](std::string_view path, std::string_view cache, const progress_record::Fields& fields, char* output,
                  size_t capacity, double& fraction) {
        // Cold exact position uses the established closed-file XML mapper. Its
        // optional parser workspace retires before any HTTP request.
        auto mapper = makeUniqueNoThrow<EpubAnnotationLocator>();
        if (!mapper) {
          LOG_ERR("BSF", "Native position mapper unavailable");
          return false;
        }
        const std::string nativePath(path);
        return mapper->bind(
                   path, cache, [](void* p) { return bookFileClosed(static_cast<const std::string*>(p)->c_str()); },
                   const_cast<std::string*>(&nativePath)) &&
               mapper->nativePosition(fields, output, capacity, fraction);
      });
}
}  // namespace booksync::server
