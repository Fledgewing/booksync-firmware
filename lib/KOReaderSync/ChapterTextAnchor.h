#pragma once
#include <Epub.h>

#include <cstdint>
#include <memory>
#include <string_view>

// Exact decoded body source codepoint boundaries for closed-file annotation work.
// This does not change the reader's progress/density fallback behavior.
class ChapterTextAnchor final {
 public:
  using Admission = bool (*)(void*);
  enum class Edge : uint8_t { Start, End };
  enum class Coordinates : uint8_t { Current, Source };
  struct Point {
    uint32_t offset = 0, total = 0;
    uint16_t spine = 0, paragraph = 0;
    bool hasParagraph = false;
  };
  ChapterTextAnchor(Admission, void*);
  ~ChapterTextAnchor();
  ChapterTextAnchor(const ChapterTextAnchor&) = delete;
  ChapterTextAnchor& operator=(const ChapterTextAnchor&) = delete;
  bool resolve(const std::shared_ptr<Epub>&, std::string_view currentXPath, Point&, Coordinates = Coordinates::Current);
  bool locate(const std::shared_ptr<Epub>&, uint16_t spine, uint32_t offset, Edge, char* xpath, size_t capacity,
              Coordinates = Coordinates::Current);

  bool paragraph(const std::shared_ptr<Epub>&, uint16_t spine, uint16_t paragraph, char* xpath, size_t capacity,
                 Coordinates = Coordinates::Current);

 private:
  struct Context;
  // Optional fixed parsing/path metadata is too large for the worker stack.
  // One fallible allocation is reused across all records; no payload buffer.
  std::unique_ptr<Context> context_;
};
