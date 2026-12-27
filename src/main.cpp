#include <M5Cardputer.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>

BLEHIDDevice *hid;
BLECharacteristic *input;
volatile bool connected = false;
volatile bool redraw = true;
String text;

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

// ASCII -> HID (US duzeni)
bool toHid(char c, uint8_t &key, uint8_t &mod) {
  mod = 0;
  if (c >= 'a' && c <= 'z') { key = 4 + c - 'a'; return true; }
  if (c >= 'A' && c <= 'Z') { key = 4 + c - 'A'; mod = 2; return true; }
  if (c >= '1' && c <= '9') { key = 30 + c - '1'; return true; }
  if (c == '0') { key = 39; return true; }
  if (c == ' ') { key = 44; return true; }
  const char *plain = "-=[]\\;'`,./";
  const char *shift = "_+{}|:\"~<>?";
  const uint8_t codes[] = {45,46,47,48,49,51,52,53,54,55,56};
  const char *p = strchr(plain, c);
  if (c && p) { key = codes[p - plain]; return true; }
  p = strchr(shift, c);
  if (c && p) { key = codes[p - shift]; mod = 2; return true; }
  const char *nums = "!@#$%^&*()";
  p = strchr(nums, c);
  if (c && p) { key = 30 + (p - nums); mod = 2; return true; }
  return false;
}

void send(uint8_t key, uint8_t mod) {
  if (!connected) return;
  uint8_t report[8] = {mod, 0, key, 0, 0, 0, 0, 0};
  input->setValue(report, 8); input->notify(); delay(12);
  memset(report, 0, 8);
  input->setValue(report, 8); input->notify(); delay(12);
}

void draw() {
  auto &d = M5Cardputer.Display;
  d.fillScreen(BLACK);
  d.setTextSize(1);
  d.setTextColor(connected ? GREEN : ORANGE);
  d.setCursor(4, 4);
  d.print(connected ? "BAGLANDI" : "BEKLENIYOR...");
  d.setTextSize(2);
  d.setTextColor(WHITE);
  // 19 karakterlik satirlar, son 6 satir
  String lines[6];
  int n = 0;
  String line;
  auto push = [&]() {
    if (n == 6) { for (int i = 0; i < 5; i++) lines[i] = lines[i + 1]; n = 5; }
    lines[n++] = line;
    line = "";
  };
  for (char c : text) {
    if (c == '\n') push();
    else { line += c; if (line.length() == 19) push(); }
  }
  push();
  for (int i = 0; i < n; i++) {
    d.setCursor(4, 20 + i * 18);
    d.print(lines[i]);
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(1);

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
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto s = M5Cardputer.Keyboard.keysState();
    uint8_t key, mod;
    for (char c : s.word) {
      if (toHid(c, key, mod)) { send(key, mod); text += c; }
    }
    if (s.del) { send(42, 0); if (text.length()) text.remove(text.length() - 1); }
    if (s.enter) { send(40, 0); text += '\n'; }
    if (s.tab) send(43, 0);
    if (text.length() > 300) text.remove(0, text.length() - 300);
    redraw = true;
  }
  if (redraw) { redraw = false; draw(); }
  delay(5);
}
