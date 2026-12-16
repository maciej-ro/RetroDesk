// RetroDesk – picture files: JPEG (JPEGDEC), PNG (PNGdec) and BMP (own reader).
#include "image.h"
#include "../system/platform.h"
#include "../../third_party/jpegdec/JPEGDEC.h"
#undef REGISTER_WIDTH   // both decoders define it; each uses its own inside its own .cpp
#include "../../third_party/pngdec/PNGdec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <new>
#include <vector>

namespace img {

// ---- helpers ----------------------------------------------------------------------------------
static void setErr(Result &r, const char *e) { snprintf(r.err, sizeof(r.err), "%s", e); }

bool isPicture(const char *name) {
  const char *d = strrchr(name, '.');
  if (!d) return false;
  return !strcasecmp(d, ".jpg") || !strcasecmp(d, ".jpeg") || !strcasecmp(d, ".png") || !strcasecmp(d, ".bmp");
}

enum Kind { K_NONE, K_JPEG, K_PNG, K_BMP };
static Kind sniff(FILE *f) {
  uint8_t m[8] = {0};
  size_t n = fread(m, 1, 8, f);
  fseek(f, 0, SEEK_SET);
  if (n >= 3 && m[0] == 0xFF && m[1] == 0xD8 && m[2] == 0xFF) return K_JPEG;
  if (n >= 8 && !memcmp(m, "\x89PNG\r\n\x1a\n", 8)) return K_PNG;
  if (n >= 2 && m[0] == 'B' && m[1] == 'M') return K_BMP;
  return K_NONE;
}
static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t le16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

// Find the picture size for the fit calculation (and for probe()).
static bool readSize(FILE *f, Kind k, int &w, int &h) {
  uint8_t b[32];
  if (k == K_PNG) {
    if (fread(b, 1, 24, f) != 24) return false;
    w = be32(b + 16);
    h = be32(b + 20);
  } else if (k == K_BMP) {
    if (fread(b, 1, 26, f) != 26) return false;
    w = (int32_t)le32(b + 18);
    h = (int32_t)le32(b + 22);
    if (h < 0) h = -h;
  } else if (k == K_JPEG) {   // walk the markers up to the frame header (SOFn)
    fseek(f, 2, SEEK_SET);
    for (int guard = 0; guard < 200; guard++) {
      int c = fgetc(f);
      while (c != EOF && c != 0xFF) c = fgetc(f);
      while (c == 0xFF) c = fgetc(f);
      if (c == EOF) return false;
      if (c == 0xD8 || (c >= 0xD0 && c <= 0xD7) || c == 0x01) continue;
      if (fread(b, 1, 2, f) != 2) return false;
      int len = (b[0] << 8) | b[1];
      if (c >= 0xC0 && c <= 0xCF && c != 0xC4 && c != 0xC8 && c != 0xCC) {
        if (fread(b, 1, 5, f) != 5) return false;
        h = (b[1] << 8) | b[2];
        w = (b[3] << 8) | b[4];
        break;
      }
      if (len < 2) return false;
      fseek(f, len - 2, SEEK_CUR);
    }
  }
  fseek(f, 0, SEEK_SET);
  return w > 0 && h > 0 && w <= 30000 && h <= 30000;
}

bool probe(const char *path, Result &r) {
  r = Result();
  FILE *f = fopen(path, "rb");
  if (!f) {
    setErr(r, "Cannot open the file");
    return false;
  }
  Kind k = sniff(f);
  r.type = k == K_JPEG ? "JPEG" : k == K_PNG ? "PNG" : k == K_BMP ? "BMP" : "";
  bool ok = k != K_NONE && readSize(f, k, r.srcW, r.srcH);
  fclose(f);
  if (!ok) setErr(r, k == K_NONE ? "Not a JPEG, PNG or BMP picture" : "Damaged picture header");
  return ok;
}

// ---- scaling ------------------------------------------------------------------------------------
// Takes source rows top to bottom and hands scaled rows (nearest neighbour) to the sink.
struct Scaler {
  int sw = 0, sh = 0, w = 0, h = 0, outRows = 0, nextTy = 0, pending = 0;
  uint16_t *xmap = nullptr, *out = nullptr;
  const BandSink *sink = nullptr;

