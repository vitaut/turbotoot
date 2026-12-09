#include "core/text_layout.hpp"

#include <algorithm>

#include "core/unicode.hpp"

namespace turbotoot::text {
namespace {

constexpr std::size_t npos = std::string_view::npos;

bool isWordJoiner(char c) { return c == '-' || c == '/'; }

class ParagraphWrapper {
 public:
  ParagraphWrapper(std::string_view text, int width, std::vector<LineSpan>& lines)
      : text_(text), width_(width), lines_(lines) {}

  void wrap(std::size_t begin, std::size_t end) {
    const std::string_view paragraph = text_.substr(0, end);
    lineStart_ = begin;
    std::size_t pos = begin;
    while (pos < end) {
      if (text_[pos] == ' ') {
        std::size_t runEnd = pos;
        while (runEnd < end && text_[runEnd] == ' ') ++runEnd;
        if (pos > lineStart_) setBreak(pos, runEnd);
        lineWidth_ += static_cast<int>(runEnd - pos);
        pos = runEnd;
        continue;
      }
      const std::size_t next = unicode::nextGraphemeBoundary(paragraph, pos);
      const int width = unicode::displayWidth(text_.substr(pos, next - pos));
      const bool wide = width > 1;
      const bool joiner = next - pos == 1 && isWordJoiner(text_[pos]);
      if (wide && pos > lineStart_) setBreak(pos, pos);
      if (lineWidth_ > 0 && lineWidth_ + width > width_) {
        if (breakEnd_ != npos) {
          pushLine(breakEnd_);
          lineStart_ = breakResume_;
          lineWidth_ = widthAfterBreak_;
        } else {
          pushLine(pos);
          lineStart_ = pos;
          lineWidth_ = 0;
        }
        breakEnd_ = npos;
        continue;  // Place the same cluster on the new line.
      }
      lineWidth_ += width;
      widthAfterBreak_ += width;
      pos = next;
      const bool joinsWord = joiner && pos < end && text_[pos] != ' ' && !isWordJoiner(text_[pos]);
      if (wide || joinsWord) setBreak(pos, pos);
    }
    pushLine(end);
  }

 private:
  // Records that the current line may end at `end` with the next one starting
  // at `resume` (any spaces in between are dropped).
  void setBreak(std::size_t end, std::size_t resume) {
    breakEnd_ = end;
    breakResume_ = resume;
    widthAfterBreak_ = 0;
  }

  void pushLine(std::size_t end) {
    while (end > lineStart_ && text_[end - 1] == ' ') --end;
    lines_.push_back({lineStart_, end});
  }

  std::string_view text_;
  int width_;
  std::vector<LineSpan>& lines_;
  std::size_t lineStart_ = 0;
  int lineWidth_ = 0;
  std::size_t breakEnd_ = npos;
  std::size_t breakResume_ = npos;
  int widthAfterBreak_ = 0;  // Columns between breakResume_ and the current position.
};

}  // namespace

std::vector<LineSpan> wrap(std::string_view text, int width) {
  width = std::max(width, 1);
  std::vector<LineSpan> lines;
  for (std::size_t begin = 0;;) {
    const std::size_t end = std::min(text.find('\n', begin), text.size());
    ParagraphWrapper(text, width, lines).wrap(begin, end);
    if (end == text.size()) break;
    begin = end + 1;
  }
  return lines;
}

std::vector<std::string> wrapToStrings(std::string_view text, int width) {
  std::vector<std::string> result;
  for (const LineSpan& line : wrap(text, width))
    result.emplace_back(text.substr(line.begin, line.end - line.begin));
  return result;
}

std::size_t prefixFitting(std::string_view text, int width) noexcept {
  std::size_t pos = 0;
  int used = 0;
  while (pos < text.size()) {
    const std::size_t next = unicode::nextGraphemeBoundary(text, pos);
    used += unicode::displayWidth(text.substr(pos, next - pos));
    if (used > width) break;
    pos = next;
  }
  return pos;
}

std::string truncate(std::string_view text, int width) {
  if (width <= 0) return {};
  if (unicode::displayWidth(text) <= width) return std::string(text);
  std::string result(text.substr(0, prefixFitting(text, width - 1)));
  result += "\u2026";
  return result;
}

}  // namespace turbotoot::text
