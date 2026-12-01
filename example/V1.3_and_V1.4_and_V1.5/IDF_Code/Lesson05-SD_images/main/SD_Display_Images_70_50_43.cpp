#include "LovyanGFX_Driver.h"

#include <Wire.h>
#include <SPI.h>
#include <FS.h>
#include <SD.h>
#include <esp_attr.h>

#define LCD_H_RES 800
#define LCD_V_RES 480

#define SD_MOSI 6
#define SD_MISO 4
#define SD_SCK  5
#define SD_CS   0

#define DISPLAY_HOLD_MS     5000

const char* IMAGE_FILES[] = {
  "/1.bmp",
  "/2.bmp",
  "/3.bmp",
  "/4.bmp",
  "/5.bmp"
};

#define IMAGE_COUNT (sizeof(IMAGE_FILES) / sizeof(IMAGE_FILES[0]))
#define IMAGE_PIXEL_BYTES ((size_t)LCD_H_RES * LCD_V_RES * 3)
#define IMAGE_ROW_BYTES ((size_t)LCD_H_RES * 3)

static constexpr uint8_t kUiRotation = 0;
static constexpr uint8_t kImageRotation = 2;

SPIClass SD_SPI = SPIClass(FSPI);
LGFX gfx;
static LGFX_Sprite imageFrame(&gfx);

static DRAM_ATTR uint8_t imageRowBuffer[IMAGE_ROW_BYTES];
static int showIdx = 0;
static bool sdReady = false;

static void show_text(const char* text, uint16_t color = TFT_RED) {
  gfx.setRotation(kUiRotation);
  gfx.beginBackBufferDraw();
  gfx.startWrite();
  gfx.fillScreen(TFT_BLACK);
  gfx.setTextSize(3);
  gfx.setTextColor(color);
  gfx.setCursor((LCD_H_RES - gfx.textWidth(text)) / 2, LCD_V_RES / 2 - 15);
  gfx.print(text);
  gfx.endWrite();
  gfx.commitBackBuffer();
}

static bool displayImage(int imageIdx) {
  File f = SD.open(IMAGE_FILES[imageIdx], "r");
  if (!f) {
    Serial.printf("Failed to open file: %s\n", IMAGE_FILES[imageIdx]);
    return false;
  }

  size_t fileSize = f.size();
  if (fileSize < 54 || fileSize < (54 + IMAGE_PIXEL_BYTES)) {
    Serial.println("Invalid BMP file size");
    f.close();
    return false;
  }

  if (!f.seek(54)) {
    Serial.println("Failed to seek to BMP image data");
    f.close();
    return false;
  }

  uint8_t* backBuffer = gfx._bus_instance.getBackBuffer();
  if (!backBuffer) {
    Serial.println("LCD back buffer is unavailable");
    f.close();
    return false;
  }

  imageFrame.setColorDepth(16);
  imageFrame.setBuffer(backBuffer, LCD_H_RES, LCD_V_RES, 16);
  imageFrame.setRotation(kImageRotation);
  imageFrame.fillScreen(TFT_BLACK);

  for (int row = 0; row < LCD_V_RES; ++row) {
    if (f.read(imageRowBuffer, IMAGE_ROW_BYTES) != IMAGE_ROW_BYTES) {
      Serial.printf("Error reading image row %d from %s\n", row, IMAGE_FILES[imageIdx]);
      f.close();
      return false;
    }
    imageFrame.pushImage(0, row, LCD_H_RES, 1, (lgfx::rgb888_t*)imageRowBuffer);
  }

  f.close();
  gfx.commitBackBuffer();
  return true;
}

static void listDir(fs::FS& fs, const char* dirname, uint8_t levels) {
  Serial.printf("Listing directory: %s\n", dirname);
  File root = fs.open(dirname);
  if (!root) {
    Serial.println("Failed to open directory");
    return;
  }
  if (!root.isDirectory()) {
    Serial.println("Not a directory");
    return;
  }
  File file = root.openNextFile();
  while (file) {
    if (file.isDirectory()) {
      Serial.print("  DIR : ");
      Serial.println(file.name());
      if (levels) {
        listDir(fs, file.name(), levels - 1);
      }
    } else {
      Serial.print("  FILE: ");
      Serial.print(file.name());
      Serial.print("  SIZE: ");
      Serial.println(file.size());
    }
    file = root.openNextFile();
  }
}

static bool SD_init(void) {
  SD_SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, SD_SPI, 40000000)) {
    Serial.println("SD mount failed");
    SD_SPI.end();
    return false;
  }
  Serial.printf("SD mounted, size %lluMB\n", SD.cardSize() / (1024 * 1024));
  listDir(SD, "/", 2);
  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n----- Starting setup -----");

  gfx.init();
  gfx.setRotation(kUiRotation);
  gfx.fillScreen(TFT_BLACK);
  delay(500);

  Wire.begin(15, 16);
  delay(50);
  Wire.beginTransmission(0x30);
  Wire.write(0);
  Wire.endTransmission();

  sdReady = SD_init();
  if (sdReady) {
    Serial.println("SD Card initialization succeeded");
    show_text("SD Card OK", TFT_GREEN);
    delay(1000);
  } else {
    Serial.println("SD Card initialization failed");
    show_text("SD Card Failed", TFT_RED);
  }

  Serial.println("----- Setup done -----");
}

void loop() {
  if (!sdReady) {
    delay(2000);
    return;
  }

  Serial.printf("Presenting image %d: %s\n", showIdx + 1, IMAGE_FILES[showIdx]);
  if (displayImage(showIdx)) {
    showIdx = (showIdx + 1) % IMAGE_COUNT;
    delay(DISPLAY_HOLD_MS);
  } else {
    show_text("Image read failed", TFT_RED);
    delay(2000);
  }
}
