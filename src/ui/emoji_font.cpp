// Colour emoji as an LVGL font. It sits behind each text font as its "fallback", so a label draws an emoji
// wherever its text has one, with no change to the screens themselves. The pictures are in emoji_data.c, made
// by tools/make_emoji.py from Noto Color Emoji (SIL Open Font License 1.1, see licenses/).
//
// A picture is handed to LVGL as a small image: LVGL's "image glyph" path, which is why lv_conf.h has
// LV_USE_IMGFONT on. The few one-ink signs ((c), the heavy tick, spades...) are handed over as ordinary glyph
// masks, so they take the colour of the text around them. LVGL draws one glyph completely before it asks for
// the next and the panel draws from a single thread, so one shared work area is enough. It comes from LVGL's
// heap (PSRAM on the panel) the first time an emoji is drawn.
//
// Memory: on the CrowPanel 7" (ESP32-S3) the program and its constant data are copied into PSRAM when the
// panel starts, so the tables in emoji_data.c are PSRAM the map and the chats cannot use. That is why one
// size is stored, packed, and the smaller size is scaled from it here (3.1.32-3.1.34 stored two unpacked
// sizes: 832 KB of the panel's 8 MB, and the map ran short). tools/make_emoji.py has the same unpacking and
// scaling, and the tests compare this file's output with its for every picture.
#include "fonts.h"

#include <algorithm>
#include <vector>

#include "core/emoji_ranges.h"
#include "emoji_data.h"

extern "C" {
extern const lv_font_t font_latin_12, font_latin_14, font_latin_16, font_latin_18, font_latin_20, font_latin_24, font_latin_28;
}

namespace {

// One stored picture, EMOJI_PX high at most.
struct Glyph {
  int w, h, ofsY, colours;
  const uint8_t *head;  // the four bytes above and the colours: 4 + 2 * colours bytes
  const uint8_t *packed;
  int packedLen;
};

bool locate(uint32_t cp, Glyph &g) {
  int lo = 0, hi = EMOJI_COUNT - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (cp < emoji_cps[mid]) hi = mid - 1;
    else if (cp > emoji_cps[mid]) lo = mid + 1;
    else {
      const uint8_t *p = emoji_blob + emoji_ofs[mid];
      int len = (int)(emoji_ofs[mid + 1] - emoji_ofs[mid]);
      if (len < 4) return false;
      g.w = p[0];
      g.h = p[1];
      g.ofsY = (int8_t)p[2];
      g.colours = p[3];
      if (g.w <= 0 || g.h <= 0 || g.w > EMOJI_MAX_W || g.h > EMOJI_MAX_H || g.colours > 16 || len < 4 + 2 * g.colours) return false;
      g.head = p;
      g.packed = p + 4 + 2 * g.colours;
      g.packedLen = len - 4 - 2 * g.colours;
      int bottom = EMOJI_PX - (g.ofsY + EMOJI_DROP);  // its rows lie inside its line; the scaling counts on it
      return bottom <= EMOJI_PX && bottom - g.h >= 0;
    }
  }
  return false;
}

// The pixels of a picture, unpacked: w * h bytes, transparency (0..15) in the high half and the colour number
// in the low half. The packing is in tools/make_emoji.py: bits, first bit of a byte first; a 1 and 8 bits is
// one byte as it is, a 0 with EMOJI_BACK_BITS and EMOJI_RUN_BITS repeats bytes already written. False if the
// data is damaged; nothing is read or written out of bounds either way.
bool unpack(const Glyph &g, uint8_t *out) {
  const int n = g.w * g.h;
  const uint8_t *p = g.packed, *end = g.packed + g.packedLen;
  uint32_t acc = 0;
  int bits = 0, o = 0;
  auto take = [&](int k, uint32_t &v) {
    while (bits < k) {
      if (p >= end) return false;
      acc = (acc << 8) | *p++;
      bits += 8;
    }
    bits -= k;
    v = (acc >> bits) & ((1u << k) - 1);
    return true;
  };
  while (o < n) {
    uint32_t flag, v;
    if (!take(1, flag)) return false;
    if (flag) {
      if (!take(8, v)) return false;
      out[o++] = (uint8_t)v;
      continue;
    }
    uint32_t back, run;
    if (!take(EMOJI_BACK_BITS, back) || !take(EMOJI_RUN_BITS, run)) return false;
    back += 1;
    run += EMOJI_RUN_MIN;
    if ((int)back > o || o + (int)run > n) return false;
    for (uint32_t i = 0; i < run; i++, o++) out[o] = out[o - back];
  }
  return true;
}

