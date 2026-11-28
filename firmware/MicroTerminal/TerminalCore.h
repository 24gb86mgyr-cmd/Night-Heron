#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

namespace terminal10005 {
enum class Command { Empty, Help, Ping, Version, Status, Tape, Next, Prev, PageDown, PageUp, Home, Refresh, Rotate, Market, About, Unknown };
inline char upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; }
inline bool equals(const char* a, const char* b) {
  while (*a && *b && upper(*a) == *b) { ++a; ++b; }
  return !*a && !*b;
}
inline Command parse(char* s) {
  while (*s == ' ' || *s == '\t') ++s;
  size_t n = strlen(s);
  while (n && (s[n-1] == ' ' || s[n-1] == '\t')) s[--n] = 0;
  if (!n) return Command::Empty;
  struct Entry { const char* name; Command cmd; };
  static const Entry entries[] = {
    {"HELP",Command::Help},{"?",Command::Help},{"PING",Command::Ping},
    {"VERSION",Command::Version},{"STATUS",Command::Status},{"TAPE",Command::Tape},
    {"NEXT",Command::Next},{"PREV",Command::Prev},{"PAGE DOWN",Command::PageDown},
    {"PAGE UP",Command::PageUp},{"HOME",Command::Home},{"REFRESH",Command::Refresh},
    {"ROTATE",Command::Rotate},{"MARKET",Command::Market},{"ABOUT",Command::About}
  };
  for (const auto& e: entries) if (equals(s,e.name)) return e.cmd;
  return Command::Unknown;
}
inline int clampTop(int value,int count,int rows) {
  if (rows < 1) rows=1;
  int limit=count>rows?count-rows:0;
  return value<0?0:value>limit?limit:value;
}
enum class InputResult { None, Line, Rejected };
class LineReader {
  char buffer_[97] = {};
  size_t length_ = 0;
  bool discard_ = false;
public:
  InputResult push(char c) {
    if (c=='\n') {
      const bool rejected=discard_;
      buffer_[length_]=0;
      length_=0; discard_=false;
      return rejected?InputResult::Rejected:InputResult::Line;
    }
    if (c=='\r') return InputResult::None;
    if (discard_) return InputResult::None;
    if ((c<' ' && c!='\t') || c>126 || length_>=96) {
      discard_=true; return InputResult::None;
    }
    buffer_[length_++]=c;
    return InputResult::None;
  }
  char* line() { return buffer_; }
};
struct Quote { const char* symbol; float price; float change; };
// Demo provider only. A later network provider must validate complete snapshots
// and retain the previous good snapshot on error.
inline const Quote* demoQuotes(size_t& count) {
  static const Quote fixture[] = {
    {"SPY",500.00f,0.42f},{"QQQ",430.00f,-0.17f},
    {"DIA",390.00f,0.31f},{"GLD",240.00f,0.15f},
    {"CL=F",72.50f,-0.82f},{"BTC-USD",95000.00f,1.12f},
    {"ETH-USD",3400.00f,-0.25f},{"IWM",205.00f,0.00f},
    {"MSFT",400.00f,1.12f},{"AAPL",200.00f,-0.63f},
    {"NVDA",120.00f,2.08f},{"JPM",190.00f,-0.25f}
  };
  count=sizeof(fixture)/sizeof(fixture[0]);
  return fixture;
}
}
