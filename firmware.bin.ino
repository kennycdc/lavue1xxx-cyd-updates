// LaVue1821_guest_display_ota.ino
// OTA VERSION of LaVue1821_guest_display_font.ino - same approved
// display, now with 6 tabs in 2 rows of 3, each tab its own colour,
// plus cloud-pull updates from GitHub, so you can change the
// text from anywhere without a USB cable.
//
// Tabs 0-3 are live: Welcome, WiFi, Where to Eat, Recreation.
// Tabs 4-5 are placeholders ("Soon") - rename them in TAB_NAMES
// below and add their page in showTab() when you decide what
// they should be.
//
// AUTO-SCROLL: every tab scrolls itself when its content is
// longer than the screen. The heading stays fixed and the list
// slides up slowly, pauses at the bottom, then loops back to
// the top. Tabs whose content fits do not move. Right now the
// Eat tab (15 places) is the one that scrolls.
//
// HOW IT UPDATES ITSELF
//   On boot, and every 6 hours after that, the CYD asks GitHub for
//   version.txt. If the number there is HIGHER than FW_VERSION below,
//   it downloads firmware.bin, installs it and reboots by itself.
//   The screen goes dark for a moment during the update and comes
//   back on its own. Nothing to do on site.
//
//   GitHub repo: kennycdc / lavue1xxx-cyd-updates  (branch: main)
//   version.txt  -> https://raw.githubusercontent.com/kennycdc/lavue1xxx-cyd-updates/main/version.txt
//   firmware.bin -> https://raw.githubusercontent.com/kennycdc/lavue1xxx-cyd-updates/main/firmware.bin
//   The repo name is part of those links. The README text is not -
//   changing the README changes nothing. If you ever rename the repo,
//   these two links must be changed to match, and the sketch reflashed.
//
// TO PUBLISH AN UPDATE (after this version is flashed once by USB)
//   1. Edit the text in this sketch (restaurants, recreation rates, welcome lines, WiFi).
//   2. Bump FW_VERSION below (1.0 -> 1.1, then 1.2, and so on).
//   3. In Arduino IDE: Sketch -> Export Compiled Binary.
//      Rename the .bin file in the sketch folder to firmware.bin.
//   4. On GitHub, upload the new firmware.bin (replace the old one)
//      and edit version.txt so it contains just the new number.
//   5. Wait. The CYD picks it up within 6 hours, or on its next reboot.
//
// FIRST TIME ONLY: flash this sketch by USB, exactly like the others.
// It uses your CORRECTED User_Setup.h (ILI9341_2_DRIVER, DC 2, RST -1).
// Do NOT use the v3/v4 in-sketch config with this sketch.
// Libraries needed: TFT_eSPI, XPT2046_Touchscreen (Paul Stoffregen).
// WiFi, HTTPClient and HTTPUpdate are built into the ESP32 core.
//
// Touch: XPT2046, SCK 25, MOSI 32, MISO 39, CS 33, IRQ 36.
// Resistive touch needs pressure - press firmly with a fingernail.
// Calibration values below are a starting point for this board.
// If a tab taps the wrong one, watch Serial Monitor for the
// "Touch raw" line and tell me the numbers - I will fix the mapping.
// Fallback: tapping anywhere in the main area goes to the next tab,
// and the screen auto-rotates every 30 seconds with no touch,
// so guests still see the WiFi QR even if touch is off.

#include <SPI.h>
#include <TFT_eSPI.h>
#include "Free_Fonts.h"  // FreeSans fonts, built into TFT_eSPI
#include "qrcode.h"
#include <XPT2046_Touchscreen.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>

TFT_eSPI tft = TFT_eSPI();

// ---------- WIFI - change these two lines ----------
// This is the network the CYD itself connects to, AND the network
// shown in the guest QR. They are the same network at the moment.
// !!! Put your REAL password below before uploading. !!!
const char* WIFI_SSID     = "TPLINK396_2.4G";
const char* WIFI_PASSWORD = "jk002121";
const char* WIFI_AUTH     = "WPA";
// --------------------------------------------------

// ---------- OTA UPDATES - the two GitHub links ----------
// Bump FW_VERSION every time you publish a new build, and put the
// same number in version.txt on GitHub. The CYD updates itself
// only when the number on GitHub is HIGHER than this one.
const char* FW_VERSION = "1.0";
const char* VERSION_URL  = "https://raw.githubusercontent.com/kennycdc/lavue1xxx-cyd-updates/main/version.txt";
const char* FIRMWARE_URL = "https://raw.githubusercontent.com/kennycdc/lavue1xxx-cyd-updates/main/firmware.bin";
const unsigned long OTA_CHECK_MS = 6UL * 60UL * 60UL * 1000UL;  // every 6 hours
unsigned long lastOtaCheck = 0;  // 0 = not checked yet since boot
// --------------------------------------------------------

