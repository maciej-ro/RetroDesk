// RetroDesk – Web: a light text-mode web browser.
// Downloads a page (HTTP or HTTPS) in the background, turns the HTML into text with headings,
// lists and links, and word-wraps it. Click a link to follow it. The address bar accepts an
// address or search words (DuckDuckGo Lite). "Lite" re-opens heavy pages through FrogFind,
// which simplifies them for old computers. No images, scripts or styles – on purpose.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/net.h"
#include "../../core/gfx/screen.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using theme::cur;

static const char *HOME_HTML =
    "<title>Start</title><h1>RetroDesk Web</h1>"
    "<p>A light, text-only browser. Click the address bar to type an address or search words.</p>"
    "<h2>Search and news</h2><ul>"
    "<li><a href=\"https://lite.duckduckgo.com/lite/\">DuckDuckGo Lite</a> - search</li>"
    "<li><a href=\"https://text.npr.org/\">NPR Text</a> - news in English</li>"
    "<li><a href=\"https://lite.cnn.com/\">CNN Lite</a></li>"
    "<li><a href=\"https://news.ycombinator.com/\">Hacker News</a></li>"
    "<li><a href=\"https://pl.m.wikipedia.org/wiki/ESP32\">Wikipedia: ESP32</a></li>"
    "</ul><h2>Tips</h2><ul><li>Middle mouse button or Back returns to the previous page.</li>"
    "<li>Lite opens the current page through FrogFind, a service that simplifies modern pages.</li>"
    "<li>Long pages are cut after a few dozen kilobytes.</li></ul>";

class BrowserApp : public App {
  // ---- document: plain text + styled spans ------------------------------------------------
  enum Style : uint8_t { NORMAL = 0, BOLD = 1, H1 = 2, LINK = 4, DIM = 8 };
  struct Span {
    uint32_t start, len;
    uint8_t style;
    int16_t link;
  };
  struct Piece {   // one word-wrapped piece on a line
    uint32_t off;
    uint16_t len;
    int16_t x;
    uint8_t style;
    int16_t link;
  };
  std::string doc, title;
  std::vector<Span> spans;
  std::vector<std::string> links;
  std::vector<Piece> pieces;
  std::vector<uint32_t> lineFirst;   // index of the first piece of every line
  std::vector<uint8_t> lineH;
  // ---- navigation --------------------------------------------------------------------------
  std::string url, status = "Home";
  std::vector<std::string> history;
  bool loading = false, pushedLast = false;
  int scrollPx = 0, down = -1, hoverLink = -1, pressLink = -1;
  int touchY = -1, touchScroll = 0;
  enum { B_BACK, B_HOME, B_LITE, B_RELOAD, B_COUNT };

  Rect btn(int i) const {
    if (i == B_RELOAD) return Rect(clientW() - 44, 4, 40, 32);
    return Rect(4 + i * 54, 4, 50, 32);
  }
  Rect addr() const { return Rect(4 + 3 * 54, 4, clientW() - 4 - 3 * 54 - 48, 32); }
  Rect view() const { return Rect(4, 40, clientW() - 8, clientH() - 40 - 26); }
  Rect statusR() const { return Rect(0, clientH() - 24, clientW(), 24); }
  int contentH() const {
    int h = 0;
    for (uint8_t v : lineH) h += v;
    return h;
  }
  int maxScroll() const {
    int m = contentH() - view().h + 16;
    return m > 0 ? m : 0;
  }
  const Font &fontOf(uint8_t st) const { return (st & H1) ? font_big : (st & BOLD) ? font_ui_b : font_ui; }

