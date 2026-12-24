// RetroDesk – Bluetooth LE keyboard (HID over GATT device) with NimBLE-Arduino, next to the
// Bluetooth mouse host in ble_mouse.cpp (NimBLE can be both at once). Two reports: 1 = keyboard
// (modifiers + 6 keys), 2 = consumer control (media keys, 16-bit usage).
#ifdef ARDUINO
#include <Arduino.h>
#include "../../core/system/blekbd.h"
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

namespace blekbd {

static const uint8_t REPORT_MAP[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,         // Usage Page (Generic Desktop), Usage (Keyboard), Collection (Application)
    0x85, 0x01,                                 //   Report ID 1
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,         //   Usage Page (Keyboard), modifiers E0..E7
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,   // 8 bits
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,         //   reserved byte
    0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02,   // LEDs out
    0x95, 0x01, 0x75, 0x03, 0x91, 0x01,         //   LED padding
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0xFF, 0x05, 0x07, 0x19, 0x00, 0x29, 0xFF, 0x81, 0x00,   // 6 keys
    0xC0,                                       // End Collection
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01,         // Usage Page (Consumer), Usage (Consumer Control), Collection
    0x85, 0x02,                                 //   Report ID 2
    0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00,   // one 16-bit usage
    0xC0};

static NimBLEServer *server = nullptr;
static NimBLEHIDDevice *hid = nullptr;
static NimBLECharacteristic *kbIn = nullptr, *mediaIn = nullptr;
static volatile int links = 0;
static volatile uint32_t count = 0;
static bool advertising = false;

class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    links = links + 1;
    Serial.printf("[kbd] host connected %s\n", info.getAddress().toString().c_str());
    if (advertising) NimBLEDevice::startAdvertising();   // stay visible for re-pairing
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int reason) override {
    if (links > 0) links = links - 1;
    Serial.printf("[kbd] host disconnected (%d)\n", reason);
    if (advertising) NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    Serial.printf("[kbd] paired: encrypted=%d bonded=%d\n", info.isEncrypted(), info.isBonded());
  }
};

// At start-up only: NimBLE resets its GATT table to add services, which fails (assert in
// ble_svc_gap_init) once a connection or a scan is running – that was the StreamPad crash when
// the Bluetooth mouse search was already active.
void prepare() {
  if (server) return;
  if (!NimBLEDevice::isInitialized()) {
    NimBLEDevice::init("RetroDesk");
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  }
  server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCB());
  hid = new NimBLEHIDDevice(server);
  kbIn = hid->getInputReport(1);
  hid->getOutputReport(1);   // keyboard LEDs (ignored)
  mediaIn = hid->getInputReport(2);
  hid->setManufacturer("RetroDesk");
  hid->setPnp(0x02, 0x303A, 0x8D01, 0x0100);   // USB vendor id of Espressif
  hid->setHidInfo(0x00, 0x01);
  hid->setReportMap((uint8_t *)REPORT_MAP, sizeof(REPORT_MAP));
  hid->setBatteryLevel(100);
  server->advertiseOnDisconnect(false);
  bool ok = server->start();
  Serial.printf("[kbd] keyboard service %s\n", ok ? "ready" : "could not start");
}

bool begin() {
  if (!server) return false;   // prepare() did not run at start-up
  if (advertising) return true;
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->setAppearance(0x03C1);   // keyboard
  adv->addServiceUUID(hid->getHidService()->getUUID());
  adv->setName("RetroDesk");
  adv->enableScanResponse(true);
  advertising = adv->start();
  Serial.printf("[kbd] %s\n", advertising ? "advertising as a keyboard" : "could not advertise");
  return advertising;
}

bool started() { return advertising; }
bool connected() { return links > 0; }
uint32_t sent() { return count; }

void key(uint8_t mods, uint8_t usage) {
  if (!connected()) return;
  uint8_t r[8] = {mods, 0, usage, 0, 0, 0, 0, 0};
  kbIn->setValue(r, sizeof(r));
  kbIn->notify();
  delay(12);
  memset(r, 0, sizeof(r));
  kbIn->setValue(r, sizeof(r));
  kbIn->notify();
  count = count + 1;
}

void media(uint16_t usage) {
  if (!connected()) return;
  uint8_t r[2] = {(uint8_t)(usage & 0xFF), (uint8_t)(usage >> 8)};
  mediaIn->setValue(r, sizeof(r));
  mediaIn->notify();
  delay(12);
  r[0] = r[1] = 0;
  mediaIn->setValue(r, sizeof(r));
  mediaIn->notify();
  count = count + 1;
}
}  // namespace blekbd
#endif
