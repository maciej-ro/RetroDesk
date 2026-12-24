// RetroDesk – Bluetooth LE mouse (HID over GATT host) using NimBLE-Arduino.
//
// The ESP32-S3 supports Bluetooth LE only, so the mouse must be a BLE mouse (most current
// mice with Bluetooth are, e.g. Logitech M240 / Pebble M350s).
//
// Flow: scan -> find a device that advertises the HID service (0x1812) and is not a keyboard
// -> connect -> pair/bond ("just works") -> read the report map and parse the mouse layout
// -> subscribe to input reports. After a disconnect we scan again; a bonded mouse reconnects
// by itself when it is switched on.
#ifdef ARDUINO
#include <Arduino.h>
#include "ble_mouse.h"
#include "hid_parser.h"
#include "../../core/input/input.h"
#include <NimBLEDevice.h>
#include "../../core/system/blekbd.h"

namespace blemouse {

static const NimBLEUUID HID_SVC((uint16_t)0x1812);
static const NimBLEUUID REPORT_MAP((uint16_t)0x2A4B);
static const NimBLEUUID REPORT((uint16_t)0x2A4D);
static const NimBLEUUID BOOT_MOUSE_IN((uint16_t)0x2A33);
static const NimBLEUUID REPORT_REF((uint16_t)0x2908);
static const uint16_t APPEARANCE_KEYBOARD = 0x03C1;

static NimBLEClient *client = nullptr;
static const NimBLEAdvertisedDevice *target = nullptr;
static volatile bool connectNow = false, connected = false;
static MouseLayout layout;
static char devName[32] = "";
static volatile bool forgetReq = false;
static uint32_t reports = 0;

// ---- input reports -------------------------------------------------------------------------
static void onReport(NimBLERemoteCharacteristic *chr, uint8_t *data, size_t len, bool) {
  int dx, dy, wheel;
  uint8_t buttons;
  if (!hid_decode_mouse(layout, data, len, dx, dy, buttons, wheel)) return;
  reports++;
  input::mouseReport(dx, dy, buttons, wheel);
}

// ---- scanning ------------------------------------------------------------------------------
class ScanCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *d) override {
    if (connectNow || connected) return;
    bool bonded = NimBLEDevice::isBonded(d->getAddress());
    bool hid = d->isAdvertisingService(HID_SVC);
    bool keyboard = d->haveAppearance() && d->getAppearance() == APPEARANCE_KEYBOARD;
    if (!(bonded || (hid && !keyboard))) return;
    Serial.printf("[bt] found %s (%s)%s\n", d->getName().c_str(), d->getAddress().toString().c_str(), bonded ? " bonded" : "");
    target = d;
    connectNow = true;
    NimBLEDevice::getScan()->stop();
  }
  void onScanEnd(const NimBLEScanResults &, int) override {}
};

class ClientCB : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient *, int reason) override {
    Serial.printf("[bt] disconnected (%d)\n", reason);
    connected = false;
    input::setMouseState(input::MOUSE_SEARCHING);
  }
  void onConfirmPasskey(NimBLEConnInfo &info, uint32_t) override { NimBLEDevice::injectConfirmPasskey(info, true); }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    Serial.printf("[bt] security: encrypted=%d bonded=%d\n", info.isEncrypted(), info.isBonded());
  }
};

static ScanCB scanCB;
static ClientCB clientCB;

// ---- connecting ----------------------------------------------------------------------------
static bool setupMouse() {
  input::setMouseState(input::MOUSE_CONNECTING, target->getName().c_str());
  strncpy(devName, target->getName().c_str(), sizeof(devName) - 1);
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCB, false);
    client->setConnectionParams(6, 12, 0, 200);   // 7.5..15 ms interval: smooth pointer
    client->setConnectTimeout(5000);
  }
  if (!client->connect(target)) return false;
  // HID devices require an encrypted link; this pairs on first use and bonds
  if (!client->secureConnection()) Serial.println("[bt] secureConnection failed (trying anyway)");
  NimBLERemoteService *svc = client->getService(HID_SVC);
  if (!svc) return false;

  // Report map -> mouse layout
  layout = MouseLayout();
  if (NimBLERemoteCharacteristic *map = svc->getCharacteristic(REPORT_MAP)) {
    NimBLEAttValue v = map->readValue();
    if (hid_parse_mouse(v.data(), v.size(), layout))
      Serial.printf("[bt] layout id=%d x=%d/%d y=%d/%d wheel=%d\n", layout.reportId, layout.xOff, layout.xSize, layout.yOff, layout.ySize, layout.hasWheel);
  }

  // Subscribe to the input report that carries the mouse data
  int subscribed = 0;
  for (NimBLERemoteCharacteristic *c : svc->getCharacteristics(true)) {
    if (!c->canNotify()) continue;
    bool use = false;
    if (c->getUUID() == REPORT) {
      if (NimBLERemoteDescriptor *ref = c->getDescriptor(REPORT_REF)) {
        NimBLEAttValue r = ref->readValue();   // [report id, type 1 = input]
        if (r.size() >= 2 && r.data()[1] == 1) use = !layout.valid || r.data()[0] == layout.reportId;
      } else
        use = true;
    } else if (c->getUUID() == BOOT_MOUSE_IN && !layout.valid)
      use = true;
    if (use && c->subscribe(true, onReport)) subscribed++;
  }
  if (!subscribed) return false;
  connected = true;
  input::setMouseState(input::MOUSE_CONNECTED, devName);
  Serial.printf("[bt] mouse ready: %s (%d report(s))\n", devName, subscribed);
  return true;
}

static void task(void *) {
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCB, false);
  scan->setActiveScan(true);
  scan->setInterval(60);
  scan->setWindow(40);
  for (;;) {
    if (forgetReq) {
      forgetReq = false;
      if (client && client->isConnected()) client->disconnect();
      NimBLEDevice::deleteAllBonds();
      devName[0] = 0;
    }
    if (connectNow) {
      connectNow = false;
      if (!setupMouse()) {
        Serial.println("[bt] connection failed");
        if (client && client->isConnected()) client->disconnect();
        input::setMouseState(input::MOUSE_SEARCHING);
        delay(1000);
      }
      scan->clearResults();
    }
    if (!connected && !connectNow && !scan->isScanning()) {
      input::setMouseState(input::MOUSE_SEARCHING);
      scan->start(0, false, true);   // 0 = scan until a mouse is found
    }
    delay(200);
  }
}

bool begin() {
  NimBLEDevice::init("RetroDesk");
  NimBLEDevice::setSecurityAuth(true, false, true);   // bonding, no MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  blekbd::prepare();   // the StreamPad keyboard service must exist before any scan or connection
  input::setMouseState(input::MOUSE_SEARCHING);
  // Runs on core 0; the desktop runs on core 1
  return xTaskCreatePinnedToCore(task, "blemouse", 6144, nullptr, 2, nullptr, 0) == pdPASS;
}

void forget() { forgetReq = true; }
bool isConnected() { return connected; }
const char *name() { return devName; }
uint32_t reportCount() { return reports; }

}  // namespace blemouse
#endif
