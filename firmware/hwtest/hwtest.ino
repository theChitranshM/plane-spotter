// plane spotter hardware check. Flash this first: the screen goes red, green, blue, white, the led follows,
// and BOOT turns everything white while held. Serial 115200 says what it sees. Needs only GFX Library for Arduino + Adafruit NeoPixel.
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>
Arduino_DataBus *bus = new Arduino_ESP32SPI(15, 14, 7, 6, GFX_NOT_DEFINED);
Arduino_GFX *gfx = new Arduino_ST7789(bus, 21, 1, true, 172, 320, 34, 0, 34, 0);
Adafruit_NeoPixel led(1, 8, NEO_GRB + NEO_KHZ800);
const uint16_t cols[] = {0xF800, 0x07E0, 0x001F, 0xFFFF};
void setup() {
  Serial.begin(115200);
  pinMode(9, INPUT_PULLUP); pinMode(22, OUTPUT); digitalWrite(22, HIGH);
  led.begin(); led.setBrightness(120);
  Serial.println(gfx->begin() ? "screen OK" : "screen did not start");
}
void loop() {
  static int i = 0; bool b = digitalRead(9) == LOW;
  uint16_t c = b ? 0xFFFF : cols[i++ % 4];
  gfx->fillScreen(c); gfx->setTextColor(0x0000); gfx->setTextSize(3); gfx->setCursor(20, 70); gfx->print(b ? "BOOT DOWN" : "HELLO PLANES");
  led.setPixelColor(0, b ? led.Color(255, 255, 255) : led.Color((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3)); led.show();
  Serial.printf("colour %d  boot=%d\n", i % 4, b);
  delay(700);
}
