#include <M5Cardputer.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>

BLEHIDDevice *hid;
BLECharacteristic *input;
M5Canvas canvas(&M5Cardputer.Display);
volatile bool connected = false;
volatile bool redraw = true;
String text, prev;
bool prevDel = false, prevEnter = false, prevTab = false;
int theme = 0;
unsigned long lastDraw = 0;
const uint16_t COLORS[] = {TFT_CYAN, TFT_GREEN, TFT_ORANGE, TFT_MAGENTA};

const uint8_t REPORT_MAP[] = {
  0x05,0x01, 0x09,0x06, 0xA1,0x01, 0x85,0x01,
  0x05,0x07, 0x19,0xE0, 0x29,0xE7, 0x15,0x00, 0x25,0x01,
  0x75,0x01, 0x95,0x08, 0x81,0x02,
  0x95,0x01, 0x75,0x08, 0x81,0x01,
  0x95,0x06, 0x75,0x08, 0x15,0x00, 0x25,0x65,
  0x19,0x00, 0x29,0x65, 0x81,0x00, 0xC0
};

class Callbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { connected = true; redraw = true; }
  void onDisconnect(BLEServer *) override {
    connected = false; redraw = true;
    BLEDevice::startAdvertising();
  }
};

// Telefon klavye dili: Turkce Q
bool toHid(char c, uint8_t &key, uint8_t &mod) {
  mod = 0;
  if (c == 'i') { key = 52; return true; }
  if (c == 'I') { key = 52; mod = 2; return true; }
  if (c >= 'a' && c <= 'z') { key = 4 + c - 'a'; return true; }
  if (c >= 'A' && c <= 'Z') { key = 4 + c - 'A'; mod = 2; return true; }
  if (c >= '1' && c <= '9') { key = 30 + c - '1'; return true; }
  const char *chars = "0 ,.-*!'^+%&/()=?_;:<>\"@#${[]}\\|~`";
  const uint8_t keys[] = {39,44,49,56,46,45,30,31,32,33,34,35,36,37,38,39,
                          45,46,49,56,100,100,53,20,32,33,36,37,38,39,45,46,48,49};
  const uint8_t mods[] = {0,0,0,0,0,0,2,2,2,2,2,2,2,2,2,2,
                          2,2,2,2,0,2,0,64,64,64,64,64,64,64,64,64,64,64};
  const char *p = c ? strchr(chars, c) : nullptr;
  if (!p) return false;
  key = keys[p - chars]; mod = mods[p - chars];
  return true;
}

void send(uint8_t key, uint8_t mod) {
  if (!connected) return;
  uint8_t report[8] = {mod, 0, key, 0, 0, 0, 0, 0};
  input->setValue(report, 8); input->notify(); delay(12);
  memset(report, 0, 8);
  input->setValue(report, 8); input->notify(); delay(12);
}

bool turkish(char c, bool big) {
  const char *from = "csgiou";
  const char *p = c ? strchr(from, c) : nullptr;
  if (!p) return false;
  const uint8_t keys[] = {55, 51, 47, 12, 54, 48};
  const char *small[] = {"ç", "ş", "ğ", "ı", "ö", "ü"};
  const char *upper[] = {"Ç", "Ş", "Ğ", "I", "Ö", "Ü"};
  int i = p - from;
  send(keys[i], big ? 2 : 0);
  text += big ? upper[i] : small[i];
  return true;
}

bool isTail(char c) { return (c & 0xC0) == 0x80; }

void eraseLast() {
  while (text.length()) {
    char c = text[text.length() - 1];
    text.remove(text.length() - 1);
    if (!isTail(c)) break;
  }
}

void draw() {
  uint16_t color = COLORS[theme];
  canvas.fillSprite(TFT_BLACK);
  canvas.fillRect(0, 0, 240, 20, color);
  canvas.setTextColor(TFT_BLACK);
  canvas.setCursor(4, 2);
  canvas.print("MEHMET");
  canvas.setCursor(90, 2);
  canvas.print(connected ? "BAĞLANDI" : "BEKLİYOR");
  canvas.setCursor(196, 2);
  canvas.printf("%%%d", (int)M5Cardputer.Power.getBatteryLevel());
  canvas.drawRect(0, 22, 240, 113, color);
  canvas.setTextColor(TFT_WHITE);
  String lines[6];
  int n = 0, count = 0;
  String line;
  auto push = [&]() {
    if (n == 6) { for (int i = 0; i < 5; i++) lines[i] = lines[i + 1]; n = 5; }
    lines[n++] = line;
    line = "";
    count = 0;
  };
  for (unsigned i = 0; i < text.length(); i++) {
    char c = text[i];
    if (c == '\n') { push(); continue; }
    if (!isTail(c)) { if (count == 28) push(); count++; }
    line += c;
  }
  push();
  for (int i = 0; i < n; i++) {
    canvas.setCursor(6, 26 + i * 18);
    canvas.print(lines[i]);
  }
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(1);
  canvas.createSprite(240, 135);
  canvas.setFont(&fonts::efontCN_16);

  BLEDevice::init("Kanka Klavye");
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new Callbacks());
  hid = new BLEHIDDevice(server);
  input = hid->inputReport(1);
  hid->pnp(0x02, 0x303A, 0x0001, 0x0100);
  hid->hidInfo(0x00, 0x01);
  hid->reportMap((uint8_t *)REPORT_MAP, sizeof(REPORT_MAP));
  hid->startServices();

  BLESecurity *sec = new BLESecurity();
  sec->setAuthenticationMode(ESP_LE_AUTH_BOND);

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->setAppearance(0x03C1);
  adv->addServiceUUID(hid->hidService()->getUUID());
  adv->start();
}

void loop() {
  M5Cardputer.update();
  if (M5Cardputer.Keyboard.isChange()) {
    auto s = M5Cardputer.Keyboard.keysState();
    String now;
    for (char c : s.word) {
      char base = tolower(c);
      now += base;
      if (prev.indexOf(base) >= 0) continue;  // zaten basili
      uint8_t key, mod;
      if (s.fn) {
        if (base == ';') send(82, 0);       // yukari
        else if (base == '.') send(81, 0);  // asagi
        else if (base == ',') send(80, 0);  // sol
        else if (base == '/') send(79, 0);  // sag
        else if (base == '1') theme = (theme + 1) % 4;
        else turkish(base, s.shift);
      } else if (s.ctrl) {
        if (toHid(base, key, mod)) send(key, 1);
      } else if (toHid(c, key, mod)) {
        send(key, mod);
        text += c;
      }
    }
    prev = now;
    if (s.del && !prevDel) { send(42, 0); eraseLast(); }
    if (s.enter && !prevEnter) { send(40, 0); text += '\n'; }
    if (s.tab && !prevTab) send(43, 0);
    prevDel = s.del; prevEnter = s.enter; prevTab = s.tab;
    while (text.length() > 300 || (text.length() && isTail(text[0]))) text.remove(0, 1);
    redraw = true;
  }
  if (redraw || millis() - lastDraw > 30000) {
    redraw = false;
    lastDraw = millis();
    draw();
  }
  delay(5);
}