// ---------- WHERE TO EAT - edit these lists ----------
// Popular eateries within about 2 km of SMDC Wind Residences,
// Tagaytay (researched 2 Dec 2026). The first 8 are the original
// list; the rest were added from that search.
// Keep names short so they fit inside the 2mm side borders.
const char* EAT_NAMES[] = {
  "Krav Cafe",
  "Samgyupsalamat",
  "Jiang Nan Hotpot",
  "Pizza Hut",
  "Balinsasayaw",
  "Charito - Bag of Beans",
  "Starbucks Coffee",
  "Viking Buffet",
  "Leslie's Restaurant",
  "Balay Dako",
  "Mushroomburger",
  "Bulalo Point",
  "Lawa Cafe",
  "Gerry's Grill",
  "Josephine Restaurant"
};
const char* EAT_NOTES[] = {
  "Coffee, Tower 5, 9am-9pm",
  "Korean BBQ, in Wind Residences",
  "Hotpot, Tower 4",
  "Pizza, Tower 3",
  "Alfresco, Taal view",
  "Filipino, Aguinaldo Hwy",
  "Coffee, Taal view",
  "Buffet, across the road",
  "Bulalo, Filipino",
  "Filipino, Taal view",
  "Mushroom burgers, 7am-10pm",
  "Bulalo, grill",
  "Cafe, across the road",
  "Filipino grill, across road",
  "Filipino, near Sky Ranch"
};
// Number of places - counted automatically, so just add or remove
// one line in each list above and nothing else needs changing.
const int EAT_COUNT = sizeof(EAT_NAMES) / sizeof(EAT_NAMES[0]);
// -----------------------------------------------------

// ---------- RECREATION - edit these lists ----------
// Amenity rates, as given by Kenny (2 Dec 2026). Same pattern
// as the Eat lists: add or remove one line in each list.
const char* REC_NAMES[] = {
  "Pool Usage",
  "Badminton Court",
  "Table Tennis",
  "Darts",
  "Basketball Court",
  "Pool Table"
};
const char* REC_NOTES[] = {
  "Php50 / pax",
  "Php50 / hr",
  "Php50 / hr",
  "Php50 / hr",
  "FREE to use",
  "Php50 / hr"
};
const int REC_COUNT = sizeof(REC_NAMES) / sizeof(REC_NAMES[0]);
// ---------------------------------------------------

char payload[128];
int currentTab = 0;              // 0 Welcome, 1 WiFi, 2 Eat, 3-5 Soon
int qrBottomY = 0;
unsigned long lastActivity = 0;
const unsigned long AUTO_MS = 30000;   // auto-rotate after 30s, 0 = off

// ---------- AUTO-SCROLL ----------
// Every tab's content sets scrollMax when it draws: 0 if the
// content fits the screen, more if it is too long. loop() then
// slides the active tab's content up 1px at a time, pauses at
// the bottom, and loops back to the top. The heading stays fixed.
int scrollY = 0;                       // current scroll offset
int scrollMax = 0;                     // 0 = content fits, no scroll
unsigned long lastScrollStep = 0;
unsigned long scrollHoldUntil = 0;
const unsigned long SCROLL_STEP_MS = 80;    // 1px per step
const unsigned long SCROLL_HOLD_MS = 2500;  // pause at top and bottom
// ---------------------------------

// Touch - VSPI bus, separate from the display HSPI bus
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(33, 36);  // CS 33, IRQ 36

// Touch calibration - starting values for the CYD, portrait.
// X is mirrored on this board. Adjust only if taps land wrong.
#define TOUCH_MIN_X 200
#define TOUCH_MAX_X 3850
#define TOUCH_MIN_Y 380
#define TOUCH_MAX_Y 3950

// 6 tabs in 2 rows of 3. Tab 3 is Recreation; tabs 4-5 are
// placeholders - rename them here when you decide what they
// should be, and add their page in showTab(). Each tab has its
// own colour; the active tab is filled with it, the others are
// dark grey with a strip of it.
const char* TAB_NAMES[6] = {"Welcome", "WiFi", "Eat", "Recreation", "Soon", "Soon"};
const uint16_t TAB_COLORS[6] = {
  TFT_DARKCYAN, TFT_BLUE, TFT_ORANGE,
  TFT_PURPLE, TFT_DARKGREEN, TFT_RED
};
const uint16_t TAB_TEXT_COLORS[6] = {
  TFT_WHITE, TFT_WHITE, TFT_BLACK,
  TFT_WHITE, TFT_WHITE, TFT_WHITE
};