// The small size is the stored one scaled by N / D (15 / 18).
constexpr int N = 5, D = 6;
static_assert(EMOJI_SMALL_PX * D == EMOJI_PX * N, "the small emoji size must be N/D of the stored size");

struct Box {
  int w, h, ofsY;
  int y0, y1, j0;  // the stored picture's rows within its line, and the small picture's first row in its line
};
Box boxOf(const Glyph &g, bool small) {
  Box b;
  b.y1 = EMOJI_PX - (g.ofsY + EMOJI_DROP);
  b.y0 = b.y1 - g.h;
  if (!small) {
    b.w = g.w;
    b.h = g.h;
    b.ofsY = g.ofsY;
    b.j0 = b.y0;
    return b;
  }
  b.j0 = (b.y0 * N) / D;
  int j1 = (b.y1 * N + D - 1) / D;
  b.w = (g.w * N + D - 1) / D;
  b.h = j1 - b.j0;
  b.ofsY = -EMOJI_DROP + (EMOJI_SMALL_PX - j1);
  return b;
}

struct Work {
  uint32_t argb[EMOJI_MAX_W * EMOJI_MAX_H];  // one picture the way LVGL takes it, ARGB8888
  uint8_t raw[EMOJI_MAX_W * EMOJI_MAX_H];    // the same picture as stored
};
Work *work = nullptr;

// One picture, drawn: into work->argb, or into `mask` (one byte a pixel, `stride` bytes a row) when it is a
// one-ink picture. At the stored size, or scaled small: every small pixel is the average of the stored pixels
// under it, weighted by how much of each it covers. False when there is no memory or the data is damaged.
bool render(const Glyph &g, bool small, uint8_t *mask, uint32_t stride) {
  if (!work) work = (Work *)lv_malloc(sizeof(Work));
  if (!work || !unpack(g, work->raw)) return false;
  if (!g.colours && !mask) return false;
  uint32_t pal[16] = {0};
  for (int i = 0; i < g.colours; i++) {
    uint32_t c = g.head[4 + 2 * i] | ((uint32_t)g.head[5 + 2 * i] << 8);  // RGB565
    uint32_t r = (c >> 11) & 31, gr = (c >> 5) & 63, b = c & 31;
    pal[i] = (((r << 3) | (r >> 2)) << 16) | (((gr << 2) | (gr >> 4)) << 8) | ((b << 3) | (b >> 2));
  }
  if (!small) {
    for (int y = 0; y < g.h; y++)
      for (int x = 0; x < g.w; x++) {
        uint8_t v = work->raw[y * g.w + x];
        if (g.colours) work->argb[y * g.w + x] = ((uint32_t)((v >> 4) * 17) << 24) | pal[v & 15];
        else mask[y * stride + x] = (uint8_t)((v >> 4) * 17);
      }
    return true;
  }
  const Box b = boxOf(g, true);
  for (int j = 0; j < b.h; j++) {
    const int J = b.j0 + j;  // this row within the small line; it covers D * J .. D * J + D of the stored rows, in Nths
    for (int i = 0; i < b.w; i++) {
      uint32_t sa = 0, sr = 0, sg = 0, sb = 0;
      for (int yy = (D * J) / N; yy <= (D * J + D - 1) / N; yy++) {
        int wy = std::min(D * J + D, N * yy + N) - std::max(D * J, N * yy);
        if (wy <= 0 || yy < b.y0 || yy >= b.y1) continue;
        for (int xx = (D * i) / N; xx <= (D * i + D - 1) / N; xx++) {
          int wx = std::min(D * i + D, N * xx + N) - std::max(D * i, N * xx);
          if (wx <= 0 || xx >= g.w) continue;
          uint8_t v = work->raw[(yy - b.y0) * g.w + xx];
          uint32_t k = (uint32_t)(wx * wy) * ((v >> 4) * 17u);
          sa += k;
          if (g.colours && k) {
            uint32_t c = pal[v & 15];
            sr += ((c >> 16) & 255) * k;
            sg += ((c >> 8) & 255) * k;
            sb += (c & 255) * k;
          }
        }
      }
      uint32_t a = (sa + D * D / 2) / (D * D);
      if (!g.colours) mask[j * stride + i] = (uint8_t)a;
      else work->argb[j * b.w + i] = sa ? (a << 24) | ((sr / sa) << 16) | ((sg / sa) << 8) | (sb / sa) : 0;
    }
  }
  return true;
}

