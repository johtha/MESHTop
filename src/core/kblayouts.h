// On-screen keyboard layouts, one line per country: the three letter rows of the lower-case page, one key per
// character (UTF-8). The keyboard adds LVGL's own keys around them (1#, ABC/abc, backspace, new line, the bottom
// row) and makes the capitals itself. The user picks one on the settings page ("Keyboard layout"); it is saved as
// `kblayout` and used by the message box and Find. The first entry is the default; an unknown id is English.
//
// Adding a layout
//  1. Add a line to KB_LAYOUTS:
//     - id: the language's two-letter code. Saved in the settings: never change or reuse one.
//     - name: shown on the settings page, in the language itself, with the kind of layout ("Polski (QWERTY)").
//     - rows: lower case, as on a phone keyboard in that country. Row 3 normally starts with "_-" and ends with
//       ".,:" like English. Up to about eleven letters a row still give keys wide enough to hit.
//     - own: the language's letters that have no key of their own, as pairs of key and letter
//       ("s" "\xC3\x9F" is ß on s).
//       The first for a key is shown small on it, and all of them come first in the row when the key is held.
//  2. A letter in `own` must also be behind that key in KB_MORE: add it there if it is new.
//  3. A letter beyond Latin-1 (U+0100 and up) needs the fonts and the text filter:
//     - add it, lower and upper case, to kbExtraLetter;
//     - make the fonts again with lv_font_conv, the command at the top of src/ui/font_latin_NN.c with the new code
//       points added to -r, for all seven sizes (12 14 16 18 20 24 28);
//     - kbUpper knows the capitals of Latin Extended-A (U+0100-U+017F); for other letters, teach it.
//  4. Run the simulator (make -C sim && ./sim/build/scopething-sim). Its checks find a letter missing from the
//     fonts or without its capital, and an own letter that isn't behind its key.
//  Nothing else: the settings page lists this table, and both keyboards build their keys from it.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace st {

struct KbLayout {
  const char *id, *name;
  const char *rows[3];
  const char *own;  // the language's own letters that have no key: pairs of key and letter ("s" "ß"). The first for a
                    // key is shown small on it; all come first when it is held. Letters of other languages are behind
                    // the keys too, unmarked.
};

inline const KbLayout KB_LAYOUTS[] = {
    {"en", "English (QWERTY)", {"qwertyuiop", "asdfghjkl", "_-zxcvbnm.,:"}, ""},
    {"de", "Deutsch (QWERTZ)", {"qwertzuiop\xC3\xBC", "asdfghjkl\xC3\xB6\xC3\xA4", "_-yxcvbnm.,:"}, "s\xC3\x9F"},  // ß
    {"fr", "Fran\xC3\xA7" "ais (AZERTY)", {"azertyuiop", "qsdfghjklm", "_-wxcvbn'.,:"},
     "e\xC3\xA9" "a\xC3\xA0" "c\xC3\xA7" "u\xC3\xB9" "i\xC3\xAE" "o\xC3\xB4"},  // é à ç ù î ô
    {"es", "Espa\xC3\xB1ol (QWERTY)", {"qwertyuiop", "asdfghjkl\xC3\xB1", "_-zxcvbnm.,:"},
     "a\xC3\xA1" "e\xC3\xA9" "i\xC3\xAD" "o\xC3\xB3" "u\xC3\xBA"},  // á é í ó ú
    {"sv", "Svenska / Suomi (QWERTY)", {"qwertyuiop\xC3\xA5", "asdfghjkl\xC3\xB6\xC3\xA4", "_-zxcvbnm.,:"}, ""},
    {"no", "Norsk / Dansk (QWERTY)", {"qwertyuiop\xC3\xA5", "asdfghjkl\xC3\xB8\xC3\xA6", "_-zxcvbnm.,:"}, ""},
    {"pl", "Polski (QWERTY)", {"qwertyuiop", "asdfghjkl", "_-zxcvbnm.,:"},
     "a\xC4\x85" "c\xC4\x87" "e\xC4\x99" "l\xC5\x82" "n\xC5\x84" "o\xC3\xB3" "s\xC5\x9B" "z\xC5\xBC" "z\xC5\xBA"},  // ą ć ę ł ń ó ś ż ź
    {"hu", "Magyar (QWERTZ)", {"qwertzuiop", "asdfghjkl", "_-yxcvbnm.,:"},
     "a\xC3\xA1" "e\xC3\xA9" "i\xC3\xAD" "o\xC3\xB6" "o\xC3\xB3" "o\xC5\x91" "u\xC3\xBC" "u\xC3\xBA" "u\xC5\xB1"},  // á é í ö ó ő ü ú ű
};
inline constexpr int KB_LAYOUT_COUNT = sizeof(KB_LAYOUTS) / sizeof(KB_LAYOUTS[0]);

inline const KbLayout &kbLayout(const std::string &id) {
  for (const KbLayout &l : KB_LAYOUTS)
    if (id == l.id) return l;
  return KB_LAYOUTS[0];
}