void drawTabBar() {
  for (int i = 0; i < 6; i++) {
    int x = (i % 3) * 80;
    int y = 240 + (i / 3) * 40;  // row 0: y 240-279, row 1: y 280-319
    if (i == currentTab) {
      tft.fillRect(x, y, 80, 40, TAB_COLORS[i]);
      tft.setTextColor(TAB_TEXT_COLORS[i], TAB_COLORS[i]);
    } else {
      tft.fillRect(x, y, 80, 40, TFT_DARKGREY);
      tft.fillRect(x, y, 80, 4, TAB_COLORS[i]);  // strip of its colour
      tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
    }
    tft.setTextFont(1);  // built-in 8px font - "Welcome" fits the 80px tab
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(TAB_NAMES[i], x + 40, y + 20);
  }
  tft.setTextFont(1);  // back to the built-in font for everything else
}

void showWelcome() {
  scrollMax = 0;  // content fits the screen, no scroll
  tft.fillRect(0, 0, 240, 240, TFT_BLACK);
  tft.setTextFont(1);  // make sure we start on the built-in font
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);

  tft.setTextSize(1);
  tft.setFreeFont(FSS9);  // FreeSans 9pt, regular (not bold)
  tft.drawString("Welcome to", 120, 20);
  tft.setFreeFont(FSSB12);  // FreeSansBold 12pt for the title - stays bold, smaller
  tft.drawString("La Vue 1821", 120, 52);
  tft.setTextFont(1);  // back to built-in for the lines below
  tft.setTextSize(1);
  tft.drawString("SMDC Wind Residences", 120, 78);
  tft.drawString("Tagaytay - Taal Lake View", 120, 92);

  tft.drawLine(20, 104, 220, 104, TFT_WHITE);

  tft.setTextSize(1);
  tft.setTextFont(1);  // built-in 8px font - smaller, no overlap
  tft.drawString("1 Bedroom - *4 Guests", 120, 122);
  tft.drawString("Balcony - Taal View", 120, 143);
  tft.drawString("WiFi - Netflix", 120, 164);
  tft.drawString("Kitchen - Free Water", 120, 185);
  tft.drawString("5.0 - 30 reviews", 120, 206);
  tft.drawString("Superhost", 120, 227);
  tft.setTextFont(1);  // back to built-in
}

void drawQR(esp_qrcode_handle_t qrcode) {
  int qrSize = esp_qrcode_get_size(qrcode);
  int quiet  = 4;
  int total  = qrSize + quiet * 2;
  // Pick the biggest scale that fits above the two tab rows:
  // the QR must end by y=212 so the SSID + password lines fit below it.
  int scale = 5;
  if (total * scale > 182) scale = 4;
  if (total * scale > 182) scale = 3;
  int qrPx = total * scale;
  int x0 = (240 - qrPx) / 2;
  int y0 = 30;

  Serial.print("QR size: ");
  Serial.println(qrSize);

  tft.fillRect(x0, y0, qrPx, qrPx, TFT_WHITE);
  for (int y = 0; y < qrSize; y++) {
    for (int x = 0; x < qrSize; x++) {
      if (esp_qrcode_get_module(qrcode, x, y)) {
        tft.fillRect(x0 + (x + quiet) * scale,
                     y0 + (y + quiet) * scale,
                     scale, scale, TFT_BLACK);
      }
    }
  }
  qrBottomY = y0 + qrPx;
  Serial.println("QR drawn");
}