struct Face {
  bool small;
};
const Face faceSmall = {true}, faceLarge = {false};

bool glyphDsc(const lv_font_t *font, lv_font_glyph_dsc_t *d, uint32_t letter, uint32_t) {
  d->glyph_index = 0;
  d->entry = nullptr;
  d->is_placeholder = 0;
  d->ofs_x = 0;
  d->ofs_y = 0;
  if (st::isEmojiModifier(letter)) {  // joiners, variation selectors, skin tones: no room, nothing drawn
    d->adv_w = d->box_w = d->box_h = 0;
    d->format = LV_FONT_GLYPH_FORMAT_A8;
    return true;
  }
  Glyph g;
  if (!locate(letter, g)) return false;
  const Box b = boxOf(g, ((const Face *)font->dsc)->small);
  d->box_w = (uint16_t)b.w;
  d->box_h = (uint16_t)b.h;
  d->adv_w = (uint16_t)(b.w + 2);
  d->ofs_x = 1;
  d->ofs_y = (int16_t)b.ofsY;
  d->format = g.colours ? LV_FONT_GLYPH_FORMAT_IMAGE : LV_FONT_GLYPH_FORMAT_A8;
  return true;
}

lv_image_dsc_t scratchImage;

const void *glyphBitmap(lv_font_glyph_dsc_t *d, uint32_t letter, lv_draw_buf_t *buf) {
  Glyph g;
  if (!d->resolved_font || !locate(letter, g)) return nullptr;
  const bool small = ((const Face *)d->resolved_font->dsc)->small;
  if (!g.colours) {  // one ink: an 8-bit mask in the buffer LVGL made for this glyph
    if (!buf || !buf->data) return nullptr;
    return render(g, small, buf->data, buf->header.stride) ? buf : nullptr;
  }
  if (!render(g, small, nullptr, 0)) return nullptr;  // no memory: LVGL draws its empty box instead
  const Box b = boxOf(g, small);
  scratchImage.header.magic = LV_IMAGE_HEADER_MAGIC;
  scratchImage.header.cf = LV_COLOR_FORMAT_ARGB8888;
  scratchImage.header.flags = 0;
  scratchImage.header.w = (uint32_t)b.w;
  scratchImage.header.h = (uint32_t)b.h;
  scratchImage.header.stride = (uint32_t)b.w * 4;
  scratchImage.data = (const uint8_t *)work->argb;
  scratchImage.data_size = (uint32_t)(b.w * b.h) * 4;
  return &scratchImage;
}

lv_font_t emojiFont(const Face *face) {
  lv_font_t f = {};
  f.get_glyph_dsc = glyphDsc;
  f.get_glyph_bitmap = glyphBitmap;
  f.line_height = face->small ? EMOJI_SMALL_PX : EMOJI_PX;
  f.base_line = EMOJI_DROP;
  f.subpx = LV_FONT_SUBPX_NONE;
  f.kerning = LV_FONT_KERNING_NONE;
  f.dsc = face;
  return f;
}

