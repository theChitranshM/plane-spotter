// Copy this file to config.h (same folder) and fill it in. config.h is gitignored, so your Wi-Fi never gets committed.
#pragma once
#define WIFI_SSID "your wifi name"
#define WIFI_PASS "your wifi password"
const int RANGE_NM = 25;   // radar radius in nautical miles. adsb.lol allows up to 250

// Location: the board has no GPS, so by default it finds itself from its internet connection at boot
// (city level, usually within a few km) and remembers the last fix. To pin an exact spot instead, uncomment:
// #define FIXED_LAT 49.2827
// #define FIXED_LON -123.1207
// #define FIXED_NAME "MY DESK"