void showWiFi() {
  scrollMax = 0;  // content fits the screen, no scroll
  tft.fillRect(0, 0, 240, 240, TFT_BLACK);
  tft.setTextFont(1);  // make sure we start on the built-in font
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setFreeFont(FSS12);  // FreeSans 12pt, regular - for the heading
  tft.setTextDatum(MC_DATUM);
  tft.drawString("Scan to join WiFi", 120, 12);
  tft.setTextFont(1);  // back to built-in for the SSID / password lines

  snprintf(payload, sizeof(payload),
           "WIFI:T:%s;S:%s;P:%s;H:false;;",
           WIFI_AUTH, WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Payload: ");
  Serial.println(payload);

  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = drawQR;
  cfg.max_qrcode_version = 10;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  esp_err_t err = esp_qrcode_generate(&cfg, payload);
  Serial.print("Generate result: ");
  Serial.println((int)err);

  if (err != ESP_OK) {
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawString("QR FAILED", 120, 140);
    return;
  }

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(String("SSID: ") + WIFI_SSID, 120, qrBottomY + 10);
  tft.drawString(String("Pass: ") + WIFI_PASSWORD, 120, qrBottomY + 24);
}

void showEat() {
  // How far the list can scroll: the last note must be able to
  // reach y=232 (just above the tab rows). 0 if it all fits.
  int listBottom = 46 + (EAT_COUNT - 1) * 25 + 12;
  scrollMax = listBottom > 232 ? listBottom - 232 : 0;

  tft.fillRect(0, 0, 240, 240, TFT_BLACK);
  tft.setTextFont(1);  // make sure we start on the built-in font
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);
  tft.setFreeFont(FSS12);  // FreeSans 12pt, regular - for the heading
  tft.drawString("Where to Eat", 120, 14);
  tft.setTextFont(1);  // back to built-in for the restaurant lines
  tft.setTextSize(1);
  tft.drawString("In & near Wind Residences", 120, 30);

  // The heading above stays fixed; only the list scrolls.
  // Lines outside y 42-232 are skipped so they never overwrite
  // the heading or the tab rows.
  for (int i = 0; i < EAT_COUNT; i++) {
    int y = 46 + i * 25 - scrollY;
    if (y >= 42 && y <= 232) {
      tft.setTextSize(1);
      tft.setTextFont(1);  // built-in 8px font - smaller, no overlap with the note
      tft.setTextDatum(ML_DATUM);
      tft.drawString(EAT_NAMES[i], 12, y);
    }
    if (y + 12 >= 42 && y + 12 <= 232) {
      tft.setTextFont(1);  // built-in for the note
      tft.setTextSize(1);
      tft.setTextDatum(ML_DATUM);
      tft.drawString(EAT_NOTES[i], 12, y + 12);
    }
  }
}

// Recreation tab: amenity rates. Same list pattern as Eat, so
// it scrolls itself too if the list ever grows too long.
void showRecreation() {
  int listBottom = 46 + (REC_COUNT - 1) * 25 + 12;
  scrollMax = listBottom > 232 ? listBottom - 232 : 0;

  tft.fillRect(0, 0, 240, 240, TFT_BLACK);
  tft.setTextFont(1);  // make sure we start on the built-in font
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);
  tft.setFreeFont(FSS12);  // FreeSans 12pt, regular - for the heading
  tft.drawString("Recreation", 120, 14);
  tft.setTextFont(1);  // back to built-in for the lines below
  tft.setTextSize(1);
  tft.drawString("Wind Residences amenities", 120, 30);

  for (int i = 0; i < REC_COUNT; i++) {
    int y = 46 + i * 25 - scrollY;
    if (y >= 42 && y <= 232) {
      tft.setTextSize(1);
      tft.setTextFont(1);  // built-in 8px font - smaller, no overlap with the rate
      tft.setTextDatum(ML_DATUM);
      tft.drawString(REC_NAMES[i], 12, y);
    }
    if (y + 12 >= 42 && y + 12 <= 232) {
      tft.setTextFont(1);  // built-in for the rate
      tft.setTextSize(1);
      tft.setTextDatum(ML_DATUM);
      tft.drawString(REC_NOTES[i], 12, y + 12);
    }
  }
}

// Placeholder page for tabs 4-5 until you decide what they hold.
// Rename the tab in TAB_NAMES and replace this with its own page.
void showSoon() {
  scrollMax = 0;  // content fits the screen, no scroll
  tft.fillRect(0, 0, 240, 240, TFT_BLACK);
  tft.setTextFont(1);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextSize(1);
  tft.setFreeFont(FSS12);
  tft.drawString("Coming soon", 120, 100);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setFreeFont(FSS9);
  tft.drawString("More tabs will appear here.", 120, 130);
  tft.setTextFont(1);
}

// Draw just the active tab's content (no tab bar, no timers).
// Used both when switching tabs and on every auto-scroll step.
void drawContent(int tab) {
  if (tab == 0) showWelcome();
  else if (tab == 1) showWiFi();
  else if (tab == 2) showEat();
  else if (tab == 3) showRecreation();
  else showSoon();  // tabs 4-5: placeholders for now
}

void showTab(int tab) {
  currentTab = tab;
  scrollY = 0;                              // back to the top
  scrollHoldUntil = millis() + 1500;        // let guests read the top first
  drawContent(tab);
  drawTabBar();
  lastActivity = millis();
}

