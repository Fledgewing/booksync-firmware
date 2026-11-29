#include "ChapterTextAnchor.h"

#include <Logging.h>
#include <Memory.h>
#include <Print.h>
#include <XmlParserUtils.h>
#include <expat.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <limits>

#include "Epub/htmlEntities.h"

namespace {
constexpr size_t Depth = 32, NameBytes = 32;
std::string_view localName(const char* value) {
  const auto* colon = std::strrchr(value, ':');
  return colon ? colon + 1 : value;
}
char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 'a' - 'A') : c; }
bool equalName(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (lower(a[i]) != lower(b[i])) return false;
  return true;
}
bool hidden(std::string_view tag) {
  for (auto name : {"head", "script", "style", "title", "rp"})
    if (equalName(tag, name)) return true;
  return false;
}
bool nameCopy(std::array<char, NameBytes>& out, std::string_view name) {
  if (name.empty() || name.size() >= out.size()) return false;
  for (size_t i = 0; i < name.size(); ++i) {
    const char c = lower(name[i]);
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    out[i] = c;
  }
  out[name.size()] = 0;
  return true;
}
bool decimal(std::string_view& in, uint32_t& out) {
  out = 0;
  size_t n = 0;
  while (n < in.size() && in[n] >= '0' && in[n] <= '9') {
    const auto digit = uint32_t(in[n] - '0');
    if (out > (UINT32_MAX - digit) / 10) return false;
    out = out * 10 + digit;
    ++n;
  }
  if (!n) return false;
  in.remove_prefix(n);
  return true;
}
bool consume(std::string_view& in, std::string_view token) {
  if (!in.starts_with(token)) return false;
  in.remove_prefix(token.size());
  return true;
}
}  // namespace

struct ChapterTextAnchor::Context final : Print {
  struct Step {
    std::array<char, NameBytes> name{};
    uint32_t index = 0, ordinal = 0;
  };
  struct Node {
    std::array<char, NameBytes> name{};
    uint32_t ordinal = 0, children = 0, sameName = 0;
    uint32_t textNode = 0, textLength = 0, paragraph = 0;
    bool pending = true, matches = false;
  };
  enum class Mode { Resolve, Locate, Paragraph, Index };
  Admission admission;
  void* owner;
  XML_Parser parser = nullptr;
  std::array<Step, Depth> target{};
  std::array<Node, Depth + 1> nodes{};
  size_t targetDepth = 0;
  uint32_t targetNode = 0, targetOffset = 0, requested = 0, visible = 0, paragraphs = 0;
  uint16_t spine = 0;
  int xmlDepth = 0, bodyDepth = -1, hiddenDepth = -1;
  bool ok = true, bodySeen = false, bodyClosed = false, found = false, element = false;
  Edge edge = Edge::Start;
  Mode mode = Mode::Resolve;
  Point point{};