// one key of a row: the next UTF-8 character; its code point in *cp
inline std::string kbNextKey(const char *&p, uint32_t *cp) {
  const unsigned char c = (unsigned char)*p;
  int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
  uint32_t v = n == 1 ? c : c & (0x3F >> (n - 1));
  for (int i = 1; i < n && p[i]; i++) v = (v << 6) | ((unsigned char)p[i] & 0x3F);
  std::string k(p, strnlen(p, n));
  p += k.size();
  *cp = v;
  return k;
}

// More letters behind a key: hold the key and they come up above it (see kbMoreList for which, in which order).
// Lower case; the keyboard makes the capitals.
inline const char *const KB_MORE[][2] = {
    {"a", "\xC3\xA0\xC3\xA1\xC3\xA2\xC3\xA4\xC3\xA6\xC3\xA5\xC3\xA3\xC4\x85"},  // à á â ä æ å ã ą
    {"c", "\xC3\xA7\xC4\x87"},                                                     // ç ć
    {"e", "\xC3\xA9\xC3\xA8\xC3\xAA\xC3\xAB\xC4\x99"},                            // é è ê ë ę
    {"i", "\xC3\xAD\xC3\xAC\xC3\xAE\xC3\xAF"},                                    // í ì î ï
    {"l", "\xC5\x82"},                                                             // ł
    {"n", "\xC3\xB1\xC5\x84"},                                                     // ñ ń
    {"o", "\xC3\xB6\xC3\xB3\xC3\xB2\xC3\xB4\xC3\xB8\xC3\xB5\xC5\x91"},          // ö ó ò ô ø õ ő
    {"s", "\xC3\x9F\xC5\x9B"},                                                     // ß ś
    {"u", "\xC3\xBC\xC3\xBA\xC3\xB9\xC3\xBB\xC5\xB1"},                            // ü ú ù û ű
    {"y", "\xC3\xBD\xC3\xBF"},                                                     // ý ÿ
    {"z", "\xC5\xBC\xC5\xBA"},                                                     // ż ź
};
// the letters behind a key ("s" or "S"), or nullptr
inline const char *kbMore(const char *key) {
  if (!key || !key[0] || key[1]) return nullptr;
  char c = key[0] >= 'A' && key[0] <= 'Z' ? (char)(key[0] + 32) : key[0];
  for (const auto &m : KB_MORE)
    if (m[0][0] == c) return m[1];
  return nullptr;
}

// the language's own letters behind a key ("s" or "S" -> "ß" in German), in the layout's order; none: empty
inline std::vector<std::string> kbOwn(const KbLayout &l, const char *key) {
  std::vector<std::string> out;
  if (!key || !key[0] || key[1] || !l.own) return out;
  char c = key[0] >= 'A' && key[0] <= 'Z' ? (char)(key[0] + 32) : key[0];
  for (const char *p = l.own; *p;) {
    char k = *p++;
    uint32_t cp;
    std::string letter = kbNextKey(p, &cp);
    if (k == c) out.push_back(letter);
  }
  return out;
}
// the one shown small on the key: the first
inline std::string kbHint(const KbLayout &l, const char *key) {
  auto own = kbOwn(l, key);
  return own.empty() ? "" : own[0];
}

// the letters behind a key in a layout, lower case: the language's own first, then the others of KB_MORE. The
// Polish and Hungarian letters (beyond Latin-1) only in a layout whose own they are: German s gives ß, not ś.
inline bool kbExtraLetter(uint32_t cp);
inline std::vector<std::string> kbMoreList(const KbLayout &l, const char *key) {
  std::vector<std::string> out = kbOwn(l, key);
  const char *more = kbMore(key);
  for (const char *p = more ? more : ""; *p;) {
    uint32_t cp;
    std::string k = kbNextKey(p, &cp);
    bool have = false;
    for (const std::string &o : out) have = have || o == k;
    if (!have && !kbExtraLetter(cp)) out.push_back(k);
  }
  return out;
}

// letters beyond Latin-1 that the fonts have, for Polish and Hungarian; lower and upper case
inline bool kbExtraLetter(uint32_t cp) {
  return (cp >= 0x104 && cp <= 0x107) || cp == 0x118 || cp == 0x119 || (cp >= 0x141 && cp <= 0x144) || cp == 0x150 ||
         cp == 0x151 || cp == 0x15A || cp == 0x15B || cp == 0x170 || cp == 0x171 || (cp >= 0x179 && cp <= 0x17C);
}

inline bool kbIsLetter(uint32_t cp) { return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= 0xC0 && cp <= 0x24F && cp != 0xD7 && cp != 0xF7); }

// the capital of a key on the lower-case page (ß has none on a phone keyboard either: it stays)
inline std::string kbUpper(const std::string &key, uint32_t cp) {
  if (cp >= 'a' && cp <= 'z') return std::string(1, (char)(cp - 32));
  uint32_t u = 0;
  if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) u = cp - 0x20;
  // Latin Extended-A comes in pairs: capital on the even code point, except in 0139-0148 and 0179-017E
  else if (cp >= 0x100 && cp <= 0x17F && kbExtraLetter(cp)) {
    const bool oddCapitals = (cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E);
    if ((cp % 2 == 1) != oddCapitals) u = cp - 1;
  }
  if (!u) return key;
  return std::string{(char)(0xC0 | (u >> 6)), (char)(0x80 | (u & 0x3F))};
}

}  // namespace st
