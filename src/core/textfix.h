// Make mesh message text displayable with the panel's fonts (basic Latin plus colour emoji):
//  - MeshCore mentions "@[Name]" become "@Name"
//  - emoji the panel has a picture for are kept (emoji_ranges.h); the marks that only join or modify them
//    (variation selectors, joiners, skin tones) are dropped, so a combined emoji shows as its parts
//  - other symbols the fonts can't draw are dropped instead of showing as boxes
//  - common typographic characters and accented letters get plain equivalents
#pragma once
#include <cstdint>
#include <string>

#include "emoji_ranges.h"
#include "kblayouts.h"

namespace st {

// Whether names (nodes, contacts, channels) show their emoji or have them left out. A setting; see displayName().
inline bool &emojiInNames() {
  static bool on = true;
  return on;
}

inline std::string displayText(const std::string &in, bool emoji = true) {
  std::string out;
  out.reserve(in.size());
  size_t i = 0, n = in.size();
  while (i < n) {
    unsigned char c = (unsigned char)in[i];
    // @[Name] -> @Name
    if (c == '@' && i + 1 < n && in[i + 1] == '[') {
      size_t close = in.find(']', i + 2);
      if (close != std::string::npos && close - i < 40) {
        out += '@';
        out += displayText(in.substr(i + 2, close - i - 2), emoji);
        i = close + 1;
        continue;
      }
    }
    if (c < 0x80) {
      out += (char)c;
      i++;
      continue;
    }
    // decode one UTF-8 code point
    uint32_t cp = 0;
    int len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
    if (len == 1 || i + len > n) {
      i++;
      continue;
    }
    cp = c & (0xFF >> (len + 1));
    for (int k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)in[i + k] & 0x3F);
    i += len;
    if (emoji && isEmoji(cp)) {
      out.append(in, i - len, len);
      continue;
    }
    if ((cp >= 0xC0 && cp <= 0xFF) || st::kbExtraLetter(cp)) {  // letters with accents: the panel's fonts draw them (font_latin_NN.c)
      out.append(in, i - len, len);
      continue;
    }
    const char *rep = nullptr;
    switch (cp) {
      case 0x2018: case 0x2019: case 0x201B: case 0x2032: rep = "'"; break;
      case 0x201C: case 0x201D: case 0x201E: case 0x2033: rep = "\""; break;
      case 0x2013: case 0x2014: case 0x2212: rep = "-"; break;
      case 0x2026: rep = "..."; break;
      case 0x00A0: case 0x2009: case 0x202F: rep = " "; break;
      case 0x00B0: rep = " deg"; break;
      case 0x00D7: rep = "x"; break;
      case 0x2022: case 0x00B7: rep = "*"; break;
      case 0x2192: case 0x27A1: rep = "->"; break;
      case 0x2190: rep = "<-"; break;
      case 0x00DF: rep = "ss"; break;
      case 0x00E6: rep = "ae"; break;
      case 0x00C6: rep = "AE"; break;
      default: break;
    }
    if (!rep && cp >= 0xC0 && cp <= 0x17F) {
      // accented Latin letters -> base letter
      static const char *lat1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
      static const char *latA = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
      char b = cp < 0x100 ? lat1[cp - 0xC0] : (cp - 0x100 < 128 ? latA[cp - 0x100] : '?');
      out += b;
      continue;
    }
    if (rep) out += rep;
    // everything else (emoji without a picture, variation selectors, joiners, skin tones, CJK...) is dropped
  }
  // tidy a leading space left by a dropped emoji
  size_t s = out.find_first_not_of(' ');
  return s == std::string::npos ? std::string() : out.substr(s);
}

// A node, contact, channel or chat name as shown on screen: displayText() (characters the fonts can't draw are
// dropped, not shown as boxes), tidied. Emoji are shown, or left out when the "emoji in names" setting is off.
// A name with nothing left would come out empty, so it becomes the start of the ID instead (or "(unnamed)"
// when there is no ID). For display only: stored names stay as they are, since search and channel matching
// use them.
inline std::string displayName(const std::string &name, const std::string &id = std::string()) {
  std::string t = displayText(name, emojiInNames()), out;
  for (char ch : t)
    if (!(ch == ' ' && (out.empty() || out.back() == ' '))) out += ch;  // no leading or doubled spaces
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.empty() && !name.empty()) out = id.empty() ? "(unnamed)" : id.substr(0, 8);
  return out;
}
inline std::string displayName(const char *name, const char *id = "") { return displayName(std::string(name ? name : ""), std::string(id ? id : "")); }

// ---- UTF-8 bits for text that is typed and sent (an emoji is 4 bytes, and some are followed by a 3-byte mark)

// One character as UTF-8.
inline std::string utf8(uint32_t cp) {
  std::string o;
  if (cp < 0x80) o += (char)cp;
  else if (cp < 0x800) o += (char)(0xC0 | (cp >> 6)), o += (char)(0x80 | (cp & 0x3F));
  else if (cp < 0x10000) o += (char)(0xE0 | (cp >> 12)), o += (char)(0x80 | ((cp >> 6) & 0x3F)), o += (char)(0x80 | (cp & 0x3F));
  else o += (char)(0xF0 | (cp >> 18)), o += (char)(0x80 | ((cp >> 12) & 0x3F)), o += (char)(0x80 | ((cp >> 6) & 0x3F)), o += (char)(0x80 | (cp & 0x3F));
  return o;
}

// The longest start of `s` that fits in maxBytes without cutting a character in half.
inline std::string utf8Clip(const std::string &s, size_t maxBytes) {
  if (s.size() <= maxBytes) return s;
  size_t n = maxBytes;
  while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;  // s[n] continues a character that started earlier
  return s.substr(0, n);
}

// Where the character number `chars` starts, in bytes (the end of the text if it is shorter).
inline size_t utf8Offset(const std::string &s, size_t chars) {
  size_t i = 0;
  while (i < s.size() && chars > 0) {
    i++;
    while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
    chars--;
  }
  return i;
}

// The character that ends just before byte `pos` (0 when there is none).
inline uint32_t utf8Before(const std::string &s, size_t pos) {
  if (pos == 0 || pos > s.size()) return 0;
  size_t b = pos - 1;
  while (b > 0 && ((unsigned char)s[b] & 0xC0) == 0x80) b--;
  unsigned char c = (unsigned char)s[b];
  int len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
  if (len == 1 || b + len > s.size()) return c;
  uint32_t cp = c & (0xFF >> (len + 1));
  for (int k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)s[b + k] & 0x3F);
  return cp;
}

}  // namespace st
