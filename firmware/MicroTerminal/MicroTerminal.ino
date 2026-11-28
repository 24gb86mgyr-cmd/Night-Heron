#include <M5Cardputer.h>
#include "TerminalCore.h"

using namespace terminal10005;
static constexpr char VERSION[]="0.1.1-demo";
static const Quote* quotes=nullptr;
static size_t quoteCount=0;
static int top=0,rows=1,rotation=0;
static bool dirty=true,spriteReady=false,about=false;
static M5Canvas canvas(&M5Cardputer.Display);
static LineReader input;

static void reload() {
  quotes=demoQuotes(quoteCount);
  top=clampTop(top,(int)quoteCount,rows);
  dirty=true;
}

template<typename Surface>
static void paint(Surface& s) {
  const int w=s.width(),h=s.height();
  const uint16_t bg=s.color565(12,11,8);
  const uint16_t bar=s.color565(29,24,16);
  const uint16_t amber=s.color565(217,154,50);
  const uint16_t paper=s.color565(200,187,163);
  const uint16_t muted=s.color565(142,128,104);
  const uint16_t gain=s.color565(129,182,76);
  const uint16_t loss=s.color565(207,89,58);
  char buf[40];
  s.setTextSize(1);
  s.fillScreen(bg);
  s.fillRect(0,0,w,14,bar);
  s.setTextColor(amber,bar);
  s.drawString("10005 | MARKET",3,3);
  s.setTextColor(paper,bar);
  s.drawRightString("DEMO",w-3,3);
  if (about) {
    s.setTextColor(amber,bg);
    s.drawString("10005 / EMBEDDED",4,22);
    s.setTextColor(paper,bg);
    s.drawString("Version 0.1.1-demo",4,38);
    s.drawString("Fixed illustrative quotes",4,52);
    s.drawString("No live data or network",4,66);
    s.drawString("USB serial: 115200 / HELP",4,80);
    s.drawString("Press m for market",4,94);
  } else {
    s.setTextColor(muted,bg);
    s.drawString("SYMBOL",3,17);
    s.drawRightString("LAST",w*2/3,17);
    s.drawRightString("CHG %",w-3,17);
    s.drawFastHLine(0,27,w,bar);
    for(int i=0;i<rows && top+i<(int)quoteCount;++i) {
      const Quote& q=quotes[top+i];
      const int y=30+i*12;
      s.setTextColor(paper,bg);
      s.drawString(q.symbol,3,y);
      snprintf(buf,sizeof(buf),"%.2f",q.price);
      s.drawRightString(buf,w*2/3,y);
      s.setTextColor(q.change>0?gain:q.change<0?loss:muted,bg);
      snprintf(buf,sizeof(buf),"%+.2f%%",q.change);
      s.drawRightString(buf,w-3,y);
    }
  }
  s.fillRect(0,h-14,w,14,bar);
  s.setTextColor(muted,bar);
  s.drawString(about?"m market   o rotate":"; . scroll  a info  r reload",3,h-11);
  if(!about) {
    snprintf(buf,sizeof(buf),"%d/%u",top+1,(unsigned)quoteCount);
    s.drawRightString(buf,w-3,h-11);
  }
}

static void configureDisplay() {
  M5Cardputer.Display.setRotation(rotation);
  if(M5Cardputer.Display.width()<M5Cardputer.Display.height()) {
    rotation=(rotation+1)%4;
    M5Cardputer.Display.setRotation(rotation);
  }
  int w=M5Cardputer.Display.width(),h=M5Cardputer.Display.height();
  rows=(h-44)/12;
  if(rows<1) rows=1;
  top=clampTop(top,(int)quoteCount,rows);
  canvas.deleteSprite();
  canvas.setColorDepth(16);
  spriteReady=canvas.createSprite(w,h)!=nullptr;
  dirty=true;
  Serial.printf("DISPLAY %dx%d rotation=%d sprite=%s rows=%d\n",w,h,rotation,spriteReady?"OK":"DIRECT",rows);
}
static void draw() {
  if(spriteReady) { paint(canvas); canvas.pushSprite(0,0); }
  else paint(M5Cardputer.Display);
  dirty=false;
}
static void moveRows(int delta) {
  about=false;
  top=clampTop(top+delta,(int)quoteCount,rows);
  dirty=true;
}
static void rotateDisplay() { rotation=(rotation+2)%4; configureDisplay(); }
static void status() {
  Serial.printf("STATUS version=%s source=DEMO count=%u top=%d rows=%d screen=%s uptime_ms=%lu\n",
    VERSION,(unsigned)quoteCount,top,rows,about?"ABOUT":"MARKET",(unsigned long)millis());
}
static void tape() {
  Serial.printf("BEGIN TAPE DEMO %u\n",(unsigned)quoteCount);
  for(size_t i=0;i<quoteCount;++i)
    Serial.printf("Q %s %.2f %+.2f\n",quotes[i].symbol,quotes[i].price,quotes[i].change);
  Serial.println("END TAPE");
}
static void dispatch(Command c) {
  switch(c) {
    case Command::Empty: return;
    case Command::Help:
      Serial.println("HELP | PING | VERSION | STATUS | TAPE | NEXT | PREV | PAGE UP | PAGE DOWN | HOME | REFRESH | ROTATE | MARKET | ABOUT"); break;
    case Command::Ping: Serial.println("PONG"); break;
    case Command::Version: Serial.printf("10005 %s\n",VERSION); break;
    case Command::Status: status(); break;
    case Command::Tape: tape(); break;
    case Command::Next: moveRows(1); break;
    case Command::Prev: moveRows(-1); break;
    case Command::PageDown: moveRows(rows); break;
    case Command::PageUp: moveRows(-rows); break;
    case Command::Home: top=0; about=false; dirty=true; break;
    case Command::Refresh: reload(); Serial.println("OK DEMO fixture reloaded"); break;
    case Command::Rotate: rotateDisplay(); break;
    case Command::Market: about=false; dirty=true; break;
    case Command::About: about=true; dirty=true; break;
    default: Serial.println("ERR unknown command; HELP"); break;
  }
}
static void pollSerial() {
  // Bound work per iteration so serial traffic cannot monopolize the UI.
  for(int i=0;i<64 && Serial.available();++i) {
    auto result=input.push((char)Serial.read());
    if(result==InputResult::Line) dispatch(parse(input.line()));
    else if(result==InputResult::Rejected) Serial.println("ERR invalid or overlong line");
  }
}
static void handleKeys() {
  if(!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) return;
  const auto& st=M5Cardputer.Keyboard.keysState();
  if(st.enter) reload();
  for(char key:st.word) {
    switch(upper(key)) {
      case ';': moveRows(-1); break;
      case '.': moveRows(1); break;
      case ',': moveRows(-rows); break;
      case '/': moveRows(rows); break;
      case 'R': reload(); break;
      case 'O': rotateDisplay(); break;
      case 'A': about=true; dirty=true; break;
      case 'M': about=false; dirty=true; break;
    }
  }
}
void setup() {
  Serial.begin(115200);
  auto cfg=M5.config();
  M5Cardputer.begin(cfg,true);
  M5Cardputer.Display.setBrightness(80);
  reload();
  configureDisplay();
  draw();
  Serial.printf("10005 Embedded %s / OFFLINE DEMO\n",VERSION);
  Serial.println("Type HELP (newline terminated).");
}
void loop() {
  M5Cardputer.update();
  handleKeys();
  pollSerial();
  if(dirty) draw();
  delay(10);
}
