#include <M5Cardputer.h>

// MicroTerminal v0.1.0 - offline hardware acceptance candidate.
// Fixed illustrative quotes; never represented as live market data.
static constexpr char VERSION[] = "0.1.0-demo";
struct Quote { const char* symbol; float price; float change; };
static constexpr Quote SAMPLE[] = {
  {"SPY", 500.00f, 0.42f}, {"QQQ", 430.00f, -0.17f},
  {"MSFT", 400.00f, 1.12f}, {"AAPL", 200.00f, -0.63f},
  {"GOOGL", 160.00f, 0.31f}, {"AMZN", 180.00f, 0.00f},
  {"NVDA", 120.00f, 2.08f}, {"JPM", 190.00f, -0.25f},
  {"BRK.B", 420.00f, 0.22f}, {"GLDM", 45.00f, 0.15f},
  {"KO", 60.00f, -0.11f}, {"CSX", 35.00f, 0.38f}
};
static constexpr int COUNT = sizeof(SAMPLE) / sizeof(SAMPLE[0]);
static int top = 0, rows = 1, rotation = 0;
static bool dirty = true;
static bool spriteReady = false;
static M5Canvas canvas(&M5Cardputer.Display);
static int lastPage = -1;

static int clampTop(int value) {
  const int limit = COUNT > rows ? COUNT - rows : 0;
  return value < 0 ? 0 : (value > limit ? limit : value);
}

// Both M5Canvas and the display expose the same drawing primitives.
// Use direct drawing if sprite allocation fails.
template <typename Surface>
static void paint(Surface& s) {
  const int w = s.width(), h = s.height();
  const uint16_t bar = s.color565(20, 29, 38);
  const uint16_t cyan = s.color565(104, 220, 204);
  const uint16_t amber = s.color565(248, 190, 93);
  const uint16_t muted = s.color565(150, 170, 184);
  char buf[32];
  s.setTextSize(1);
  s.fillScreen(TFT_BLACK);
  s.fillRect(0, 0, w, 14, bar);
  s.setTextColor(cyan, bar);
  s.drawString("MICROTERMINAL", 4, 3);
  s.setTextColor(amber, bar);
  s.drawRightString("DEMO / OFFLINE", w - 4, 3);
  s.setTextColor(muted, TFT_BLACK);
  s.drawString("SYMBOL", 4, 17);
  s.drawRightString("PRICE", w * 2 / 3, 17);
  s.drawRightString("CHG %", w - 4, 17);
  s.drawFastHLine(0, 27, w, bar);

  for (int i = 0; i < rows && top + i < COUNT; ++i) {
    const Quote& q = SAMPLE[top + i];
    const int y = 30 + i * 12;
    s.setTextColor(TFT_WHITE, TFT_BLACK);
    s.drawString(q.symbol, 4, y);
    snprintf(buf, sizeof(buf), "%.2f", q.price);
    s.drawRightString(buf, w * 2 / 3, y);
    s.setTextColor(q.change > 0 ? TFT_GREEN : q.change < 0 ? TFT_RED : muted, TFT_BLACK);
    snprintf(buf, sizeof(buf), "%+.2f%%", q.change);
    s.drawRightString(buf, w - 4, y);
  }
  s.fillRect(0, h - 14, w, 14, bar);
  s.setTextColor(muted, bar);
  s.drawString("; . scroll  r reload  o rotate", 4, h - 11);
  snprintf(buf, sizeof(buf), "%d/%d", top + 1, COUNT);
  s.drawRightString(buf, w - 4, h - 11);
}

static void configureDisplay() {
  M5Cardputer.Display.setRotation(rotation);
  // Select landscape if the library's rotation mapping differs.
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) {
    rotation = (rotation + 1) % 4;
    M5Cardputer.Display.setRotation(rotation);
  }
  const int w = M5Cardputer.Display.width(), h = M5Cardputer.Display.height();
  rows = (h - 44) / 12;
  if (rows < 1) rows = 1;
  top = clampTop(top);
  canvas.deleteSprite();
  canvas.setColorDepth(16);
  spriteReady = canvas.createSprite(w, h) != nullptr;
  dirty = true;
  Serial.printf("DISPLAY %dx%d rotation=%d sprite=%s rows=%d\n",
                w, h, rotation, spriteReady ? "OK" : "DIRECT", rows);
}

static void draw() {
  if (spriteReady) {
    paint(canvas);
    canvas.pushSprite(0, 0);
  } else {
    paint(M5Cardputer.Display);
  }
  dirty = false;
  if (lastPage != top) {
    Serial.printf("PAGE top=%d rows=%d count=%d\n", top, rows, COUNT);
    lastPage = top;
  }
}

static void moveRows(int delta) {
  const int next = clampTop(top + delta);
  if (next != top) { top = next; dirty = true; }
}

static void handleKeys() {
  if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) return;
  const auto& st = M5Cardputer.Keyboard.keysState();
  if (st.enter) { dirty = true; Serial.println("RELOAD demo fixture"); }
  for (char key : st.word) {
    switch (key) {
      case ';': moveRows(-1); break;
      case '.': moveRows(1); break;
      case ',': moveRows(-rows); break;
      case '/': moveRows(rows); break;
      case 'r': case 'R': dirty = true; Serial.println("RELOAD demo fixture"); break;
      case 'o': case 'O': rotation = (rotation + 2) % 4; configureDisplay(); break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setBrightness(80);
  Serial.printf("MicroTerminal %s / OFFLINE DEMO\n", VERSION);
  configureDisplay();
  draw();
}

void loop() {
  M5Cardputer.update();
  handleKeys();
  if (dirty) draw();
  delay(10);
}