lv_font_t withEmoji(const lv_font_t &text, const lv_font_t *emoji) {
  lv_font_t f = text;
  f.fallback = emoji;
  return f;
}

// The letters with accents (Latin-1: Ä Ö Ü ß, é è à ç, ñ, å ø æ ...) are not in LVGL's built-in fonts:
// font_latin_NN.c holds just those (U+00C0-U+00FF), made with lv_font_conv from the same Montserrat (the command is
// at the top of each file). They sit between the text font and the emoji: text -> accented letters -> emoji.
lv_font_t withLatin(const lv_font_t &text, const lv_font_t &latin, const lv_font_t *emoji) {
  static lv_font_t keep[7];  // each of these fonts needs its own copy to point at its emoji
  static int used = 0;
  lv_font_t *g = &keep[used++ % 7];
  *g = latin;
  g->fallback = emoji;
  lv_font_t f = text;
  f.fallback = g;
  return f;
}

// 15-pixel pictures fit the lines of 12 and 14 pixel text; 18-pixel pictures fit 16 pixel text exactly and
// sit at about capital-letter height in the larger sizes.
const lv_font_t emojiSmall = emojiFont(&faceSmall);
const lv_font_t emojiLarge = emojiFont(&faceLarge);

}  // namespace

namespace ui {

const lv_font_t font12 = withLatin(lv_font_montserrat_12, font_latin_12, &emojiSmall);
const lv_font_t font14 = withLatin(lv_font_montserrat_14, font_latin_14, &emojiSmall);
const lv_font_t font16 = withLatin(lv_font_montserrat_16, font_latin_16, &emojiLarge);
const lv_font_t font18 = withLatin(lv_font_montserrat_18, font_latin_18, &emojiLarge);
const lv_font_t font20 = withLatin(lv_font_montserrat_20, font_latin_20, &emojiLarge);
const lv_font_t font24 = withLatin(lv_font_montserrat_24, font_latin_24, &emojiLarge);
const lv_font_t font28 = withLatin(lv_font_montserrat_28, font_latin_28, &emojiLarge);

bool emojiInfo(uint32_t cp, int textPx, int *w, int *h, bool *colour) {
  Glyph g;
  if (!locate(cp, g)) return false;
  const Box b = boxOf(g, textPx <= 14);
  if (w) *w = b.w;
  if (h) *h = b.h;
  if (colour) *colour = g.colours > 0;
  return true;
}

// For the tests: one sum over every picture as this file draws it, to compare with the sums the generator
// worked out its own way (EMOJI_ART_SUM: unpacked; EMOJI_SMALL_SUM: scaled small). 0 if any picture fails.
uint32_t emojiSumForTest(bool small) {
  uint32_t sum = 2166136261u;
  auto add = [&](uint32_t byte) { sum = (sum ^ (byte & 255)) * 16777619u; };
  std::vector<uint8_t> maskBuf(EMOJI_MAX_W * EMOJI_MAX_H);
  uint8_t *mask = maskBuf.data();
  for (int n = 0; n < EMOJI_COUNT; n++) {
    Glyph g;
    if (!locate(emoji_cps[n], g) || !render(g, small, mask, EMOJI_MAX_W)) return 0;
    const Box b = boxOf(g, small);
    if (!small) {  // the stored bytes: the header, the colours, the unpacked pixels
      for (int i = 0; i < 4 + 2 * g.colours; i++) add(g.head[i]);
      for (int i = 0; i < g.w * g.h; i++) add(work->raw[i]);
      continue;
    }
    add((uint32_t)b.w);
    add((uint32_t)b.h);
    add((uint32_t)b.ofsY);
    add(g.colours ? 1 : 0);
    for (int y = 0; y < b.h; y++)
      for (int x = 0; x < b.w; x++) {
        if (!g.colours) {
          add(mask[y * EMOJI_MAX_W + x]);
          continue;
        }
        uint32_t c = work->argb[y * b.w + x];
        add(c);
        add(c >> 8);
        add(c >> 16);
        add(c >> 24);
      }
  }
  return sum;
}

}  // namespace ui