  bool init(int sw_, int sh_, int w_, int h_, const BandSink *s) {
    sw = sw_, sh = sh_, w = w_, h = h_, sink = s;
    outRows = 8192 / w;
    outRows = outRows < 1 ? 1 : outRows > 16 ? 16 : outRows;
    xmap = (uint16_t *)malloc(w * 2);
    out = (uint16_t *)malloc((size_t)w * outRows * 2);
    if (!xmap || !out) return false;
    for (int x = 0; x < w; x++) xmap[x] = (uint16_t)(((int64_t)x * 2 + 1) * sw / (2 * w));
    return true;
  }
  ~Scaler() {
    free(xmap);
    free(out);
  }
  int srcRow(int ty) const { return (int)(((int64_t)ty * 2 + 1) * sh / (2 * h)); }
  // Is source row sy needed at all? (lets the BMP reader skip rows)
  bool wants(int sy) const { return nextTy < h && srcRow(nextTy) <= sy; }
  // n source rows starting at row sy0, `pitch` pixels apart
  void push(int sy0, int n, const uint16_t *px, int pitch) {
    while (nextTy < h) {
      int sy = srcRow(nextTy);
      if (sy >= sy0 + n) break;
      if (sy >= sy0) {
        const uint16_t *src = px + (size_t)(sy - sy0) * pitch;
        uint16_t *d = out + (size_t)pending * w;
        for (int x = 0; x < w; x++) d[x] = src[xmap[x]];
        if (++pending == outRows) flush(nextTy + 1);
      }
      nextTy++;
    }
  }
  void flush(int endTy) {
    if (pending) (*sink)(endTy - pending, pending, w, out);
    pending = 0;
  }
  void finish() { flush(nextTy); }
};

void fitSize(int srcW, int srcH, int maxW, int maxH, int maxUp, int &w, int &h) {
  double s = (double)maxW / srcW, s2 = (double)maxH / srcH;
  if (s2 < s) s = s2;
  if (s > maxUp) s = maxUp;
  w = (int)(srcW * s + 0.5);
  h = (int)(srcH * s + 0.5);
  w = w < 1 ? 1 : w > maxW ? maxW : w;
  h = h < 1 ? 1 : h > maxH ? maxH : h;
}
static void fit(Result &r, int maxW, int maxH, int maxUp) { fitSize(r.srcW, r.srcH, maxW, maxH, maxUp, r.w, r.h); }

// ---- file callbacks shared by both decoders ---------------------------------------------------
static void *cbOpen(const char *name, int32_t *size) {
  FILE *f = fopen(name, "rb");
  if (!f) return nullptr;
  fseek(f, 0, SEEK_END);
  *size = (int32_t)ftell(f);
  fseek(f, 0, SEEK_SET);
  return f;
}
static void cbClose(void *h) {
  if (h) fclose((FILE *)h);
}
static int32_t jRead(JPEGFILE *pf, uint8_t *buf, int32_t len) {
  int32_t n = (int32_t)fread(buf, 1, len, (FILE *)pf->fHandle);
  pf->iPos += n;
  return n;
}
static int32_t jSeek(JPEGFILE *pf, int32_t pos) {
  fseek((FILE *)pf->fHandle, pos, SEEK_SET);
  pf->iPos = pos;
  return pos;
}
static int32_t pRead(PNGFILE *pf, uint8_t *buf, int32_t len) {
  int32_t n = (int32_t)fread(buf, 1, len, (FILE *)pf->fHandle);
  pf->iPos += n;
  return n;
}
static int32_t pSeek(PNGFILE *pf, int32_t pos) {
  fseek((FILE *)pf->fHandle, pos, SEEK_SET);
  pf->iPos = pos;
  return pos;
}

// ---- JPEG -----------------------------------------------------------------------------------------
struct JCtx {
  Scaler *sc;
  uint16_t *band;   // one row of MCUs, full (decoded) width
  int bw, bh;       // decoded size (after the decoder's own 1/2, 1/4, 1/8 scaling)
};
static int jDraw(JPEGDRAW *d) {
  JCtx *c = (JCtx *)d->pUser;
  int rows = d->iHeight < c->bh - d->y ? d->iHeight : c->bh - d->y;
  int cols = d->iWidth < c->bw - d->x ? d->iWidth : c->bw - d->x;
  if (rows <= 0) return 1;
  if (cols > 0)
    for (int r = 0; r < rows; r++) memcpy(c->band + (size_t)r * c->bw + d->x, d->pPixels + (size_t)r * d->iWidth, cols * 2);
  if (d->x + d->iWidth >= c->bw) c->sc->push(d->y, rows, c->band, c->bw);   // the MCU row is complete
  return 1;
}

static bool decodeJpeg(const char *path, Result &r, const BandSink &sink) {
  void *mem = malloc(sizeof(JPEGDEC));
  if (!mem) {
    setErr(r, "Not enough memory for the JPEG decoder");
    return false;
  }
  JPEGDEC *j = new (mem) JPEGDEC();
  bool ok = false;
  if (!j->open(path, cbOpen, cbClose, jRead, jSeek, jDraw)) setErr(r, "Cannot read this JPEG");
  else {
    r.srcW = j->getWidth();
    r.srcH = j->getHeight();
    int scale = 1, opt = 0;
    if (j->getJPEGType() == JPEG_MODE_PROGRESSIVE) scale = 8;   // the decoder only shows progressive JPEGs at 1/8
    else
      while (scale < 8 && r.srcW / (scale * 2) >= r.w && r.srcH / (scale * 2) >= r.h) scale *= 2;
    opt = scale == 2 ? JPEG_SCALE_HALF : scale == 4 ? JPEG_SCALE_QUARTER : scale == 8 ? JPEG_SCALE_EIGHTH : 0;
    JCtx c;
    c.bw = r.srcW / scale;
    c.bh = r.srcH / scale;
    if (c.bw < 1) c.bw = 1;
    if (c.bh < 1) c.bh = 1;
    Scaler sc;
    c.sc = &sc;
    c.band = (uint16_t *)malloc((size_t)c.bw * 16 * 2);
    if (!c.band || !sc.init(c.bw, c.bh, r.w, r.h, &sink)) setErr(r, "Not enough memory for this picture");
    else {
      j->setPixelType(RGB565_LITTLE_ENDIAN);
      j->setUserPointer(&c);
      ok = j->decode(0, 0, opt) != 0;
      sc.finish();
      if (!ok) snprintf(r.err, sizeof(r.err), "This JPEG is damaged or cut short");
    }
    free(c.band);
    j->close();
  }
  j->~JPEGDEC();
  free(mem);
  return ok;
}

// ---- PNG --------------------------------------------------------------------------------------------
struct PCtx {
  PNG *png;
  Scaler *sc;
  uint16_t *line;
  uint32_t bg;   // 0xBBGGRR, as PNGdec wants it
};
static int pDraw(PNGDRAW *d) {
  PCtx *c = (PCtx *)d->pUser;
  if (!c->sc->wants(d->y)) return 1;   // this row is not shown at the current size
  c->png->getLineAsRGB565(d, c->line, PNG_RGB565_LITTLE_ENDIAN, c->bg);
  c->sc->push(d->y, 1, c->line, d->iWidth);
  return 1;
}

static bool decodePng(const char *path, Result &r, uint32_t background, const BandSink &sink) {
  void *mem = malloc(sizeof(PNG));
  if (!mem) {
    setErr(r, "Not enough memory for the PNG decoder");
    return false;
  }
  PNG *p = new (mem) PNG();
  bool ok = false;
  if (p->open(path, cbOpen, cbClose, pRead, pSeek, pDraw) != PNG_SUCCESS) setErr(r, "Cannot read this PNG");
  else if (p->getWidth() > 1024) {
    setErr(r, "PNG wider than 1024 px");
    p->close();
  } else {
    PCtx c;
    Scaler sc;
    c.png = p;
    c.sc = &sc;
    c.bg = ((background & 0xFF) << 16) | (background & 0xFF00) | ((background >> 16) & 0xFF);
    c.line = (uint16_t *)malloc((size_t)p->getWidth() * 2);
    if (!c.line || !sc.init(r.srcW, r.srcH, r.w, r.h, &sink)) setErr(r, "Not enough memory for this picture");
    else {
      int rc = p->decode(&c, 0);
      sc.finish();
      ok = rc == PNG_SUCCESS;
      if (!ok) snprintf(r.err, sizeof(r.err), rc == PNG_UNSUPPORTED_FEATURE ? "Interlaced PNGs are not supported" : "This PNG is damaged (error %d)", rc);
    }
    free(c.line);
    p->close();
  }
  p->~PNG();
  free(mem);
  return ok;
}

// ---- BMP --------------------------------------------------------------------------------------------
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
struct Mask {
  uint32_t m = 0;
  int shift = 0, bits = 0;
  void set(uint32_t v) {
    m = v;
    shift = bits = 0;
    if (!v) return;
    while (!(v & 1)) v >>= 1, shift++;
    while (v & 1) v >>= 1, bits++;
  }
  uint8_t get(uint32_t px) const {
    if (!bits) return 0;
    uint32_t v = (px & m) >> shift;
    return bits >= 8 ? (uint8_t)(v >> (bits - 8)) : (uint8_t)((v * 255) / ((1u << bits) - 1));
  }
};

static bool decodeBmp(FILE *f, Result &r, const BandSink &sink) {
  uint8_t h[70];
  memset(h, 0, sizeof(h));
  if (fread(h, 1, sizeof(h), f) < 54) {
    setErr(r, "Damaged BMP header");
    return false;
  }
  uint32_t dataOff = le32(h + 10), dib = le32(h + 14);
  int32_t w = (int32_t)le32(h + 18), hh = (int32_t)le32(h + 22);
  int bpp = le16(h + 28);
  uint32_t comp = le32(h + 30), colors = le32(h + 46);
  bool topDown = hh < 0;
  if (hh < 0) hh = -hh;
  if (comp != 0 && comp != 3) {
    setErr(r, "Compressed BMPs are not supported");
    return false;
  }
  if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) {
    setErr(r, "Unsupported BMP colour depth");
    return false;
  }
  r.srcW = w;
  r.srcH = hh;
  // colour masks (16 and 32 bit)
  Mask mr, mg, mb;
  if (comp == 3) {
    mr.set(le32(h + 54));
    mg.set(le32(h + 58));
    mb.set(le32(h + 62));
  } else if (bpp == 16) {
    mr.set(0x7C00), mg.set(0x03E0), mb.set(0x001F);
  } else {
    mr.set(0xFF0000), mg.set(0x00FF00), mb.set(0x0000FF);
  }
  // palette
  uint16_t pal[256];
  memset(pal, 0, sizeof(pal));
  if (bpp <= 8) {
    int n = colors && colors <= 256 ? colors : 1 << bpp;
    fseek(f, 14 + dib + (comp == 3 && dib == 40 ? 12 : 0), SEEK_SET);
    uint8_t e[4];
    for (int i = 0; i < n && fread(e, 1, 4, f) == 4; i++) pal[i] = rgb565(e[2], e[1], e[0]);
  }
  size_t rowBytes = (((size_t)w * bpp + 31) / 32) * 4;
  uint8_t *row = (uint8_t *)malloc(rowBytes);
  uint16_t *line = (uint16_t *)malloc((size_t)w * 2);
  Scaler sc;
  bool ok = row && line && sc.init(w, hh, r.w, r.h, &sink);
  if (!ok) setErr(r, "Not enough memory for this picture");
  for (int sy = 0; ok && sy < hh; sy++) {
    if (!sc.wants(sy)) continue;   // rows that are not shown are never read
    long fileRow = topDown ? sy : hh - 1 - sy;
    fseek(f, dataOff + fileRow * (long)rowBytes, SEEK_SET);
    if (fread(row, 1, rowBytes, f) != rowBytes) {
      setErr(r, "The BMP file is cut short");
      ok = false;
      break;
    }
    for (int x = 0; x < w; x++) {
      uint16_t c;
      switch (bpp) {
        case 1: c = pal[(row[x >> 3] >> (7 - (x & 7))) & 1]; break;
        case 4: c = pal[(row[x >> 1] >> ((x & 1) ? 0 : 4)) & 15]; break;
        case 8: c = pal[row[x]]; break;
        case 24: c = rgb565(row[x * 3 + 2], row[x * 3 + 1], row[x * 3]); break;
        case 16: {
          uint32_t v = le16(row + x * 2);
          c = rgb565(mr.get(v), mg.get(v), mb.get(v));
          break;
        }
        default: {
          uint32_t v = le32(row + x * 4);
          c = rgb565(mr.get(v), mg.get(v), mb.get(v));
        }
      }
      line[x] = c;
    }
    sc.push(sy, 1, line, w);
  }
  if (ok) sc.finish();
  free(row);
  free(line);
  return ok;
}

// ---- entry point --------------------------------------------------------------------------------
bool decode(const char *path, int maxW, int maxH, int maxUp, uint32_t background, const BandSink &sink, Result &r) {
  r = Result();
  if (maxW < 1 || maxH < 1) {
    setErr(r, "No room to show the picture");
    return false;
  }
  FILE *f = fopen(path, "rb");
  if (!f) {
    setErr(r, "Cannot open the file");
    return false;
  }
  Kind k = sniff(f);
  r.type = k == K_JPEG ? "JPEG" : k == K_PNG ? "PNG" : k == K_BMP ? "BMP" : "";
  if (k == K_NONE || !readSize(f, k, r.srcW, r.srcH)) {
    setErr(r, k == K_NONE ? "Not a JPEG, PNG or BMP picture" : "Damaged picture header");
    fclose(f);
    return false;
  }
  fit(r, maxW, maxH, maxUp);
  bool ok;
  if (k == K_BMP) {
    ok = decodeBmp(f, r, sink);
    fclose(f);
  } else {
    fclose(f);   // the decoders open the file themselves
    ok = k == K_JPEG ? decodeJpeg(path, r, sink) : decodePng(path, r, background, sink);
  }
  return ok;
}

}  // namespace img