// Ask GitHub for version.txt. If the number there is higher than
// FW_VERSION, download firmware.bin and reboot into it.
// If WiFi is down, or the numbers match, or anything fails, it
// just returns and the display carries on as normal.
void checkForUpdate() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("OTA: no WiFi, skipping check");
    return;
  }
  Serial.println("OTA: checking version...");
  HTTPClient http;
  http.begin(VERSION_URL);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.print("OTA: version check failed, HTTP ");
    Serial.println(code);
    http.end();
    return;
  }
  String latest = http.getString();
  latest.trim();
  http.end();
  Serial.print("OTA: mine=");
  Serial.print(FW_VERSION);
  Serial.print(" latest=");
  Serial.println(latest);
  if (latest.toFloat() <= String(FW_VERSION).toFloat()) {
    Serial.println("OTA: already up to date");
    return;
  }

  // New version found - tell the screen, then download it.
  Serial.print("OTA: updating to v");
  Serial.println(latest);
  tft.fillScreen(TFT_BLACK);
  tft.setTextFont(1);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.drawString("Updating...", 120, 140);
  tft.drawString(String("v") + latest, 120, 170);

  WiFiClientSecure client;
  client.setInsecure();  // GitHub raw uses HTTPS; skip cert check
  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(true);
  t_httpUpdate_return ret = httpUpdate.update(client, FIRMWARE_URL);
  if (ret != HTTP_UPDATE_OK) {
    // Update failed - show the error on Serial and go back to the display.
    Serial.print("OTA: update failed, error ");
    Serial.print(httpUpdate.getLastError());
    Serial.print(" ");
    Serial.println(httpUpdate.getLastErrorString());
    showTab(currentTab);
  }
  // On success the CYD reboots by itself into the new version.
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("La Vue 1821 guest display starting...");
  Serial.print("Firmware version: ");
  Serial.println(FW_VERSION);

  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);

  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  Serial.println("TFT init done");

  touchSPI.begin(25, 39, 32, 33);  // SCK, MISO, MOSI, CS
  ts.begin(touchSPI);
  ts.setRotation(1);
  Serial.println("Touch init done");

  showTab(0);  // start on Welcome - display works even without WiFi

  // Start connecting in the background. The display already works;
  // the update check in loop() runs once WiFi is up.
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("WiFi connecting...");
}

void loop() {
  if (ts.touched()) {
    TS_Point p = ts.getPoint();
    // Map raw touch to screen pixels. X is mirrored on the CYD.
    int sx = map(p.x, TOUCH_MAX_X, TOUCH_MIN_X, 0, 240);
    int sy = map(p.y, TOUCH_MIN_Y, TOUCH_MAX_Y, 0, 320);
    sx = constrain(sx, 0, 239);
    sy = constrain(sy, 0, 319);
    Serial.print("Touch raw x=");
    Serial.print(p.x);
    Serial.print(" y=");
    Serial.print(p.y);
    Serial.print(" -> screen x=");
    Serial.print(sx);
    Serial.print(" y=");
    Serial.println(sy);

    if (sy >= 240 && sy < 280) {
      // Tapped a tab in the top row (0-2)
      int tab = sx / 80;
      if (tab != currentTab) showTab(tab);
      else lastActivity = millis();
    } else if (sy >= 280) {
      // Tapped a tab in the bottom row (3-5)
      int tab = 3 + sx / 80;
      if (tab != currentTab) showTab(tab);
      else lastActivity = millis();
    } else {
      // Tapped the main area - go to the next tab
      showTab((currentTab + 1) % 6);
    }
    delay(300);  // debounce
  }

  if (AUTO_MS > 0 && millis() - lastActivity > AUTO_MS) {
    showTab((currentTab + 1) % 6);
  }

  // Auto-scroll: if the active tab's content is longer than the
  // screen (scrollMax > 0), slide it up 1px at a time, pause at
  // the bottom, then loop back to the top. Tabs that fit do not move.
  if (scrollMax > 0 && millis() >= scrollHoldUntil &&
      millis() - lastScrollStep >= SCROLL_STEP_MS) {
    lastScrollStep = millis();
    if (scrollY < scrollMax) {
      scrollY++;
    } else {
      scrollY = 0;
      scrollHoldUntil = millis() + SCROLL_HOLD_MS;
    }
    drawContent(currentTab);
  }

  // Update check: once after WiFi connects, then every 6 hours.
  if (WiFi.status() == WL_CONNECTED &&
      (lastOtaCheck == 0 || millis() - lastOtaCheck >= OTA_CHECK_MS)) {
    lastOtaCheck = millis();
    checkForUpdate();
  }

  delay(50);
}
