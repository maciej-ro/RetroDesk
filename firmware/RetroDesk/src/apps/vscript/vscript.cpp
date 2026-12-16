// RetroDesk – VScript interpreter (tokenises each line once, then walks the lines)
#include "vscript.h"
#include "../../core/audio/sound.h"
#include "../../core/gfx/canvas.h"
#include "../../core/system/platform.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <iterator>

namespace vs {

static const long MAX_STEPS = 300000;   // protects the desktop from endless loops

std::string Val::str() const {
  if (isStr) return s;
  char b[32];
  if (n == (long long)n && fabs(n) < 1e15) snprintf(b, sizeof(b), "%lld", (long long)n);
  else snprintf(b, sizeof(b), "%.6g", n);
  return b;
}

static bool tokenize(const std::string &src, std::vector<Tok> &out, std::string &err) {
  size_t i = 0;
  while (i < src.size()) {
    char c = src[i];
    if (c == '#') break;
    if (isspace((unsigned char)c)) { i++; continue; }
    Tok t;
    if (isdigit((unsigned char)c) || (c == '.' && i + 1 < src.size() && isdigit((unsigned char)src[i + 1]))) {
      char *end;
      t.k = Tok::NUM;
      t.n = strtod(src.c_str() + i, &end);
      i = end - src.c_str();
    } else if (c == '"') {
      t.k = Tok::STR;
      i++;
      while (i < src.size() && src[i] != '"') {
        if (src[i] == '\\' && i + 1 < src.size()) {
          i++;
          t.s += src[i] == 'n' ? '\n' : src[i];
        } else
          t.s += src[i];
        i++;
      }
      if (i >= src.size()) { err = "missing closing quote"; return false; }
      i++;
    } else if (isalpha((unsigned char)c) || c == '_') {
      t.k = Tok::ID;
      while (i < src.size() && (isalnum((unsigned char)src[i]) || src[i] == '_')) t.s += tolower(src[i++]);
    } else {
      t.k = Tok::OP;
      static const char *two[] = {"==", "!=", "<=", ">=", "<>"};
      bool done = false;
      for (const char *o : two)
        if (src.compare(i, 2, o) == 0) {
          t.s = o;
          i += 2;
          done = true;
          break;
        }
      if (!done) {
        if (!strchr("+-*/%()=<>,", c)) { err = std::string("unexpected character '") + c + "'"; return false; }
        t.s = c;
        i++;
      }
    }
    out.push_back(t);
  }
  return true;
}

bool Script::fail(int line, const std::string &msg) {
  if (!failed) {
    char b[24];
    snprintf(b, sizeof(b), "line %d: ", line);
    error = b + msg;
  }
  failed = true;
  return false;
}

bool Script::load(const std::string &src) {
  lines.clear();
  funcs.clear();
  globals.clear();
  error.clear();
  failed = false;
  size_t start = 0;
  int no = 0;
  while (start <= src.size()) {
    size_t e = src.find('\n', start);
    if (e == std::string::npos) e = src.size();
    no++;
    Line l;
    l.no = no;
    std::string err;
    if (!tokenize(src.substr(start, e - start), l.t, err)) return fail(no, err);
    if (!l.t.empty()) lines.push_back(l);
    start = e + 1;
  }
  // Match blocks: if/elif/else/end, while/end, for/end, func/end
  std::vector<int> stack;
  std::vector<int> branch;   // last if/elif/else line of the open if
  for (int i = 0; i < (int)lines.size(); i++) {
    const std::string &w = lines[i].t[0].k == Tok::ID ? lines[i].t[0].s : "";
    if (w == "if" || w == "while" || w == "for" || w == "func") {
      stack.push_back(i);
      branch.push_back(i);
    } else if (w == "elif" || w == "else") {
      if (stack.empty() || lines[stack.back()].t[0].s != "if") return fail(lines[i].no, w + " without if");
      lines[branch.back()].jump = i;
      branch.back() = i;
    } else if (w == "end") {
      if (stack.empty()) return fail(lines[i].no, "end without a block");
      int s = stack.back();
      stack.pop_back();
      lines[branch.back()].jump = i;
      branch.pop_back();
      lines[s].jump = lines[s].t[0].s == "if" ? lines[s].jump : i;
      if (lines[s].t[0].s == "func") {
        const std::vector<Tok> &t = lines[s].t;
        if (t.size() < 2 || t[1].k != Tok::ID) return fail(lines[s].no, "func needs a name");
        Func f;
        f.start = s + 1;
        f.end = i;
        for (size_t k = 2; k < t.size(); k++)
          if (t[k].k == Tok::ID) f.params.push_back(t[k].s);
        funcs[t[1].s] = f;
      }
    }
  }
  if (!stack.empty()) return fail(lines[stack.back()].no, "missing end");
  return true;
}

Val &Script::var(const std::string &name, bool create) {
  if (!frames.empty()) {
    auto it = frames.back().find(name);
    if (it != frames.back().end()) return it->second;
  }
  return globals[name];
}

bool Script::isOp(const char *op) const { return pos < tk->size() && (*tk)[pos].k == Tok::OP && (*tk)[pos].s == op; }

Val Script::expr() { return orExpr(); }
Val Script::orExpr() {
  Val v = andExpr();
  while (pos < tk->size() && (*tk)[pos].k == Tok::ID && (*tk)[pos].s == "or") {
    pos++;
    Val r = andExpr();
    v = Val(v.truthy() || r.truthy() ? 1.0 : 0.0);
  }
  return v;
}
Val Script::andExpr() {
  Val v = cmpExpr();
  while (pos < tk->size() && (*tk)[pos].k == Tok::ID && (*tk)[pos].s == "and") {
    pos++;
    Val r = cmpExpr();
    v = Val(v.truthy() && r.truthy() ? 1.0 : 0.0);
  }
  return v;
}
Val Script::cmpExpr() {
  Val a = addExpr();
  static const char *ops[] = {"==", "!=", "<>", "<=", ">=", "<", ">", "="};
  for (const char *o : ops)
    if (isOp(o)) {
      pos++;
      Val b = addExpr();
      int c;
      if (a.isStr || b.isStr) c = a.str().compare(b.str());
      else c = a.n < b.n ? -1 : a.n > b.n ? 1 : 0;
      bool r = !strcmp(o, "==") || !strcmp(o, "=") ? c == 0 : !strcmp(o, "!=") || !strcmp(o, "<>") ? c != 0 : !strcmp(o, "<=") ? c <= 0 : !strcmp(o, ">=") ? c >= 0 : !strcmp(o, "<") ? c < 0 : c > 0;
      return Val(r ? 1.0 : 0.0);
    }
  return a;
}
Val Script::addExpr() {
  Val v = mulExpr();
  while (isOp("+") || isOp("-")) {
    bool plus = isOp("+");
    pos++;
    Val r = mulExpr();
    if (plus && (v.isStr || r.isStr)) v = Val(v.str() + r.str());
    else v = Val(plus ? v.n + r.n : v.n - r.n);
  }
  return v;
}
Val Script::mulExpr() {
  Val v = unary();
  while (isOp("*") || isOp("/") || isOp("%")) {
    std::string o = (*tk)[pos].s;
    pos++;
    Val r = unary();
    if (o == "*") v = Val(v.n * r.n);
    else if (r.n == 0) {
      fail(curLine, "division by zero");
      return Val(0.0);
    } else if (o == "/") v = Val(v.n / r.n);
    else v = Val(fmod(v.n, r.n));
  }
  return v;
}
Val Script::unary() {
  if (isOp("-")) {
    pos++;
    return Val(-unary().n);
  }
  if (pos < tk->size() && (*tk)[pos].k == Tok::ID && (*tk)[pos].s == "not") {
    pos++;
    return Val(unary().truthy() ? 0.0 : 1.0);
  }
  return primary();
}

static const struct {
  const char *name;
  uint32_t rgb;
} COLORS[] = {{"black", 0x000000}, {"white", 0xFFFFFF}, {"red", 0xE02020}, {"green", 0x20B040}, {"blue", 0x2060E0}, {"yellow", 0xF5D33B},
              {"cyan", 0x40D0F0}, {"magenta", 0xE040C0}, {"grey", 0x808080}, {"gray", 0x808080}, {"orange", 0xF08A24}, {"navy", 0x10207A}};

Val Script::primary() {
  if (pos >= tk->size()) {
    fail(curLine, "expression expected");
    return Val(0.0);
  }
  const Tok &t = (*tk)[pos++];
  if (t.k == Tok::NUM) return Val(t.n);
  if (t.k == Tok::STR) return Val(t.s);
  if (t.k == Tok::OP && t.s == "(") {
    Val v = expr();
    if (!isOp(")")) fail(curLine, "missing )");
    else pos++;
    return v;
  }
  if (t.k == Tok::ID) {
    if (isOp("(")) {   // function call
      pos++;
      std::vector<Val> args;
      if (!isOp(")"))
        for (;;) {
          args.push_back(expr());
          if (isOp(",")) { pos++; continue; }
          break;
        }
      if (!isOp(")")) {
        fail(curLine, "missing ) after arguments");
        return Val(0.0);
      }
      pos++;
      bool found;
      Val r = callBuiltin(t.s, args, found);
      if (found) return r;
      auto it = funcs.find(t.s);
      if (it == funcs.end()) {
        fail(curLine, "unknown function " + t.s);
        return Val(0.0);
      }
      // user function
      const std::vector<Tok> *saveTk = tk;
      size_t savePos = pos;
      int saveLine = curLine;
      std::map<std::string, Val> frame;
      for (size_t i = 0; i < it->second.params.size(); i++) frame[it->second.params[i]] = i < args.size() ? args[i] : Val(0.0);
      if (frames.size() > 40) {
        fail(curLine, "too deep recursion");
        return Val(0.0);
      }
      frames.push_back(frame);
      bool returned = false;
      Val ret;
      exec(it->second.start, it->second.end, returned, ret);
      frames.pop_back();
      tk = saveTk;
      pos = savePos;
      curLine = saveLine;
      return ret;
    }
    for (auto &c : COLORS)
      if (t.s == c.name) return Val((double)hex565(c.rgb));
    if (t.s == "true") return Val(1.0);
    if (t.s == "false") return Val(0.0);
    return var(t.s, false);
  }
  fail(curLine, "unexpected " + t.s);
  return Val(0.0);
}

Val Script::callBuiltin(const std::string &n, std::vector<Val> &a, bool &found) {
  found = true;
  double x = a.size() > 0 ? a[0].n : 0, y = a.size() > 1 ? a[1].n : 0;
  if (n == "rnd") return Val((double)(x >= 1 ? rand() % (int)x : rand() / (double)RAND_MAX));
  if (n == "int") return Val(floor(x));
  if (n == "abs") return Val(fabs(x));
  if (n == "sqrt") return Val(sqrt(fabs(x)));
  if (n == "sin") return Val(sin(x));
  if (n == "cos") return Val(cos(x));
  if (n == "min") return Val(x < y ? x : y);
  if (n == "max") return Val(x > y ? x : y);
  if (n == "len") return Val((double)(a.empty() ? 0 : a[0].str().size()));
  if (n == "str") return Val(a.empty() ? std::string() : a[0].str());
  if (n == "num") return Val(a.empty() ? 0.0 : atof(a[0].str().c_str()));
  if (n == "time") return Val((double)plat::millis());
  if (n == "rgb") return Val((double)rgb((uint8_t)x, (uint8_t)y, (uint8_t)(a.size() > 2 ? a[2].n : 0)));
  found = false;
  return Val(0.0);
}

static const char *COMMANDS[] = {"print", "window", "cls", "rect", "fill", "line", "circle", "disc", "text", "button", "timer", "stop", "beep", "sound"};

bool Script::command(const std::string &c, std::vector<Val> &a, const std::string &handler) {
  auto I = [&](size_t i) { return (int16_t)(i < a.size() ? a[i].n : 0); };
  auto C = [&](size_t i) { return (uint16_t)(i < a.size() ? a[i].n : 0); };
  if (c == "print") {
    std::string s;
    for (size_t i = 0; i < a.size(); i++) s += (i ? " " : "") + a[i].str();
    output += s + "\n";
    if (output.size() > 4000) output.erase(0, output.size() - 4000);
  } else if (c == "window") {
    wantWindow = true;
    if (a.size() > 0) title = a[0].str();
    if (a.size() > 2) {
      winW = I(1);
      winH = I(2);
    }
  } else if (c == "cls") {
    draw.clear();
    if (!a.empty()) background = C(0);
  } else if (c == "button") {
    if (a.size() < 5) return fail(curLine, "button \"Label\", x, y, w, h, handler");
    buttons.push_back(Button{a[0].str(), handler, I(1), I(2), I(3), I(4)});
  } else if (c == "timer") {
    timerMs = I(0) < 20 ? 20 : I(0);
    timerFn = handler;
  } else if (c == "stop") {
    timerMs = 0;
  } else if (c == "beep") {   // beep hz, ms [, volume 0..100]
    snd::tone(a.size() > 0 ? (int)a[0].n : 440, a.size() > 1 ? (int)a[1].n : 150, snd::SQUARE, a.size() > 2 ? (int)a[2].n : 70);
    return true;
  } else if (c == "sound") {  // sound "win"
    int e = snd::effectByName(a.empty() ? "" : a[0].str().c_str());
    if (e < 0) return fail(curLine, "unknown sound (try click, win, lose, boom, shoot, bounce…)");
    snd::play((snd::Effect)e);
    return true;
  } else {
    if (draw.size() > 3000) draw.erase(draw.begin(), draw.begin() + 500);   // keep memory bounded
    DrawCmd d{0, 0, 0, 0, 0, 0, ""};
    if (c == "rect" || c == "fill") d = DrawCmd{(uint8_t)(c == "rect" ? 0 : 1), I(0), I(1), I(2), I(3), C(4), ""};
    else if (c == "line") d = DrawCmd{2, I(0), I(1), I(2), I(3), C(4), ""};
    else if (c == "circle" || c == "disc") d = DrawCmd{(uint8_t)(c == "circle" ? 3 : 4), I(0), I(1), I(2), 0, C(3), ""};
    else if (c == "text") d = DrawCmd{5, I(0), I(1), 0, 0, C(3), a.size() > 2 ? a[2].str() : ""};
    draw.push_back(d);
  }
  dirty = true;
  return true;
}

int Script::exec(int from, int to, bool &returned, Val &ret) {
  int i = from;
  while (i < to && !failed && !returned) {
    if (++steps > MAX_STEPS) {
      fail(lines[i].no, "the script runs too long (endless loop?)");
      return to;
    }
    Line &L = lines[i];
    tk = &L.t;
    pos = 1;
    curLine = L.no;
    const Tok &t0 = L.t[0];
    const std::string w = t0.k == Tok::ID ? t0.s : "";
    if (w == "func") {   // skip function bodies
      i = L.jump + 1;
    } else if (w == "if") {
      int cur = i;
      bool taken = false;
      for (;;) {
        Line &B = lines[cur];
        tk = &B.t;
        pos = 1;
        curLine = B.no;
        const std::string bw = B.t[0].s;
        bool cond = bw == "else" ? true : expr().truthy();
        if (failed) return to;
        if (cond) {
          exec(cur + 1, B.jump, returned, ret);
          taken = true;
        }
        if (taken || lines[B.jump].t[0].s == "end") {
          // jump to the end of the whole if
          int e = B.jump;
          while (lines[e].t[0].s != "end") e = lines[e].jump;
          i = e + 1;
          break;
        }
        cur = B.jump;
      }
    } else if (w == "elif" || w == "else") {
      i = L.jump;   // reached the end of a taken branch
    } else if (w == "end") {
      i++;
    } else if (w == "while") {
      for (;;) {
        tk = &L.t;
        pos = 1;
        curLine = L.no;
        if (!expr().truthy() || failed) break;
        exec(i + 1, L.jump, returned, ret);
        if (returned || failed) break;
        if (++steps > MAX_STEPS) {
          fail(L.no, "the script runs too long (endless loop?)");
          break;
        }
      }
      i = L.jump + 1;
    } else if (w == "for") {
      // for i = a to b [step s]
      if (L.t.size() < 4 || L.t[1].k != Tok::ID) {
        fail(L.no, "for i = 1 to 10");
        return to;
      }
      std::string vn = L.t[1].s;
      pos = 3;
      double a = expr().n;
      if (pos >= L.t.size() || L.t[pos].s != "to") {
        fail(L.no, "for needs 'to'");
        return to;
      }
      pos++;
      double b = expr().n, st = 1;
      if (pos < L.t.size() && L.t[pos].s == "step") {
        pos++;
        st = expr().n;
      }
      if (st == 0) st = 1;
      for (double v = a; st > 0 ? v <= b : v >= b; v += st) {
        var(vn, true) = Val(v);
        exec(i + 1, L.jump, returned, ret);
        if (returned || failed) break;
        v = var(vn, false).n;
      }
      i = L.jump + 1;
    } else if (w == "return") {
      tk = &L.t;
      pos = 1;
      ret = pos < L.t.size() ? expr() : Val(0.0);
      returned = true;
    } else if (L.t.size() >= 2 && t0.k == Tok::ID && L.t[1].k == Tok::OP && L.t[1].s == "=") {
      pos = 2;
      Val v = expr();
      if (pos < L.t.size()) fail(L.no, "unexpected " + L.t[pos].s);
      if (!failed) var(t0.s, true) = v;
      i++;
    } else if (t0.k == Tok::ID && std::find(std::begin(COMMANDS), std::end(COMMANDS), w) != std::end(COMMANDS)) {
      std::vector<Val> args;
      std::string handler;
      pos = 1;
      while (pos < L.t.size() && !failed) {
        // the last argument of button/timer is a function name, not a value
        bool last = (w == "button" || w == "timer") && L.t[pos].k == Tok::ID && pos + 1 == L.t.size();
        if (last) {
          handler = L.t[pos++].s;
          break;
        }
        args.push_back(expr());
        if (isOp(",")) pos++;
        else if (pos < L.t.size()) {
          fail(L.no, "expected ,");
          break;
        }
      }
      if (!failed) command(w, args, handler);
      i++;
    } else {
      pos = 0;
      expr();   // e.g. a function call on its own
      i++;
    }
  }
  return i;
}

bool Script::runMain() {
  steps = 0;
  bool returned = false;
  Val ret;
  exec(0, lines.size(), returned, ret);
  return !failed;
}

bool Script::call(const std::string &fn, const std::vector<Val> &args) {
  auto it = funcs.find(fn);
  if (it == funcs.end() || failed) return false;
  steps = 0;
  std::map<std::string, Val> frame;
  for (size_t i = 0; i < it->second.params.size(); i++) frame[it->second.params[i]] = i < args.size() ? args[i] : Val(0.0);
  frames.push_back(frame);
  bool returned = false;
  Val ret;
  exec(it->second.start, it->second.end, returned, ret);
  frames.pop_back();
  return !failed;
}

}  // namespace vs