  // ---- HTML to text --------------------------------------------------------------------------
  static void appendUtf8(std::string &o, uint32_t cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); }
    else { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
  }
  static std::string decodeEntities(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] != '&') { o += s[i]; continue; }
      size_t e = s.find(';', i);
      if (e == std::string::npos || e - i > 10) { o += '&'; continue; }
      std::string n = s.substr(i + 1, e - i - 1);
      uint32_t cp = 0;
      if (!n.empty() && n[0] == '#') cp = (n.size() > 1 && (n[1] == 'x' || n[1] == 'X')) ? strtoul(n.c_str() + 2, nullptr, 16) : strtoul(n.c_str() + 1, nullptr, 10);
      else {
        static const struct { const char *n; uint32_t c; } E[] = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
            {"copy", 0xA9}, {"reg", 0xAE}, {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"laquo", 0xAB}, {"raquo", 0xBB},
            {"rsquo", '\''}, {"lsquo", '\''}, {"ldquo", '"'}, {"rdquo", '"'}, {"bdquo", 0x201E}, {"deg", 0xB0}, {"middot", 0xB7}, {"times", 0xD7}, {"euro", 0x20AC}};
        for (auto &x : E)
          if (n == x.n) cp = x.c;
      }
      if (!cp) { o += '&'; continue; }
      appendUtf8(o, cp);
      i = e;
    }
    return o;
  }
  static std::string attr(const std::string &tag, const char *name) {
    std::string low = tag;
    for (char &c : low) c = tolower(c);
    size_t p = 0;
    std::string key = std::string(name) + "=";
    while ((p = low.find(key, p)) != std::string::npos) {
      if (p > 0 && !isspace((unsigned char)low[p - 1])) { p++; continue; }
      p += key.size();
      char q = tag[p];
      if (q == '"' || q == '\'') {
        size_t e = tag.find(q, p + 1);
        return tag.substr(p + 1, e == std::string::npos ? std::string::npos : e - p - 1);
      }
      size_t e = p;
      while (e < tag.size() && !isspace((unsigned char)tag[e]) && tag[e] != '>') e++;
      return tag.substr(p, e - p);
    }
    return "";
  }
  static std::string urlDecode(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
      if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
        o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
        i += 2;
      } else
        o += s[i] == '+' ? ' ' : s[i];
    }
    return o;
  }
  static std::string urlEncode(const std::string &s) {
    std::string o;
    char b[4];
    for (unsigned char c : s) {
      if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += c;
      else if (c == ' ') o += '+';
      else {
        snprintf(b, sizeof(b), "%%%02X", c);
        o += b;
      }
    }
    return o;
  }
  std::string resolve(const std::string &href) const {
    std::string h = href;
    size_t hash = h.find('#');
    if (hash != std::string::npos) h = h.substr(0, hash);
    if (h.empty()) return "";
    if (h.compare(0, 11, "javascript:") == 0 || h.compare(0, 7, "mailto:") == 0) return "";
    size_t se = url.find("://");
    std::string scheme = se == std::string::npos ? "https" : url.substr(0, se);
    std::string full;
    if (h.find("://") != std::string::npos) full = h;
    else if (h.compare(0, 2, "//") == 0) full = scheme + ":" + h;
    else {
      size_t hostEnd = url.find('/', se == std::string::npos ? 0 : se + 3);
      std::string origin = hostEnd == std::string::npos ? url : url.substr(0, hostEnd);
      if (h[0] == '/') full = origin + h;
      else if (h[0] == '?') {
        size_t q = url.find('?');
        full = (q == std::string::npos ? url : url.substr(0, q)) + h;
      } else {
        std::string basePath = url.substr(0, url.find('?'));
        size_t ls = basePath.rfind('/');
        full = (ls != std::string::npos && ls > se + 2 ? basePath.substr(0, ls + 1) : origin + "/") + h;
      }
    }
    // DuckDuckGo result links: jump straight to the target
    size_t u = full.find("duckduckgo.com/l/?uddg=");
    if (u != std::string::npos) {
      std::string t = full.substr(u + 23);
      size_t amp = t.find('&');
      return urlDecode(t.substr(0, amp));
    }
    return full;
  }

  void parse(const std::string &html, bool plainText) {
    doc.clear();
    spans.clear();
    links.clear();
    title.clear();
    uint8_t style = NORMAL;
    int link = -1, skip = 0, pre = 0;
    bool space = true;   // last character was whitespace
    std::string text;
    auto flush = [&]() {
      if (text.empty()) return;
      std::string t = decodeEntities(text);
      text.clear();
      Span s{(uint32_t)doc.size(), (uint32_t)t.size(), style, (int16_t)link};
      doc += t;
      spans.push_back(s);
    };
    auto newline = [&](int n) {
      flush();
      int have = 0;
      for (int i = (int)doc.size() - 1; i >= 0 && doc[i] == '\n'; i--) have++;
      if (doc.empty()) return;
      while (have < n) {
        doc += '\n';
        spans.push_back(Span{(uint32_t)doc.size() - 1, 1, NORMAL, -1});
        have++;
      }
      space = true;
    };
    if (plainText) {
      doc = html;
      spans.push_back(Span{0, (uint32_t)doc.size(), NORMAL, -1});
      return;
    }
    size_t i = 0, n = html.size();
    while (i < n) {
      char c = html[i];
      if (c == '<') {
        if (html.compare(i, 4, "<!--") == 0) {
          size_t e = html.find("-->", i);
          i = e == std::string::npos ? n : e + 3;
          continue;
        }
        size_t e = html.find('>', i);
        if (e == std::string::npos) break;
        std::string tag = html.substr(i + 1, e - i - 1);
        i = e + 1;
        bool close = !tag.empty() && tag[0] == '/';
        std::string name;
        for (size_t k = close ? 1 : 0; k < tag.size() && (isalnum((unsigned char)tag[k])); k++) name += tolower(tag[k]);
        if (name == "script" || name == "style" || name == "noscript" || name == "svg") {
          if (!close) {   // skip to the matching end tag
            std::string endTag = "</" + name;
            size_t p = i;
            while ((p = html.find('<', p)) != std::string::npos) {
              std::string low = html.substr(p, endTag.size());
              for (char &ch : low) ch = tolower(ch);
              if (low == endTag) break;
              p++;
            }
            size_t ee = p == std::string::npos ? n : html.find('>', p);
            i = ee == std::string::npos ? n : ee + 1;
          }
          continue;
        }
        if (name == "title" && !close) {
          size_t p = html.find('<', i);
          title = decodeEntities(html.substr(i, p == std::string::npos ? 0 : p - i));
          size_t ee = p == std::string::npos ? n : html.find('>', p);
          i = ee == std::string::npos ? n : ee + 1;
          continue;
        }
        if (skip) continue;
        if (name == "br") newline(1);
        else if (name == "p" || name == "div" || name == "table" || name == "ul" || name == "ol" || name == "section" || name == "article" || name == "header" || name == "footer" || name == "nav" || name == "form" || name == "blockquote")
          newline(close && (name == "p") ? 2 : 1);
        else if (name == "tr" || name == "dt" || name == "dd") newline(1);
        else if (name == "td" || name == "th") {
          if (!close && !space) { text += "  "; space = true; }
        } else if (name == "li") {
          if (!close) {
            newline(1);
            text += "• ";
          }
        } else if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
          newline(close ? 1 : 2);
          flush();
          style = close ? (link >= 0 ? LINK : NORMAL) : (name[1] <= '2' ? H1 : BOLD) | (link >= 0 ? LINK : 0);
        } else if (name == "b" || name == "strong") {
          flush();
          style = close ? (style & ~BOLD) : (style | BOLD);
        } else if (name == "a") {
          flush();
          if (!close) {
            std::string href = resolve(decodeEntities(attr(tag, "href")));
            if (!href.empty()) {
              link = links.size();
              links.push_back(href);
              style |= LINK;
            }
          } else {
            link = -1;
            style &= ~LINK;
          }
        } else if (name == "img" && !close) {
          std::string alt = attr(tag, "alt");
          if (!alt.empty() && alt.size() < 60) {
            flush();
            uint8_t s = style;
            style |= DIM;
            text = "[" + alt + "] ";
            flush();
            style = s;
          }
        } else if (name == "pre") {
          newline(1);
          pre = close ? 0 : 1;
        } else if (name == "hr")
          newline(2);
        continue;
      }
      if (skip) { i++; continue; }
      if (isspace((unsigned char)c) && !pre) {
        if (!space) text += ' ';
        space = true;
      } else if (c == '\n' && pre) {
        newline(1);
      } else {
        text += c;
        space = false;
      }
      i++;
    }
    flush();
  }

  // ---- word wrapping ------------------------------------------------------------------------
  void layout() {
    pieces.clear();
    lineFirst.clear();
    lineH.clear();
    int maxW = view().w - 28;
    int x = 0;
    uint8_t curH = font_ui.lineH + 4;
    lineFirst.push_back(0);
    auto endLine = [&]() {
      lineH.push_back(curH);
      lineFirst.push_back(pieces.size());
      x = 0;
      curH = font_ui.lineH + 4;
    };
    for (const Span &s : spans) {
      const Font &f = fontOf(s.style);
      uint8_t h = f.lineH + 4;
      uint32_t p = s.start, end = s.start + s.len;
      while (p < end) {
        if (doc[p] == '\n') {
          if (h > curH) curH = h;
          endLine();
          p++;
          continue;
        }
        // take one word (including the following space)
        uint32_t q = p;
        while (q < end && doc[q] != ' ' && doc[q] != '\n') q++;
        if (q < end && doc[q] == ' ') q++;
        std::string word = doc.substr(p, q - p);
        int w = Canvas::textWidth(word.c_str(), f);
        if (x > 0 && x + w > maxW) endLine();
        if (x == 0 && word == " ") { p = q; continue; }
        if (w > maxW) {   // very long word: cut it
          uint32_t cut = p;
          int cw = 0;
          while (cut < q) {
            const char *cp = doc.c_str() + cut;
            uint32_t ch = utf8_next(cp);
            const Glyph *g = font_find(f, ch);
            int adv = g ? g->adv : 8;
            if (cw + adv > maxW && cut > p) break;
            cw += adv;
            cut = cp - doc.c_str();
          }
          q = cut;
          w = cw;
        }
        if (h > curH) curH = h;
        if (!pieces.empty() && lineFirst.back() < pieces.size()) {
          Piece &last = pieces.back();   // merge with the previous piece of the same style
          if (last.style == s.style && last.link == s.link && last.off + last.len == p && last.len + (q - p) < 60000) {
            last.len += q - p;
            x += w;
            p = q;
            continue;
          }
        }
        pieces.push_back(Piece{p, (uint16_t)(q - p), (int16_t)x, s.style, s.link});
        x += w;
        p = q;
      }
    }
    endLine();
  }

  // ---- navigation -----------------------------------------------------------------------------
  void showHome() {
    url = "about:home";
    parse(HOME_HTML, false);
    title = "Start";
    status = "Home";
    scrollPx = 0;
    layout();
    setTitle("Web");
    invalidate();
  }
  void go(const std::string &u, bool push = true) {
    if (u.empty()) return;
    if (u == "about:home") {
      if (push && url != u) history.push_back(url);
      showHome();
      return;
    }
    size_t cap = screen::hasFrameBuffer() ? 160 * 1024 : 32 * 1024;   // boards without PSRAM: smaller pages
    if (u.compare(0, 7, "file://") == 0) {   // a page from the SD card: no Wi-Fi needed
      FILE *f = fopen(u.c_str() + 7, "rb");
      if (!f) {
        status = "Cannot open the file";
        invalidate(statusR());
        return;
      }
      std::string body;
      body.resize(cap);
      size_t n = fread(&body[0], 1, cap, f);
      bool cut = n == cap && fgetc(f) != EOF;
      fclose(f);
      body.resize(n);
      if (push && !url.empty()) history.push_back(url);
      url = u;
      show(body, false, cut);
      return;
    }
    if (net::state() != net::CONNECTED) {
      status = "No Wi-Fi – connect in Start > System > Wi-Fi";
      invalidate(statusR());
      return;
    }
    if (!net::fetchStart(u.c_str(), cap)) {
      status = net::fetchBusy() ? "Busy – wait for the current page" : "Not enough free memory for a page";
      invalidate(statusR());
      return;
    }
    pushedLast = push && !url.empty();
    if (pushedLast) history.push_back(url);
    if (history.size() > 20) history.erase(history.begin());
    url = u;
    loading = true;
    status = "Loading…";
    screen::setCursor(CURSOR_BUSY);
    invalidate(Rect(0, 0, clientW(), 40));
    invalidate(statusR());
  }
  void typed(const char *t) {
    std::string s = t;
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    if (s.empty()) return;
    bool looksUrl = s.find(' ') == std::string::npos && (s.find('.') != std::string::npos || s.find("://") != std::string::npos);
    if (!looksUrl) go("https://lite.duckduckgo.com/lite/?q=" + urlEncode(s));
    else go(s.find("://") == std::string::npos ? "https://" + s : s);
  }

 public:
  void onOpen() override { showHome(); }
  bool onBack() override {
    if (history.empty()) return false;
    std::string prev = history.back();
    history.pop_back();
    go(prev, false);
    return true;
  }
  uint16_t tickInterval() override { return 100; }
  void onTick(uint32_t) override {
    if (!loading || !net::fetchDone()) return;
    loading = false;
    screen::setCursor(CURSOR_ARROW);
    net::FetchResult &r = net::fetchResult();
    if (r.status <= 0 || r.status >= 400) {
      char b[80];
      snprintf(b, sizeof(b), r.status <= 0 ? "Could not connect (%d)" : "Server error %d", r.status);
      status = b;
      if (!history.empty() && pushedLast) {   // stay on the page that is still shown
        url = history.back();
        history.pop_back();
      }
      invalidate();
      return;
    }
    url = r.url;
    bool plain = r.contentType.find("text/plain") != std::string::npos;
    bool html = plain || r.contentType.empty() || r.contentType.find("html") != std::string::npos || r.contentType.find("xml") != std::string::npos;
    if (!html) {
      status = "Not a web page: " + r.contentType;
      invalidate();
      return;
    }
    show(r.body, plain, r.truncated);
    std::string().swap(r.body);   // free the download
  }

  void show(const std::string &body, bool plain, bool cut) {
    // drop the old page first so two copies never sit in memory together
    std::string().swap(doc);
    std::vector<Span>().swap(spans);
    std::vector<Piece>().swap(pieces);
    parse(body, plain);
    layout();
    scrollPx = 0;
    char b[96];
    snprintf(b, sizeof(b), "Done – %u KB%s, %u links", (unsigned)(doc.size() / 1024 + 1), cut ? " (cut)" : "", (unsigned)links.size());
    status = b;
    setTitle(title.empty() ? "Web" : title.substr(0, 38).c_str());
    invalidate();
  }

  void openUrl(const char *u) { go(u); }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const char *L[B_COUNT] = {"Back", "Home", "Lite", "↻"};
    for (int i = 0; i < B_COUNT; i++) {
      const char *lbl = i == B_RELOAD ? "Go" : L[i];
      ui::button(c, btn(i), lbl, down == i, i != B_BACK || !history.empty());
    }
    Rect a = addr();
    ui::field(c, a);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + a.x + 3, c.originY() + a.y, a.w - 6, a.h)));
    c.textAligned(Rect(a.x + 8, a.y, 2000, a.h), url == "about:home" ? "Type an address or search…" : url.c_str(), font_ui, url == "about:home" ? cur.textDim : cur.text, ALIGN_LEFT);
    c.setClip(old);
    // Page
    Rect v = view();
    c.fillRect(v, 0xFFFF);
    if (!cur.flat) ui::bevel(c, v, false);
    c.setClip(old.intersect(Rect(c.originX() + v.x + 3, c.originY() + v.y + 3, v.w - 6, v.h - 6)));
    int y = v.y + 8 - scrollPx;
    for (size_t l = 0; l + 1 < lineFirst.size() && l < lineH.size(); l++) {
      int h = lineH[l];
      if (y + h >= v.y && y <= v.bottom()) {
        for (uint32_t k = lineFirst[l]; k < lineFirst[l + 1]; k++) {
          const Piece &p = pieces[k];
          std::string t = doc.substr(p.off, p.len);
          const Font &f = fontOf(p.style);
          uint16_t col = (p.style & LINK) ? (p.link == pressLink ? hex565(0xC02020) : hex565(0x1A47C8)) : (p.style & DIM) ? hex565(0x808080) : 0x0000;
          int w = c.text(v.x + 12 + p.x, y + (h - f.lineH) / 2, t.c_str(), f, col);
          if (p.style & LINK) c.hline(v.x + 12 + p.x, y + (h + f.lineH) / 2 - 2, w - (t.back() == ' ' ? 5 : 0), col);
        }
      }
      y += h;
    }
    c.setClip(old);
    // Scroll indicator
    if (maxScroll() > 0) {
      int th = v.h * v.h / (contentH() + 16);
      if (th < 20) th = 20;
      int ty = v.y + (v.h - th) * scrollPx / maxScroll();
      c.fillRoundRect(v.right() - 8, ty, 5, th, 2, hex565(0xA0A0A0));
    }
    Rect st = statusR();
    c.textAligned(Rect(st.x + 10, st.y, st.w - 20, st.h), status.c_str(), font_ui, cur.text, ALIGN_LEFT);
  }

  int linkAt(int x, int y) const {
    Rect v = view();
    int ly = v.y + 8 - scrollPx;
    for (size_t l = 0; l + 1 < lineFirst.size() && l < lineH.size(); l++) {
      int h = lineH[l];
      if (y >= ly && y < ly + h)
        for (uint32_t k = lineFirst[l]; k < lineFirst[l + 1]; k++) {
          const Piece &p = pieces[k];
          if (p.link < 0) continue;
          std::string t = doc.substr(p.off, p.len);
          int w = Canvas::textWidth(t.c_str(), fontOf(p.style));
          if (x >= v.x + 12 + p.x && x < v.x + 12 + p.x + w) return p.link;
        }
      ly += h;
    }
    return -1;
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate(Rect(0, 0, clientW(), 40));
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int d = down;
        down = -1;
        invalidate(Rect(0, 0, clientW(), 40));
        if (hit != d) return;
        if (d == B_BACK) onBack();
        else if (d == B_HOME) go("about:home");
        else if (d == B_LITE && url.compare(0, 4, "http") == 0 && url.find("frogfind.com") == std::string::npos) go("http://frogfind.com/read.php?a=" + urlEncode(url));
        else if (d == B_RELOAD) go(url, false);
      }
      return;
    }
    if (e.type == EV_DOWN && e.button == BTN_LEFT && addr().contains(x, y)) {
      int wid = win->id;
      dialogs::prompt("Open", "Address or search words:", url == "about:home" ? "" : url.c_str(), [wid](const char *t) {
        if (Window *w = wm::findWindow(wid)) ((BrowserApp *)w->app)->typed(t);
      });
      return;
    }
    Rect v = view();
    if (e.type == EV_WHEEL) {
      scrollPx -= e.wheel * 72;
      scrollPx = scrollPx < 0 ? 0 : scrollPx > maxScroll() ? maxScroll() : scrollPx;
      invalidate(v);
    } else if (e.type == EV_DOWN && v.contains(x, y)) {
      pressLink = linkAt(x, y);
      if (pressLink >= 0) invalidate(v);
      if (e.touch) {
        touchY = y;
        touchScroll = scrollPx;
      }
    } else if (e.type == EV_MOVE && touchY >= 0 && abs(y - touchY) > 8) {
      pressLink = -1;   // a drag scrolls instead of opening the link
      int ns = touchScroll + (touchY - y);
      scrollPx = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
      invalidate(v);
    } else if (e.type == EV_MOVE && !e.touch) {
      int l = v.contains(x, y) ? linkAt(x, y) : -1;
      if (l != hoverLink) {
        hoverLink = l;
        screen::setCursor(l >= 0 ? CURSOR_HAND : (loading ? CURSOR_BUSY : CURSOR_ARROW));
        status = l >= 0 ? links[l] : status.compare(0, 4, "http") == 0 ? "" : status;
        invalidate(statusR());
      }
    } else if (e.type == EV_UP) {
      touchY = -1;
      int l = pressLink;
      pressLink = -1;
      if (l >= 0 && linkAt(x, y) == l) {
        screen::setCursor(CURSOR_ARROW);
        hoverLink = -1;
        go(links[l]);
      }
      invalidate(v);
    }
  }
  void onFocus(bool f) override {
    if (!f && hoverLink >= 0) {
      hoverLink = -1;
      screen::setCursor(CURSOR_ARROW);
    }
  }
};

App *create_browser() { return new BrowserApp(); }

// Open Web (or bring it to the front) and show an address, e.g. "file:///sd/page.html".
void browser_open(const char *u) {
  Window *w = wm::openById("browser");
  if (w && w->app) ((BrowserApp *)w->app)->openUrl(u);
}