  Context(Admission a, void* c) : admission(a), owner(c), parser(XML_ParserCreate(nullptr)) {
    if (!parser) LOG_ERR("XPA", "Cannot allocate annotation XML parser");
  }
  ~Context() override { destroyXmlParser(parser); }
  bool admitted() const { return admission && admission(owner); }
  void fail() {
    ok = false;
    if (parser) XML_StopParser(parser, XML_FALSE);
  }
  bool parseTarget(std::string_view text) {
    targetDepth = 0;
    targetNode = targetOffset = 0;
    element = false;
    if (text.empty() || text.size() > 4000 || text.find('\0') != text.npos || !consume(text, "/body/DocFragment["))
      return false;
    uint32_t fragment = 0;
    if (!decimal(text, fragment) || !fragment || fragment > UINT16_MAX || !consume(text, "]/body")) return false;
    spine = uint16_t(fragment - 1);
    while (text.starts_with('/') && !text.starts_with("/text()")) {
      text.remove_prefix(1);
      size_t length = 0;
      while (length < text.size()) {
        const char c = text[length];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
          break;
        ++length;
      }
      if (targetDepth == Depth || !nameCopy(target[targetDepth].name, text.substr(0, length))) return false;
      text.remove_prefix(length);
      auto& step = target[targetDepth++];
      step.index = 1;
      if (consume(text, "[") && (!decimal(text, step.index) || !step.index || !consume(text, "]"))) return false;
    }
    if (consume(text, "/text()")) {
      targetNode = 1;
      if (consume(text, "[") && (!decimal(text, targetNode) || !targetNode || !consume(text, "]"))) return false;
      return consume(text, ".") && decimal(text, targetOffset) && text.empty();
    }
    element = true;
    if (text.empty()) return true;
    return consume(text, ".") && decimal(text, targetOffset) && !targetOffset && text.empty();
  }
  bool mapFromSource(const std::shared_ptr<Epub>& epub) {
    if (!epub->hasSourceSpineMap()) return !epub->requiresSourceSpineMap();
    int candidate = -1;
    size_t chosenDepth = SIZE_MAX;
    uint32_t chosenIndex = 0;
    for (int current = 0; current < epub->getSpineItemsCount(); ++current) {
      Epub::SourceSpineMapEntry entry;
      if (!epub->getSourceSpineMapEntry(current, entry) || entry.sourceSpineIndex != spine) continue;
      // A source document's element-start anchor belongs to its first part.
      // Direct text offsets without a child range cannot select a split part.
      if (!targetDepth && element) {
        if (current >= UINT16_MAX) return false;
        spine = uint16_t(current);
        return true;
      }
      if (!entry.rangeCount) {
        if (candidate >= 0) return false;
        candidate = current;
        continue;
      }
      if (entry.containerDepth >= targetDepth) continue;
      const auto& child = target[entry.containerDepth];
      for (size_t n = 0; n < entry.rangeCount; ++n) {
        const auto* range = epub->getSourceChildRange(entry, n);
        if (!range || !std::memchr(range->name, 0, sizeof(range->name)) || !range->count) return false;
        const uint32_t first = uint32_t(range->offset) + 1, last = uint32_t(range->offset) + range->count;
        if (!equalName(child.name.data(), range->name) || child.index < first || child.index > last) continue;
        if (candidate >= 0) return false;
        candidate = current;
        chosenDepth = entry.containerDepth;
        chosenIndex = child.index - range->offset;
      }
    }
    if (candidate < 0 || candidate >= UINT16_MAX) return false;
    spine = uint16_t(candidate);
    if (chosenDepth != SIZE_MAX) target[chosenDepth].index = chosenIndex;
    return true;
  }
  bool mapToSource(const std::shared_ptr<Epub>& epub) {
    if (!epub->hasSourceSpineMap()) return !epub->requiresSourceSpineMap();
    Epub::SourceSpineMapEntry entry;
    if (!epub->getSourceSpineMapEntry(spine, entry) || entry.sourceSpineIndex == UINT16_MAX) return false;
    if (entry.rangeCount) {
      if (entry.containerDepth >= targetDepth) return false;
      auto& child = target[entry.containerDepth];
      bool matched = false;
      uint32_t sourceIndex = 0;
      for (size_t n = 0; n < entry.rangeCount; ++n) {
        const auto* range = epub->getSourceChildRange(entry, n);
        if (!range || !std::memchr(range->name, 0, sizeof(range->name)) || !range->count) return false;
        if (!equalName(child.name.data(), range->name) || !child.index || child.index > range->count) continue;
        if (matched) return false;
        matched = true;
        sourceIndex = uint32_t(range->offset) + child.index;
      }
      if (!matched) return false;
      child.index = sourceIndex;
    }
    spine = entry.sourceSpineIndex;
    return true;
  }
  void remember(Node& node) {
    found = true;
    point.offset = visible;
    point.spine = spine;
    point.hasParagraph = node.paragraph && node.paragraph < UINT16_MAX;
    point.paragraph = point.hasParagraph ? uint16_t(node.paragraph) : 0;
  }
  void start(std::string_view name) {
    ++xmlDepth;
    if (hiddenDepth >= 0) return;
    if (bodyDepth < 0) {
      if (!equalName(name, "body")) return;
      if (bodySeen) {
        fail();
        return;
      }
      bodySeen = true;
      bodyDepth = xmlDepth;
      nodes[0] = Node{};
      nodes[0].matches = true;
      if (mode != Mode::Locate && !targetDepth && element) remember(nodes[0]);
      return;
    }
    const auto depth = size_t(xmlDepth - bodyDepth);
    if (!depth || depth > Depth) {
      fail();
      return;
    }
    auto& parent = nodes[depth - 1];
    parent.pending = true;
    if (parent.children == UINT32_MAX) {
      fail();
      return;
    }
    const auto ordinal = ++parent.children;
    if (hidden(name)) {
      hiddenDepth = xmlDepth;
      return;
    }
    auto& node = nodes[depth];
    node = Node{};
    if (!nameCopy(node.name, name)) {
      fail();
      return;
    }
    node.ordinal = ordinal;
    node.paragraph = parent.paragraph;
    if (equalName(name, "p")) {
      if (paragraphs == UINT32_MAX) {
        fail();
        return;
      }
      node.paragraph = ++paragraphs;
    }
    if (!found && mode == Mode::Paragraph && equalName(name, "p") && node.paragraph == requested) {
      targetDepth = depth;
      element = true;
      targetNode = targetOffset = 0;
      for (size_t i = 0; i < depth; ++i) {
        target[i].name = nodes[i + 1].name;
        target[i].ordinal = nodes[i + 1].ordinal;
      }
      remember(node);
    }
    if (mode == Mode::Locate || mode == Mode::Paragraph || depth > targetDepth || !parent.matches) return;
    auto& wanted = target[depth - 1];
    if (!equalName(name, wanted.name.data())) return;
    if (parent.sameName == UINT32_MAX) {
      fail();
      return;
    }
    ++parent.sameName;
    node.matches = mode == Mode::Index ? ordinal == wanted.ordinal : parent.sameName == wanted.index;
    if (node.matches && mode == Mode::Index) wanted.index = parent.sameName;
    if (node.matches && depth == targetDepth && element) remember(node);
  }
  void end() {
    if (hiddenDepth >= 0) {
      if (hiddenDepth == xmlDepth) hiddenDepth = -1;
      --xmlDepth;
      return;
    }
    if (bodyDepth >= 0) {
      if (xmlDepth == bodyDepth) {
        bodyDepth = -1;
        bodyClosed = true;
      } else
        nodes[size_t(xmlDepth - bodyDepth - 1)].pending = true;
    }
    --xmlDepth;
  }
  void boundary() {
    if (bodyDepth >= 0 && hiddenDepth < 0) nodes[size_t(xmlDepth - bodyDepth)].pending = true;
  }
  void characters(const char* bytes, int count) {
    if (!ok || bodyDepth < 0 || hiddenDepth >= 0 || count <= 0) return;
    const auto depth = size_t(xmlDepth - bodyDepth);
    auto& node = nodes[depth];
    if (node.pending) {
      if (node.textNode == UINT32_MAX) {
        fail();
        return;
      }
      ++node.textNode;
      node.textLength = 0;
      node.pending = false;
    }
    uint32_t length = 0;
    // Expat returns complete UTF-8 characters, including when input chunks split
    // a multibyte sequence. The native clipping source model counts codepoints.
    for (int i = 0; i < count; ++i)
      if ((uint8_t(bytes[i]) & 0xc0) != 0x80) ++length;
    if (visible > UINT32_MAX - length || node.textLength > UINT32_MAX - length) {
      fail();
      return;
    }
    const auto end = visible + length;
    if (!found && mode == Mode::Locate && requested >= visible &&
        (edge == Edge::End ? requested <= end : requested < end)) {
      targetDepth = depth;
      element = false;
      targetNode = node.textNode;
      targetOffset = node.textLength + requested - visible;
      for (size_t i = 0; i < depth; ++i) {
        target[i].name = nodes[i + 1].name;
        target[i].ordinal = nodes[i + 1].ordinal;
      }
      remember(node);
      point.offset = requested;
    }
    if (!found && (mode == Mode::Resolve || mode == Mode::Index) && !element && depth == targetDepth && node.matches &&
        node.textNode == targetNode && targetOffset >= node.textLength && targetOffset <= node.textLength + length) {
      remember(node);
      point.offset = visible + (targetOffset - node.textLength);
    }
    node.textLength += length;
    visible = end;
  }
  static void startElement(void* c, const XML_Char* name, const XML_Char**) {
    static_cast<Context*>(c)->start(localName(name));
  }
  static void endElement(void* c, const XML_Char*) { static_cast<Context*>(c)->end(); }
  static void text(void* c, const XML_Char* bytes, int n) { static_cast<Context*>(c)->characters(bytes, n); }
  static void comment(void* c, const XML_Char*) { static_cast<Context*>(c)->boundary(); }
  static void instruction(void* c, const XML_Char*, const XML_Char*) { static_cast<Context*>(c)->boundary(); }
  static void cdata(void* c) { static_cast<Context*>(c)->boundary(); }
  static void skipped(void* c, const XML_Char* name, int parameter) {
    auto& self = *static_cast<Context*>(c);
    const auto* value = parameter ? nullptr : lookupHtmlEntity(name, std::strlen(name));
    if (!value) {
      self.fail();
      return;
    }
    self.characters(value, int(std::strlen(value)));
  }
  bool parse(const std::shared_ptr<Epub>& epub, const std::string& href, Mode next) {
    if (!parser || !admitted() || !XML_ParserReset(parser, nullptr)) return false;
    mode = next;
    ok = true;
    bodySeen = bodyClosed = found = false;
    xmlDepth = 0;
    bodyDepth = hiddenDepth = -1;
    visible = paragraphs = 0;
    point = {};
    nodes.fill(Node{});
    XML_SetUserData(parser, this);
    XML_SetElementHandler(parser, startElement, endElement);
    XML_SetCharacterDataHandler(parser, text);
    XML_SetCommentHandler(parser, comment);
    XML_SetProcessingInstructionHandler(parser, instruction);
    XML_SetCdataSectionHandler(parser, cdata, cdata);
    XML_SetSkippedEntityHandler(parser, skipped);
    // No external-entity handler: source mapping never fetches a DTD or URL.
    const bool read = epub->readItemContentsToStream(href, *this, 1024);
    if (!read || !ok || !admitted() || XML_Parse(parser, "", 0, XML_TRUE) != XML_STATUS_OK || !bodySeen ||
        !bodyClosed || !visible || !found)
      return false;
    point.total = visible;
    return true;
  }
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* bytes, size_t n) override {
    if (!ok || !admitted() || n > size_t(INT32_MAX)) {
      ok = false;
      return 0;
    }
    if (XML_Parse(parser, reinterpret_cast<const char*>(bytes), int(n), XML_FALSE) != XML_STATUS_OK || !ok) {
      ok = false;
      return 0;
    }
    return n;
  }
  bool format(char* out, size_t capacity) {
    size_t used = 0;
    const auto append = [&](const char* format, auto... values) {
      if (used >= capacity) return false;
      const int n = std::snprintf(out + used, capacity - used, format, values...);
      if (n < 0 || size_t(n) >= capacity - used) return false;
      used += size_t(n);
      return true;
    };
    if (!append("/body/DocFragment[%u]/body", unsigned(spine) + 1)) return false;
    for (size_t i = 0; i < targetDepth; ++i)
      if (!append("/%s[%lu]", target[i].name.data(), static_cast<unsigned long>(target[i].index))) return false;
    if (element) return append(".0");
    return append("/text()[%lu].%lu", static_cast<unsigned long>(targetNode), static_cast<unsigned long>(targetOffset));
  }
};

