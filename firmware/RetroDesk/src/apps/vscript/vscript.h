// RetroDesk – VScript: a small beginner language with English keywords and `end`-closed blocks.
//
//   # comment
//   name = "Ala"              x = 10 * (2 + 3)
//   print "Hello " + name
//   if x > 5 ... elif x == 5 ... else ... end
//   while x > 0 ... end       for i = 1 to 10 [step 2] ... end
//   func add(a, b) ... return a + b ... end
//
// Windows and drawing (commands take comma separated arguments):
//   window "Title", 300, 200          cls [color]
//   rect x, y, w, h, color            fill x, y, w, h, color
//   line x1, y1, x2, y2, color        circle x, y, r, color      disc x, y, r, color
//   text x, y, "text", color          button "Label", x, y, w, h, handler
//   timer 100, handler                stop
//   beep 440, 200 [, volume]          sound "win"   (click, error, notify, bounce, brick, lose, win,
//                                                    shoot, explode, boom, hit, flag, …)
// Events: func onClick(x, y) is called when the window is clicked; button / timer handlers are
// functions without parameters. Colours: black white red green blue yellow cyan magenta grey
// orange, or rgb(r, g, b). Functions: rnd(n) int(x) abs(x) sqrt(x) sin(x) cos(x) min(a,b)
// max(a,b) len(s) str(x) time()
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include <map>

namespace vs {

struct Val {
  bool isStr = false;
  double n = 0;
  std::string s;
  Val() {}
  Val(double v) : n(v) {}
  Val(const std::string &v) : isStr(true), s(v) {}
  std::string str() const;
  bool truthy() const { return isStr ? !s.empty() : n != 0; }
};

struct Tok {
  enum Kind : uint8_t { NUM, STR, ID, OP, END } k;
  std::string s;
  double n = 0;
};

struct DrawCmd {
  uint8_t op;   // 0 rect 1 fill 2 line 3 circle 4 disc 5 text
  int16_t a, b, c, d;
  uint16_t color;
  std::string text;
};
struct Button {
  std::string label, handler;
  int16_t x, y, w, h;
};

class Script {
 public:
  bool load(const std::string &source);
  bool runMain();                              // top-level code
  bool call(const std::string &fn, const std::vector<Val> &args = {});
  bool hasFunc(const std::string &fn) const { return funcs.count(fn) > 0; }

  // Output for the host
  std::string output;                          // text from print
  std::string error;                           // "line 3: ..." when something failed
  bool wantWindow = false;
  std::string title = "Script";
  int winW = 300, winH = 200;
  std::vector<DrawCmd> draw;
  std::vector<Button> buttons;
  uint16_t background = 0xFFFF;
  int timerMs = 0;
  std::string timerFn;
  bool dirty = false;                          // drawing changed

 private:
  struct Line {
    std::vector<Tok> t;
    int no;                                    // source line number
    int jump = -1;                             // matching end / next branch
  };
  struct Func {
    int start, end;
    std::vector<std::string> params;
  };
  std::vector<Line> lines;
  std::map<std::string, Func> funcs;
  std::map<std::string, Val> globals;
  std::vector<std::map<std::string, Val>> frames;
  long steps = 0;
  bool failed = false;
  // statement execution
  int exec(int from, int to, bool &returned, Val &ret);
  bool fail(int line, const std::string &msg);
  // expressions (over the tokens of one line)
  const std::vector<Tok> *tk = nullptr;
  size_t pos = 0;
  int curLine = 0;
  Val expr();
  Val orExpr();
  Val andExpr();
  Val cmpExpr();
  Val addExpr();
  Val mulExpr();
  Val unary();
  Val primary();
  bool isOp(const char *op) const;
  Val callBuiltin(const std::string &name, std::vector<Val> &args, bool &found);
  Val &var(const std::string &name, bool create);
  bool command(const std::string &name, std::vector<Val> &args, const std::string &handler);
};

}  // namespace vs