ChapterTextAnchor::ChapterTextAnchor(Admission admission, void* owner)
    : context_(makeUniqueNoThrow<Context>(admission, owner)) {
  static_assert(sizeof(Context) <= 8 * 1024);
  if (!context_) LOG_ERR("XPA", "Cannot allocate annotation path workspace");
}
ChapterTextAnchor::~ChapterTextAnchor() = default;
bool ChapterTextAnchor::resolve(const std::shared_ptr<Epub>& epub, std::string_view path, Point& point,
                                Coordinates coordinates) {
  point = {};
  if (!context_ || !epub || uint8_t(coordinates) > uint8_t(Coordinates::Source) || !context_->parseTarget(path) ||
      (coordinates == Coordinates::Source && !context_->mapFromSource(epub)) ||
      context_->spine >= epub->getSpineItemsCount())
    return false;
  const auto href = epub->getSpineItem(context_->spine).href;
  if (href.empty() || !context_->parse(epub, href, Context::Mode::Resolve)) return false;
  point = context_->point;
  return true;
}
bool ChapterTextAnchor::locate(const std::shared_ptr<Epub>& epub, uint16_t spine, uint32_t offset, Edge edge,
                               char* output, size_t capacity, Coordinates coordinates) {
  if (output && capacity) output[0] = 0;
  if (!context_ || !epub || !output || !capacity || uint8_t(edge) > uint8_t(Edge::End) ||
      uint8_t(coordinates) > uint8_t(Coordinates::Source) || spine >= epub->getSpineItemsCount())
    return false;
  auto& c = *context_;
  c.spine = spine;
  c.requested = offset;
  c.edge = edge;
  const auto href = epub->getSpineItem(spine).href;
  if (href.empty() || !c.parse(epub, href, Context::Mode::Locate) || !c.parse(epub, href, Context::Mode::Index) ||
      c.point.offset != offset || (coordinates == Coordinates::Source && !c.mapToSource(epub)) ||
      !c.format(output, capacity) ||
      (coordinates == Coordinates::Source && (!c.mapFromSource(epub) || c.spine != spine))) {
    output[0] = 0;
    return false;
  }
  return true;
}

bool ChapterTextAnchor::paragraph(const std::shared_ptr<Epub>& epub, uint16_t spine, uint16_t paragraph, char* output,
                                  size_t capacity, Coordinates coordinates) {
  if (output && capacity) output[0] = 0;
  if (!context_ || !epub || !output || !capacity || !paragraph || paragraph == UINT16_MAX ||
      uint8_t(coordinates) > uint8_t(Coordinates::Source) || spine >= epub->getSpineItemsCount())
    return false;
  auto& c = *context_;
  c.spine = spine;
  c.requested = paragraph;
  c.element = false;
  c.targetDepth = 0;
  const auto href = epub->getSpineItem(spine).href;
  if (href.empty() || !c.parse(epub, href, Context::Mode::Paragraph) || !c.parse(epub, href, Context::Mode::Index) ||
      (coordinates == Coordinates::Source && !c.mapToSource(epub)) || !c.format(output, capacity) ||
      (coordinates == Coordinates::Source && (!c.mapFromSource(epub) || c.spine != spine))) {
    output[0] = 0;
    return false;
  }
  return true;
}
