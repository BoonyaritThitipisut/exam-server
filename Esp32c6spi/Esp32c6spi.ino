#include <SPI.h>
#include <Font.h>
#include "KeyboardUI.h"
#include <Preferences.h> // ไลบรารีสำหรับบันทึกข้อมูลลง Flash
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h> // อย่าลืม #include ไว้ด้านบนสุดของไฟล์ด้วยนะครับ

// ใส่ชื่อและรหัสผ่าน WiFi ของเครือข่ายที่ใช้งาน
const char* ssid = "YOUR_WIFI_SSID";
const char* password_wifi = "YOUR_WIFI_PASSWORD";


// ==========================================
// 📦 โครงสร้างข้อมูลสำหรับเก็บข้อสอบ
// ==========================================
struct ChoiceData {
    int id;
    String text;
};

struct QuestionData {
    int id;
    String type;
    String text;
    ChoiceData choices[4]; // รองรับสูงสุด 4 ตัวเลือก (ก, ข, ค, ง)
    int numChoices;
};

QuestionData examQuestions[50]; // จองพื้นที่ไว้เก็บข้อสอบ (สมมติสูงสุด 50 ข้อ)
int totalQuestionsLoaded = 0;   // จำนวนข้อสอบที่โหลดมาได้จริง
int currentQuestionIndex = 0;   // ข้อที่นักศึกษากำลังทำอยู่ (เริ่มที่ index 0)

int userAnswers[50]; // เก็บสถานะการเลือกช้อยส์ (0=ก, 1=ข, 2=ค, 3=ง, -1=ยังไม่ได้ทำ)

int currentExamId = 0; // เก็บ ID ของวิชาที่เลือกสอบอยู่ ณ ตอนนั้น
// ==========================================
// 1.2 ตัวแปรฝั่ง UI หน้าจอ (ผูกกับระบบสัมผัสของคุณ)
// ==========================================
int activeField = 0;          // 0 = หน้าปกติ, 1 = ช่องกรอก ID, 2 = ช่องกรอก Password
int touchX = 0;               // พิกัด X ที่นิ้วกดลงบนจอ
int touchY = 0;               // พิกัด Y ที่นิ้วกดลงบนจอ
String studentIdText = "";     // ข้อความรหัสนักศึกษาที่พิมค้างไว้
String passwordText = "";      // ข้อความรหัสผ่านที่พิมค้างไว้
String usernameText = "";

Preferences preferences;  // สร้างออบเจกต์สำหรับใช้งาน
// =========================
// GUI BUTTON
// =========================
struct GuiButton {
  int x;
  int y;
  int w;
  int h;
  uint16_t fillColor;
  uint16_t borderColor;
  uint16_t textColor;
  const char *label;
  bool pressed;
};

int currentScreen = 0;       // 0 = หน้า Login, 1 = หน้าเลือกข้อสอบ, 2 = หน้าทำข้อสอบ
String jwtToken = "";         // เอาไว้เก็บ Token ที่ได้ตอนล็อกอินสำเร็จ

// โครงสร้างข้อมูลสำหรับเก็บรายละเอียดข้อสอบแต่ละวิชา
struct Exam {
  int id;
  String name;
  String description;
  int duration;
};

Exam examList[5];             // รองรับการแสดงผลบนหน้าจอชั่วคราว 5 วิชา (ปรับเพิ่มได้)
int totalExams = 0;           // จำนวนวิชาที่ดึงมาได้จริง

// =========================
// XPT2046 command
// =========================
#define READ_X 0xD0
#define READ_Y 0x90

// =========================
// PIN CONFIG
// =========================
#define TFT_SCK 19
#define TFT_MOSI 20
#define TFT_MISO 21
#define TFT_CS 22
#define TFT_DC 2
#define TFT_RST 3
#define TFT_BL 18

// =========================
// Touch pins (XPT2046)
// =========================
#define PIN_TOUCH_CS 5
#define PIN_TOUCH_IRQ 1

// =========================
// DISPLAY SIZE
// =========================
#define TFT_WIDTH 480
#define TFT_HEIGHT 320

#define TOUCH_SPI_SPEED 2000000
#define TFT_SPI_SPEED 40000000

// =========================
// TOUCH CALIBRATION
// ปรับตามจอจริงภายหลัง
// =========================
#define TS_X_MIN 250
#define TS_X_MAX 3800
#define TS_Y_MIN 250
#define TS_Y_MAX 3800

// ถ้าพิกัดกลับด้าน ให้ปรับ 3 ตัวนี้
bool touchSwapXY = false;
bool touchInvertX = false;
bool touchInvertY = false;

// -------------------------
// Basic pin helpers
// -------------------------
inline void csHigh() { digitalWrite(TFT_CS, HIGH); }
inline void csLow() { digitalWrite(TFT_CS, LOW); }
inline void dcHigh() { digitalWrite(TFT_DC, HIGH); }
inline void dcLow() { digitalWrite(TFT_DC, LOW); }

// -------------------------
// Low-level write
// -------------------------
void writeCommand(uint8_t cmd) {
  csLow();
  dcLow();
  SPI.write(cmd);
  csHigh();
}

void writeData(uint8_t data) {
  csLow();
  dcHigh();
  SPI.write(data);
  csHigh();
}

void writeDataBuffer(const uint8_t *data, size_t len) {
  csLow();
  dcHigh();
  SPI.writeBytes(data, len);
  csHigh();
}

// -------------------------
// Reset
// -------------------------
void tftReset() {
  digitalWrite(TFT_RST, HIGH);
  delay(20);
  digitalWrite(TFT_RST, LOW);
  delay(20);
  digitalWrite(TFT_RST, HIGH);
  delay(150);
}

// -------------------------
// ILI9488 init
// -------------------------
void ili9488Init() {
  tftReset();

  writeCommand(0x01);
  delay(120);

  writeCommand(0x11);
  delay(120);

writeCommand(0x36);
  writeData(0x28); // 🟢 เปลี่ยนเป็น 0x28 เพื่อหมุนเป็นแนวนอน (Landscape)
                   // (ถ้าภาพกลับหัว ให้เปลี่ยนเป็น 0xE8 แทน)

  writeCommand(0x3A);
  writeData(0x66); // 18-bit/pixel

  writeCommand(0x20);
  writeCommand(0x13);
  writeCommand(0x29);
  delay(20);
}

// -------------------------
// Set drawing window
// -------------------------
void setAddrWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint8_t data[4];

  writeCommand(0x2A);
  data[0] = x0 >> 8;
  data[1] = x0 & 0xFF;
  data[2] = x1 >> 8;
  data[3] = x1 & 0xFF;
  writeDataBuffer(data, 4);

  writeCommand(0x2B);
  data[0] = y0 >> 8;
  data[1] = y0 & 0xFF;
  data[2] = y1 >> 8;
  data[3] = y1 & 0xFF;
  writeDataBuffer(data, 4);

  writeCommand(0x2C);
}

// -------------------------
// RGB565 -> RGB888-ish
// -------------------------
inline void color565To888(uint16_t c, uint8_t &r, uint8_t &g, uint8_t &b) {
  uint8_t r5 = (c >> 11) & 0x1F;
  uint8_t g6 = (c >> 5) & 0x3F;
  uint8_t b5 = c & 0x1F;

  r = (r5 * 255) / 31;
  g = (g6 * 255) / 63;
  b = (b5 * 255) / 31;
}

// -------------------------
// Draw pixel
// -------------------------
void drawPixel(uint16_t x, uint16_t y, uint16_t color565) {
  if (x >= TFT_WIDTH || y >= TFT_HEIGHT)
    return;

  uint8_t r, g, b;
  color565To888(color565, r, g, b);

  setAddrWindow(x, y, x, y);

  SPI.beginTransaction(SPISettings(TFT_SPI_SPEED, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TOUCH_CS, HIGH);
  csLow();
  dcHigh();
  SPI.write(r);
  SPI.write(g);
  SPI.write(b);
  csHigh();
  SPI.endTransaction();
}

// -------------------------
// Fill rectangle
// -------------------------
void fillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
              uint16_t color565) {
  if (x >= TFT_WIDTH || y >= TFT_HEIGHT)
    return;
  if ((x + w) > TFT_WIDTH)
    w = TFT_WIDTH - x;
  if ((y + h) > TFT_HEIGHT)
    h = TFT_HEIGHT - y;
  if (w == 0 || h == 0)
    return;

  uint8_t r, g, b;
  color565To888(color565, r, g, b);

  setAddrWindow(x, y, x + w - 1, y + h - 1);

  SPI.beginTransaction(SPISettings(TFT_SPI_SPEED, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TOUCH_CS, HIGH);
  csLow();
  dcHigh();

  const size_t PIXELS_PER_CHUNK = 128;
  uint8_t buf[PIXELS_PER_CHUNK * 3];

  for (size_t i = 0; i < PIXELS_PER_CHUNK; i++) {
    buf[i * 3 + 0] = r;
    buf[i * 3 + 1] = g;
    buf[i * 3 + 2] = b;
  }

  uint32_t total = (uint32_t)w * h;

  while (total >= PIXELS_PER_CHUNK) {
    SPI.writeBytes(buf, sizeof(buf));
    total -= PIXELS_PER_CHUNK;
  }

  while (total--) {
    SPI.write(r);
    SPI.write(g);
    SPI.write(b);
  }

  csHigh();
  SPI.endTransaction();
}

// -------------------------
// Fill entire screen
// -------------------------
void fillScreen(uint16_t color565) {
  fillRect(0, 0, TFT_WIDTH, TFT_HEIGHT, color565);
}

// -------------------------
// Simple line/rect
// -------------------------
void drawHLine(uint16_t x, uint16_t y, uint16_t w, uint16_t color565) {
  fillRect(x, y, w, 1, color565);
}

void drawVLine(uint16_t x, uint16_t y, uint16_t h, uint16_t color565) {
  fillRect(x, y, 1, h, color565);
}

void drawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
              uint16_t color565) {
  drawHLine(x, y, w, color565);
  drawHLine(x, y + h - 1, w, color565);
  drawVLine(x, y, h, color565);
  drawVLine(x + w - 1, y, h, color565);
}


// -------------------------
// Touch read
// -------------------------
uint16_t readXPT2046Raw(uint8_t command) {
  uint8_t hi = 0, lo = 0;

  SPI.beginTransaction(SPISettings(TOUCH_SPI_SPEED, MSBFIRST, SPI_MODE0));
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(PIN_TOUCH_CS, LOW);
  delayMicroseconds(2);

  SPI.transfer(command);
  hi = SPI.transfer(0x00);
  lo = SPI.transfer(0x00);

  digitalWrite(PIN_TOUCH_CS, HIGH);
  SPI.endTransaction();

  uint16_t value = ((hi << 8) | lo) >> 3;
  return value & 0x0FFF;
}

uint16_t readXPT2046Avg(uint8_t command, uint8_t samples = 8) {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < samples; i++) {
    sum += readXPT2046Raw(command);
    delayMicroseconds(50);
  }
  return sum / samples;
}

bool touchPressed() { return digitalRead(PIN_TOUCH_IRQ) == LOW; }

// =========================
// COLOR DEFINES (RGB565)
// =========================
#define BLACK 0x0000
#define WHITE 0xFFFF
#define RED 0xF800
#define GREEN 0x07E0
#define BLUE 0x001F
#define YELLOW 0xFFE0
#define CYAN 0x07FF
#define MAGENTA 0xF81F
#define GRAY 0x8410
#define DARKGRAY 0x4208

GuiButton btnRed = {20,   380, 80, 50, RED, WHITE, WHITE, "REDหก",
                    false};
GuiButton btnGreen = {120, 380, 80, 50, GREEN, WHITE, WHITE, "GREENหฟกด", false};
GuiButton btnBlue = {220, 380, 80, 50, BLUE, WHITE, WHITE, "BLUEฟหก", false};

uint16_t previewColor = CYAN;

// =========================
// Touch mapping
// ต้องปรับตามจอจริง
// =========================
int mapClamp(long v, long inMin, long inMax, long outMin, long outMax) {
  // 1. คำนวณเทียบบัญญัติไตรยางศ์ (เหมือนฟังก์ชัน map() ปกติของ Arduino)
  long r = (v - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;

  // 2. ล็อคขอบเขต (Clamp) ไม่ให้ค่าพิกัดทะลุขนาดของหน้าจอ
  if (outMin < outMax) {
    if (r < outMin)
      return outMin;
    if (r > outMax)
      return outMax;
  } else {
    // รองรับกรณีที่แกนถูกกลับด้าน (Inverted axis เช่น max ไป min)
    if (r > outMin)
      return outMin;
    if (r < outMax)
      return outMax;
  }

  return (int)r;
}
// นำมาต่อท้ายไฟล์ Esp32c6spi.ino

// =========================
// ฟังก์ชันถอดรหัส UTF-8 (ภาษาไทย)
// =========================
uint32_t getUTF8Code(const char **str) {
  uint8_t c1 = **str;
  (*str)++;
  
  if (c1 < 0x80) { 
    // ภาษาอังกฤษและตัวเลข (1 Byte ASCII)
    return c1;
  } else if ((c1 & 0xE0) == 0xC0) { 
    // 2 Bytes
    uint8_t c2 = **str; (*str)++;
    return (c1 << 8) | c2;
  } else if ((c1 & 0xF0) == 0xE0) { 
    // ภาษาไทย (3 Bytes UTF-8)
    uint8_t c2 = **str; (*str)++;
    uint8_t c3 = **str; (*str)++;
    return (c1 << 16) | (c2 << 8) | c3;
  }
  return c1;
}
int getTextWidthThai(const char *text) {
  int width = 0;
  const char *str = text;
  
  while (*str != '\0') {
    uint32_t charCode = getUTF8Code(&str);
    const tChar *ch = nullptr;
    
    // หาตัวอักษร
    for (int i = 0; i < Font.length; i++) {
      if (Font.chars[i].code == charCode) {
        ch = &Font.chars[i];
        break;
      }
    }
    
    // บวกความกว้างสะสม
    if (ch != nullptr) {
      width += ch->image->width + 1; // +1 คือช่องไฟ
    } else {
      width += 8; // ถ้าหาไม่เจอให้ตีเป็นช่องว่างกว้าง 8
    }
  }
  return width;
}

// อ้างอิงตัวแปร Font จากไฟล์ Font.h
extern const tFont Font; 

void drawStringThai(int x, int y, const char *text, uint16_t color) {
  int cursorX = x;
  int consonantX = x;
  int consonantWidth = 0;
  int currentTopY = y;
  int currentBottomY = y;

  while (*text != '\0') {
    uint32_t charCode = getUTF8Code(&text);
    
    if (charCode == 0x0020) {
      cursorX += 8; 
      continue;     
    }
    
    const tChar *ch = nullptr;
    for (int i = 0; i < Font.length; i++) {
      if (Font.chars[i].code == charCode) {
        ch = &Font.chars[i];
        break;
      }
    }
    
    if (ch != nullptr) {
      int w = ch->image->width;
      int h = ch->image->height;
      const uint8_t *bitmap = ch->image->data;

      // 1. แยกประเภทอักษรไทย
      bool isTopVowel = 
        (charCode == 0x0E31 || (charCode >= 0x0E34 && charCode <= 0x0E37) || charCode == 0x0E47 || charCode == 0x0E4D) ||
        (charCode == 0xD1 || (charCode >= 0xD4 && charCode <= 0xD7) || charCode == 0xE7 || charCode == 0xED) ||
        (charCode == 0xE0B8B1 || (charCode >= 0xE0B8B4 && charCode <= 0xE0B8B7) || charCode == 0xE0B987 || charCode == 0xE0B98D);
      
      bool isToneMark = 
        (charCode >= 0x0E48 && charCode <= 0x0E4C) ||
        (charCode >= 0xE8 && charCode <= 0xEC) ||
        (charCode >= 0xE0B988 && charCode <= 0xE0B98C);
      
      bool isBottomVowel = 
        (charCode >= 0x0E38 && charCode <= 0x0E3A) ||
        (charCode >= 0xD8 && charCode <= 0xDA) ||
        (charCode >= 0xE0B8B8 && charCode <= 0xE0B8BA);
      
      bool isFloating = (isTopVowel || isToneMark || isBottomVowel);

      int drawX = cursorX;
      int drawY = y;

      // ==========================================
      // 🟢 ระบบจัดตำแหน่งและจูนระยะห่าง (ปรับเลขตรงนี้!)
      // ==========================================
      int topOffset = 17;    // ⬇️ ยิ่งค่าบวกเยอะ สระบนจะยิ่ง "เลื่อนลงมา" ใกล้พยัญชนะ
      int bottomOffset = 16; // ⬆️ ยิ่งค่าบวกเยอะ สระล่างจะยิ่ง "เลื่อนขึ้นไป" ใกล้พยัญชนะ
      
      if (isFloating) {
        // จัดแกน X ให้อยู่กึ่งกลางพยัญชนะ
        drawX = consonantX + ((consonantWidth - w) / 2);
        
        if (isTopVowel || isToneMark) {
          drawY = currentTopY - h + topOffset; // ลบความสูงแล้วบวกค่าชดเชยดึงกลับลงมา
          currentTopY = drawY;     
        } else if (isBottomVowel) {
          drawY = currentBottomY - bottomOffset; // ดึงกลับขึ้นไปหาพยัญชนะ
          currentBottomY = drawY + h; 
        }
      } else {
        consonantX = cursorX;
        consonantWidth = w;
        currentTopY = y;
        currentBottomY = y + h;
      }
      // ==========================================

      // 2. วาดพิกเซล
      int bytesPerLine = (w + 7) / 8; 
      for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
          int byteIndex = (row * bytesPerLine) + (col / 8);
          int bitShift = 7 - (col % 8); 
          bool isPixelOn = (bitmap[byteIndex] & (1 << bitShift)) == 0;
          
          if (isPixelOn) {
            drawPixel(drawX + col, drawY + row, color);
          }
        }
      }

      // 3. เลื่อนแกน X
      if (!isFloating) {
        cursorX += w + 1;
      }
      
    } else {
      cursorX += 8; 
    }
}


void drawButton(GuiButton *btn) {
  // ถ้าปุ่มถูกกดอยู่ ให้เปลี่ยนสีพื้นหลังเป็นสีเทาเข้ม (DARKGRAY)
  uint16_t fill = btn->pressed ? DARKGRAY : btn->fillColor;
  
  // วาดพื้นหลังปุ่มและขอบปุ่ม
  fillRect(btn->x, btn->y, btn->w, btn->h, fill);
  drawRect(btn->x, btn->y, btn->w, btn->h, btn->borderColor);

  // ของใหม่ (วัดความกว้างจริงๆ ของอักษร)
  int textWidth = getTextWidthThai(btn->label);
  int textX = btn->x + (btn->w - textWidth) / 2;  
  int textY = btn->y + (btn->h / 2) - 8;   // ขนาด 2 สูงประมาณ 16 พิกเซล
  
  // จัดข้อความให้อยู่ในกรอบ (ป้องกัน X ติดลบ)
  if (textX < btn->x + 2) textX = btn->x + 2; 

 
  drawStringThai(textX, textY, btn->label, btn->textColor);
}

// =========================
// ฟังก์ชันตรวจสอบว่าพิกัดที่แตะ อยู่ในกรอบปุ่มหรือไม่
// =========================
bool isTouchInButton(GuiButton *btn, int touchX, int touchY) {
  return (touchX >= btn->x && touchX <= (btn->x + btn->w) &&
          touchY >= btn->y && touchY <= (btn->y + btn->h));
}

// 🟢 ตัวแปรสำหรับคีย์บอร์ดและกล่องข้อความ
bool isKeyboardOpen = false;
String inputText = "";

// 🟢 ฟังก์ชันสำหรับวาดกล่องข้อความ
void drawTextBox() {
    // วาดกล่องสีขาว พื้นที่: X=20, Y=20, กว้าง=440, สูง=50
    fillRect(20, 20, 440, 50, WHITE);
    drawRect(20, 20, 440, 50, DARK_GRAY);
    
    // วาดข้อความปัจจุบันลงไปในกล่อง
    drawStringThai(30, 35, inputText.c_str(), BLACK);
}


// =========================================
// 🟢 ฟังก์ชันใหม่: วาดทับเฉพาะกล่อง Username และ Password
// =========================================
void updateTextBoxes() {
    // 1. วาดเฉพาะเส้นขอบ (ถ้าช่องไหนถูกเลือก ให้ขอบเป็นสีน้ำเงิน)
    uint16_t userColor = (activeField == 1) ? BLUE : DARK_GRAY;
    drawRect(20, 25, 440, 40, userColor);

    uint16_t passColor = (activeField == 2) ? BLUE : DARK_GRAY;
    drawRect(20, 75, 440, 40, passColor);
    
    // 2. เคลียร์ "เฉพาะพื้นที่ด้านในกล่อง" เป็นสีขาว (ย่อขนาดกล่องขาวลง 2 พิกเซล)
    // กล่อง Username
    fillRect(22, 27, 436, 36, WHITE); 
    drawStringThai(30, 35, ("User: " + usernameText).c_str(), BLACK);

    // กล่อง Password
    fillRect(22, 77, 436, 36, WHITE);
    drawStringThai(30, 85, ("Pass: " + passwordText).c_str(), BLACK);
}


// =========================
// SETUP
// =========================

void fetchExamList() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("❌ WiFi หลุด เชื่อมต่อไม่ได้");
    return;
  }

  HTTPClient http;
  // เปลี่ยนเลข IP ให้เป็นเครื่องคอมพิวเตอร์หลังบ้านของคุณเหมือนเดิมครับ
  String url = "http://192.168.1.39:3000/api/exam/list?"; 
  
  http.begin(url);
  
  // 🚨 จุดสำคัญ: แนบตั๋ว JWT Token ไปใน Header ตามที่ระบบหลังบ้านต้องการ
  http.addHeader("Authorization", "Bearer " + jwtToken); 
  http.addHeader("Content-Type", "application/json");

  Serial.println("\n--- กำลังดึงรายชื่อข้อสอบจากหลังบ้าน ---");
  int httpResponseCode = http.GET();

  if (httpResponseCode == 200) {
    String payload = http.getString();
    Serial.println("Server Response: " + payload);

    // แกะ JSON JSONDocument (ปรับความจุตามความเหมาะสมของขนาดข้อมูล)
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);

    if (!error) {
      JsonArray exams = doc["exams"];
      totalExams = exams.size();
      if (totalExams > 5) totalExams = 5; // จำกัดไว้ไม่ให้เกินขนาด Array ของเรา

      for (int i = 0; i < totalExams; i++) {
        examList[i].id = exams[i]["id"];
        examList[i].name = exams[i]["name"].as<String>();
        examList[i].description = exams[i]["description"].as<String>();
        examList[i].duration = exams[i]["duration_minutes"];
      }
      Serial.println("✅ ดึงรายชื่อข้อสอบสำเร็จ จำนวน: " + String(totalExams) + " วิชา");
    } else {
      Serial.print("❌ ถอดรหัส JSON ผิดพลาด: ");
      Serial.println(error.c_str());
    }
  } else {
    Serial.print("❌ ดึงข้อสอบไม่สำเร็จ HTTP Code: ");
    Serial.println(httpResponseCode);
  }
  http.end();
}


// ====================================================================
// 🟢 1. ฟังก์ชันส่งคำตอบทีละข้อลง Database 
// (ระบบจะเรียกใช้ตอนกดปุ่ม ถัดไป, ย้อนกลับ หรือตอนกดส่งข้อสอบ)
// ====================================================================
void sendSingleAnswer(int index) {
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient httpAns;
        httpAns.begin("http://192.168.1.39:3000/api/exam/answer"); 
        httpAns.addHeader("Content-Type", "application/json");
        httpAns.addHeader("Authorization", ("Bearer " + jwtToken).c_str());

        DynamicJsonDocument docAns(512); 
        docAns["question_id"] = examQuestions[index].id;
        
        JsonArray choiceArray = docAns.createNestedArray("choice_ids");
        
        // ถ้านักศึกษาเลือกช้อยส์ไว้ ให้ส่ง ID ช้อยส์ไป ถ้ายังไม่เลือกจะส่ง Array ว่างไป []
        int chosenIndex = userAnswers[index];
        if (chosenIndex != -1) {
            choiceArray.add(examQuestions[index].choices[chosenIndex].id);
        }

        String reqAnsBody;
        serializeJson(docAns, reqAnsBody);
        
        int ansCode = httpAns.POST(reqAnsBody);
        if (ansCode > 0) {
            Serial.print("✅ ซิงค์คำตอบข้อที่ "); Serial.print(index + 1); Serial.println(" ลง Database แล้ว");
        } else {
            Serial.print("❌ พลาดการซิงค์ข้อที่ "); Serial.print(index + 1); Serial.println("!");
        }
        httpAns.end();
    }
}

// ====================================================================
// 🟢 2. ฟังก์ชันปิดข้อสอบ คำนวณคะแนน และเปลี่ยนหน้าจอไปโชว์คะแนน (Screen 3)
// ====================================================================
void submitExamAnswers() {
    if (WiFi.status() == WL_CONNECTED) {
        // วาดหน้าจอบอกสถานะกำลังส่งคำตอบ
        fillScreen(BLACK);
        fillRect(0, 0, 480, 40, BLUE); 
        drawStringThai(15, 10, "📤 กำลังปิดข้อสอบ...", WHITE);
        drawStringThai(120, 150, "กรุณารอสักครู่...", YELLOW);

        // 🔥 ป้องกันคำตอบข้อสุดท้ายหลุด: ทำการส่งคำตอบข้อปัจจุบัน (ข้อสุดท้าย) เข้า DB ก่อนปิดระบบ
        sendSingleAnswer(currentQuestionIndex);
        delay(200); // หน่วงเวลาให้ส่งข้อมูลข้อสุดท้ายเสร็จสิ้นสมบูรณ์

        // =========================================================
        // ยิง Endpoint "/submit" เพื่อตรวจคะแนนสุทธิและปิดเซสชันการสอบ
        // =========================================================
        HTTPClient httpSubmit;
        httpSubmit.begin("http://192.168.1.39:3000/api/exam/submit"); 
        httpSubmit.addHeader("Content-Type", "application/json");
        httpSubmit.addHeader("Authorization", ("Bearer " + jwtToken).c_str());

        int submitCode = httpSubmit.POST("{}"); 
        
        if (submitCode > 0) {
            String payload = httpSubmit.getString();
            DynamicJsonDocument resDoc(1024);
            deserializeJson(resDoc, payload);
            
            if (resDoc["ok"] == true) {
                Serial.println("🎉 ปิดเซสชันสอบและคำนวณคะแนนสำเร็จ!");
                
                fillScreen(BLACK);
                fillRect(0, 0, 480, 40, GREEN); 
                drawStringThai(15, 10, "✅ ส่งข้อสอบเรียบร้อยแล้ว", WHITE);
                drawStringThai(80, 100, "ระบบได้บันทึกคำตอบของท่านเรียบร้อย", WHITE);
                
                // แสดงผลคะแนนที่หลังบ้านตรวจเสร็จส่งกลับมา
                if (resDoc.containsKey("score")) {
                    String scoreText = "คะแนนที่ได้: " + resDoc["score"].as<String>() + " / " + resDoc["total"].as<String>();
                    drawStringThai(130, 160, scoreText.c_str(), YELLOW);
                }

                // วาดปุ่ม "ออกจากระบบ" สีแดงไว้ตรงกลางล่างจอ
                fillRect(140, 230, 200, 50, RED);
                drawStringThai(180, 245, "ออกจากระบบ", WHITE);
                
                // เด้ง State ไปที่หน้าจอที่ 3 เพื่อรอรับการกดปุ่มออกจากระบบ
                currentScreen = 3; 
                
            } else {
                Serial.print("❌ Server ปฏิเสธการปิดข้อสอบ: "); Serial.println(payload);
                fillScreen(BLACK);
                drawStringThai(40, 140, "❌ เกิดข้อผิดพลาดในการประมวลผล", RED);
                delay(3000);
                drawActiveExamScreen(); 
            }
        } else {
            Serial.print("❌ HTTP Error (Submit ล้มเหลว): "); Serial.println(submitCode);
            fillScreen(BLACK);
            drawStringThai(60, 140, "❌ การเชื่อมต่อล้มเหลว (Network Error)", RED);
            delay(3000);
            drawActiveExamScreen();
        }
        httpSubmit.end();
    } else {
        Serial.println("❌ ไม่สามารถปิดข้อสอบได้เนื่องจาก WiFi หลุด");
    }
}
            
void setup() {
   // เริ่มต้น Serial
   Serial.begin(115200);
   delay(1000);

   // 🟢 เริ่มเชื่อมต่อ WiFi
   WiFi.begin(ssid, password_wifi);
   Serial.print("Connecting to WiFi");
   while (WiFi.status() != WL_CONNECTED) {
       delay(500);
       Serial.print(".");
   }
   
   Serial.println("\n✅ WiFi Connected Successfully!");

  preferences.begin("login-data", false);
preferences.putBool("isExamActive", false); // บังคับล้างค่าเครื่องดับทิ้ง
preferences.end();
   // ตั้งค่า Pin Mode
   pinMode(TFT_CS, OUTPUT);
   pinMode(TFT_DC, OUTPUT);
   pinMode(TFT_RST, OUTPUT);
   pinMode(TFT_BL, OUTPUT);
   pinMode(PIN_TOUCH_CS, OUTPUT);

   // สั่งงาน Pin เบื้องต้น
   digitalWrite(TFT_CS, HIGH);
   digitalWrite(TFT_BL, HIGH); 
   digitalWrite(PIN_TOUCH_CS, HIGH);

   // เริ่มต้นระบบ SPI
   SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI);

   // เริ่มต้นหน้าจอ จอสีดำ
   ili9488Init();
   fillScreen(BLACK);

   // 📦 ดึงแค่ข้อมูล Account เดิมจาก Flash Memory (เพื่อให้หน้าจอยังจำ User ได้)
   preferences.begin("login-data", false);
   usernameText = preferences.getString("user", "");
   passwordText = preferences.getString("pass", "");
   preferences.end(); 

   // ดึง Token เดิมมาเก็บไว้ (ถ้ามี)
   preferences.begin("exam_auth", false);
   jwtToken = preferences.getString("jwt_token", "");
   preferences.end();

   // ========================================================
   // 🛑 ปิดระบบ Auto-Resume ทั้งหมด บังคับให้แสดงหน้า Login เสมอ
   // ========================================================
   Serial.println("✅ เปิดเครื่องใหม่ เข้าสู่หน้า Login ตามปกติ...");
   
   // ล้างสถานะเผื่อมีอะไรค้างในแรม
   currentExamId = 0;
   totalQuestionsLoaded = 0;
   currentQuestionIndex = 0;

   // บังคับไปหน้าจอ 0 (Login Screen)
   currentScreen = 0;
   drawLoginScreen();
   updateTextBoxes(); 
}

// =========================================
// 🟢 ฟังก์ชันเดิม: วาดหน้าจอหลัก (จะถูกเรียกแค่ตอนเปิดเครื่อง หรือตอนปิดคีย์บอร์ด)
// =========================================
void drawLoginScreen() {
    fillRect(0, 0, 480, 320, BLACK); // ล้างจอแค่ตอนจำเป็น
    drawStringThai(210, 5, "LOGIN", WHITE);
    
    updateTextBoxes(); // เรียกใช้ฟังก์ชันวาดกล่อง

    if (activeField == 0) {
        fillRect(140, 160, 200, 50, 0x03E0); 
        drawRect(140, 160, 200, 50, WHITE);
        drawStringThai(215, 175, "LOG IN", WHITE);
    } else {
        drawKeyboard();
    }
}

void drawActiveExamScreen() {
    fillScreen(BLACK); 
    
    // วาดแถบ Header
    fillRect(0, 0, 480, 40, BLUE); 
    drawStringThai(15, 10, "📝 กำลังทำข้อสอบ", WHITE);
    
    // ตรวจสอบว่ามีโจทย์หรือไม่
    if (totalQuestionsLoaded == 0) {
        drawStringThai(20, 60, "❌ ไม่พบข้อมูลข้อสอบ", RED);
        return;
    }

    // ดึงโจทย์ข้อปัจจุบันมาเตรียมวาด
    QuestionData q = examQuestions[currentQuestionIndex];
    
    if (q.text == "null" || q.text == "") {
        drawStringThai(20, 60, "⚠️ ข้อสอบข้อนี้ไม่มีข้อมูล", YELLOW);
    } else {
        // วาดโจทย์
        String header = "ข้อที่ " + String(currentQuestionIndex + 1) + ": " + q.text;
        drawStringThai(20, 60, header.c_str(), WHITE);
    }
    
    // พิกัดกล่องช้อยส์ ก ข ค ง (จัดแบบ Grid 2x2)
    int boxX[] = {40, 250, 40, 250}; 
    int boxY[] = {120, 120, 180, 180}; 
    String prefix[] = {"ก. ", "ข. ", "ค. ", "ง. "};

    for (int i = 0; i < q.numChoices; i++) {
        uint16_t boxColor = 0x000F; // สีน้ำเงินเข้มปกติ (รหัสสี 0x000F)
        uint16_t textColor = WHITE; // สีตัวอักษรปกติ
        
        // 🟢 เช็คว่าช้อยส์นี้เป็นข้อที่นักศึกษาเลือกไว้หรือไม่
        if (userAnswers[currentQuestionIndex] == i) {
            boxColor = YELLOW;  // 🌟 ถ้าถูกเลือก เปลี่ยนกล่องเป็นสีเหลือง
            textColor = BLACK;  // เปลี่ยนตัวอักษรเป็นสีดำเพื่อให้มองเห็นชัด
        }

        fillRect(boxX[i], boxY[i], 190, 40, boxColor); 
        String choiceLine = prefix[i] + q.choices[i].text; 
        drawStringThai(boxX[i] + 15, boxY[i] + 10, choiceLine.c_str(), textColor);
    }
    
    // วาดปุ่มนำทางด้านล่าง
    if (currentQuestionIndex < totalQuestionsLoaded - 1) {
        fillRect(340, 260, 120, 40, GREEN); 
        drawStringThai(365, 270, "ถัดไป ➡️", BLACK);
    } else {
        fillRect(340, 260, 120, 40, RED); 
        drawStringThai(355, 270, "ส่งข้อสอบ", WHITE); 
    }
    // วาดปุ่ม "ย้อนกลับ" (แสดงเฉพาะเมื่อไม่ใช่ข้อแรก)
    if (currentQuestionIndex > 0) {
        fillRect(20, 260, 120, 40, DARKGRAY); // 🟢 เปลี่ยนเป็นตัว A
        drawStringThai(35, 270, "ย้อนกลับ", WHITE);
    }
}

void startExamSession(int examId) {
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        
        // 🚨 ปรับ URL ให้ตรงกับ Endpoint ฝั่งเซิร์ฟเวอร์ของคุณที่ใช้เริ่มเซสชัน/ดึงข้อแรก
        http.begin("http://192.168.1.39:3000/api/exam/start"); 
        http.addHeader("Content-Type", "application/json");
        
        // 🔑 ส่ง JWT Token แนบไปใน Header เพื่อยืนยันตัวตนนักศึกษา
        http.addHeader("Authorization", ("Bearer " + jwtToken).c_str()); 
        
        // ส่ง Exam ID ที่นักศึกษาเลือกไปให้เซิร์ฟเวอร์ตรวจสอบ
        StaticJsonDocument<200> doc;
        doc["exam_id"] = examId;
        String requestBody;
        serializeJson(doc, requestBody);
        
        int httpResponseCode = http.POST(requestBody);
        
        if (httpResponseCode > 0) {
            String response = http.getString();
            StaticJsonDocument<1024> resDoc; // ขยายขนาดเผื่อรับโจทย์ข้อที่ 1 กลับมาด้วย
            DeserializationError error = deserializeJson(resDoc, response);
            
            if (!error) {
                // เคสที่ 1: ตรวจสอบเวลาแล้ว ผ่าน สามารถเข้าสอบได้!
                if (resDoc["ok"] == true) {
                    Serial.println("🎉 ได้รับอนุมัติให้เข้าสอบ! กำลังเตรียมหน้ากระดาษคำถาม...");
                    
                    // 🟢 เปลี่ยนสถานะแอปเป็นหน้าจอที่ 2 (หน้าทำข้อสอบ)
                    currentScreen = 2; 
                    

                    // 🟢 เพิ่มคำสั่งดึงโจทย์ตรงนี้เลยครับ!
                    fetchExamQuestions();
                    // TODO: ดึงข้อมูลคำถาม ข้อที่ 1 จากเซิร์ฟเวอร์มาแสดงผล
                    // ตัวอย่างเช่น: 
                    // String questionText = resDoc["question"]["text"].as<String>();
                    // int questionId = resDoc["question"]["id"].as<int>();
                    // renderQuestionScreen(questionText, ...); 
                    
                    // ตอนนี้ทดสอบระบบหน้าจอโดยใช้ฟังก์ชันโครงร่างหน้าทำข้อสอบชั่วคราวก่อน
                    drawActiveExamScreen(); 
                    
                } 
                // เคสที่ 2: โดนปฏิเสธ (เช่น ไม่อยู่ในเวลาสอบ หรือ หมดเวลาแล้ว)
                else {
                    String errorMsg = resDoc["error"].as<String>();
                    Serial.print("❌ ไม่สามารถเข้าสอบได้เนื่องจาก: "); Serial.println(errorMsg);
                    
                    // เด้งกลับหน้าเลือกข้อสอบ (Screen 1) ทันที
                    currentScreen = 1;
                    drawExamListScreen(); 
                    
                    // พ่น Alert สีแดงแจ้งเตือนนักศึกษาด้านล่างจอ
                    if (errorMsg == "EXAM_NOT_AVAILABLE") {
                        drawStringThai(30, 290, "❌ วิชานี้ยังไม่เปิดให้สอบ หรือหมดเวลาแล้ว!", RED);
                    } else if (errorMsg == "ALREADY_SUBMITTED") {
                        drawStringThai(30, 290, "❌ คุณเคยส่งข้อสอบวิชานี้ไปแล้ว!", RED);
                    } else {
                        drawStringThai(30, 290, "❌ เกิดข้อผิดพลาด ไม่สามารถเข้าสอบได้", RED);
                    }
                }
            } else {
                Serial.println("❌ แปลงข้อมูล JSON ผลลัพธ์ไม่สำเร็จ");
                goBackToExamListWithError("JSON Error");
            }
        } else {
            Serial.print("❌ เชื่อมต่อเซิร์ฟเวอร์ไม่สำเร็จ Error: "); Serial.println(httpResponseCode);
            goBackToExamListWithError("Server Disconnect");
        }
        http.end();
    } else {
        Serial.println("❌ WiFi หลุดการเชื่อมต่อ");
    }
}

void fetchExamQuestions() {
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("กำลังโหลดข้อมูลข้อสอบจาก Server...");
        HTTPClient http;
        
        http.begin("http://192.168.1.39:3000/api/exam/questions"); 
        http.addHeader("Authorization", ("Bearer " + jwtToken).c_str());
        
        int httpCode = http.GET();
        if (httpCode > 0) {
            String payload = http.getString();
            
            // ขยายหน่วยความจำเผื่อข้อสอบก้อนใหญ่
            DynamicJsonDocument doc(12288); 
            DeserializationError error = deserializeJson(doc, payload);
            
            if (!error && doc["ok"] == true) {
                JsonArray questionsArray = doc["questions"].as<JsonArray>();
                
                int qIndex = 0;
                for (JsonObject q : questionsArray) {
                    if (qIndex >= 50) break; 
                    
                    examQuestions[qIndex].id = q["id"].as<int>();
                    examQuestions[qIndex].type = q["type"].as<String>();
                    
                    // ดึงข้อความโจทย์
                    if (q.containsKey("question_text")) {
                        examQuestions[qIndex].text = q["question_text"].as<String>();
                    } else {
                        examQuestions[qIndex].text = q["text"].as<String>();
                    }
                    
                    // ดึงข้อมูลตัวเลือก (Choices)
                    int cIndex = 0;
                    JsonArray choicesArray = q["choices"].as<JsonArray>();
                    for (JsonObject c : choicesArray) {
                        if (cIndex >= 4) break; 
                        examQuestions[qIndex].choices[cIndex].id = c["id"].as<int>();
                        examQuestions[qIndex].choices[cIndex].text = c["choice_text"].as<String>();
                        cIndex++;
                    }
                    examQuestions[qIndex].numChoices = cIndex;
                    qIndex++;
                }
                totalQuestionsLoaded = qIndex;
                currentQuestionIndex = 0; 
                
                // 🟢 รีเซ็ตคำตอบทุกข้อให้เป็น -1 (ยังไม่ได้ทำ)
                for (int i = 0; i < 50; i++) {
                    userAnswers[i] = -1; 
                }
                
                Serial.print("✅ โหลดโจทย์สำเร็จ จำนวน: ");
                Serial.println(totalQuestionsLoaded);
            } else {
                Serial.print("❌ Error: JSON Parse Failed หรือ API ตอบ ok: false -> ");
                Serial.println(error.c_str());
            }
        } else {
            Serial.print("❌ HTTP GET Error: "); Serial.println(httpCode);
        }
        http.end();
    }
}



void drawExamListScreen() {
  fillScreen(BLACK); // ล้างหน้าจอเก่าออกก่อน
  
  // 🟢 1. วาดเส้นแบ่งแถบด้านบน (Top Bar Line) ให้ดูสวยงามเป็นสัดส่วน
  fillRect(0, 52, 480, 2, WHITE); 

  // 🔴 2. วาดปุ่มออกจากระบบ (ด้านบนซ้ายสุด เหนือ User ID)
  // พิกัดปุ่ม: X=10, Y=4, กว้าง=105, สูง=22
  fillRect(10, 4, 105, 22, RED);
  drawStringThai(16, 7, "ออกจากระบบ", WHITE); 

  // 🟡 3. แสดง User ID (รหัสนักศึกษา) อยู่ด้านล่างของปุ่มออกจากระบบ (มุมซ้ายบน)
  String userStr = "ID: " + usernameText;
  drawStringThai(10, 31, userStr.c_str(), YELLOW);

  // ⚪ 4. ขยับแถบหัวข้อหลักมาไว้ตรงกลาง-ขวา เพื่อไม่ให้ทับกับปุ่ม
  drawStringThai(175, 16, "--- กรุณาเลือกวิชาที่ต้องการสอบ ---", WHITE);
  
  if (totalExams == 0) {
    drawStringThai(160, 150, "❌ ไม่พบข้อมูลรายชื่อข้อสอบ", RED);
    return;
  }

  // 🟢 5. เริ่มต้นวาดรายชื่อวิชา (ขยับจุดเริ่มต้นลงมาที่ Y=58 เพื่อไม่ให้ชนเส้นแบ่ง)
  int startY = 58;     
  int rowHeight = 46;   

  for (int i = 0; i < totalExams; i++) {
    int currentY = startY + (i * rowHeight);

    // แสดงลำดับและรายชื่อวิชาสอบ
    String examInfo = String(i + 1) + ". " + examList[i].name + " (" + String(examList[i].duration) + " นาที)";
    drawStringThai(40, currentY + 10, examInfo.c_str(), YELLOW);
  }
}

// ฟังก์ชันเสริมสำหรับเด้งกลับหน้าเดิมหากระบหลังบ้านมีปัญหา
void goBackToExamListWithError(String msg) {
    currentScreen = 1;
    drawExamListScreen();
    drawStringThai(50, 290, "❌ การเชื่อมต่อมีปัญหา กรุณาลองใหม่", RED);
          }
        

void loop() {
  if (touchPressed()) {
    // 1. อ่านค่าดิบจากหน้าจอ
    uint16_t rawX = readXPT2046Avg(READ_X);
    uint16_t rawY = readXPT2046Avg(READ_Y);

    // 2. แปลงพิกัดพิกเซลตามสูตรเดิมของคุณ
    int touchX = map(rawY, 3925, 280, 0, 480); 
    int touchY = map(rawX, 3700, 280, 0, 320);

    // ป้องกันค่าสัมผัสหลุดขอบจอ
    if (touchX < 0) touchX = 0; if (touchX > 480) touchX = 480;
    if (touchY < 0) touchY = 0; if (touchY > 320) touchY = 320;

    // ====================================================================
    // 🔐 [หน้าจอที่ 0 : หน้า LOGIN]
    // ====================================================================
    if (currentScreen == 0) {
        // 📌 [ส่วนที่ 1: ตรวจสอบการเลือกกล่องข้อความ Username / Password]
        if (touchY < 130) {
            if (touchX > 20 && touchX < 460) {
                if (touchY > 25 && touchY < 65) {      // กล่อง Username
                    activeField = 1;
                    updateTextBoxes(); 
                    drawKeyboard();    
                } 
                else if (touchY > 75 && touchY < 115) { // กล่อง Password
                    activeField = 2;
                    updateTextBoxes(); 
                    drawKeyboard();    
                }
            }
            delay(250); 
            return; 
        }

        // 📌 [ส่วนที่ 2: กดปุ่ม LOGIN สีเขียว (ทำงานเฉพาะตอนซ่อนคีย์บอร์ด activeField == 0)]
        if (activeField == 0) {
            if (touchX > 140 && touchX < 340 && touchY > 160 && touchY < 210) {
                Serial.println("\n--- เริ่มส่งคำขอ LOGIN ไปหลังบ้าน ---");
                Serial.print("User: "); Serial.println(usernameText);
                Serial.print("Pass: "); Serial.println(passwordText);
                
                if (usernameText.length() == 0 || passwordText.length() == 0) {
                    Serial.println("❌ ผิดพลาด: กรุณากรอกข้อมูลให้ครบถ้วน");
                    delay(500);
                    return;
                }
                
                if (WiFi.status() == WL_CONNECTED) {
                    HTTPClient http;
                    http.begin("http://192.168.1.39:3000/api/auth/login"); 
                    http.addHeader("Content-Type", "application/json");
                    
                    String device_id = WiFi.macAddress();
                    StaticJsonDocument<300> doc;
                    doc["student_id"] = usernameText;  
                    doc["password"]   = passwordText;
                    doc["device_id"]  = device_id;
                    
                    String requestBody;
                    serializeJson(doc, requestBody);
                    
                    int httpResponseCode = http.POST(requestBody);
                    
                    if (httpResponseCode > 0) {
                        String response = http.getString();
                        StaticJsonDocument<768> resDoc;
                        DeserializationError error = deserializeJson(resDoc, response);
                        
                        if (!error) {
                            if (resDoc["ok"] == true) { 
                                Serial.println("🎉 เข้าสู่ระบบสำเร็จ!");
                                
                                String savedToken = resDoc["token"].as<String>();
                                preferences.begin("exam_auth", false);
                                preferences.putString("jwt_token", savedToken);
                                preferences.end();
                                Serial.println("🔑 บันทึกตั๋ว JWT Token สำเร็จ");
                                
                                jwtToken = savedToken; 
                                
                                // 🟢 เปลี่ยนหน้าเป็น 1 แล้วสั่งวาดหน้าเลือกวิชา
                                currentScreen = 1;     
                                fetchExamList();       
                                drawExamListScreen();  
                                
                            } else {
                                String errorMsg = resDoc["error"].as<String>();
                                Serial.print("❌ ปฏิเสธการเข้าสู่ระบบ: "); Serial.println(errorMsg);
                                
                                if (errorMsg == "INVALID_CREDENTIALS") {
                                    drawStringThai(50, 260, "❌ รหัสผู้ใช้หรือรหัสผ่านไม่ถูกต้อง!", RED);
                                } else if (errorMsg == "ALREADY_LOGGED_IN") {
                                    drawStringThai(50, 260, "❌ รหัสนี้กำลังถูกใช้งานในเครื่องอื่น!", RED);
                                } else {
                                    drawStringThai(50, 260, "❌ เกิดข้อผิดพลาด ไม่สามารถเข้าสู่ระบบได้", RED);
                                }
                                delay(2000); 
                            }
                        } else {
                            Serial.println("❌ ไม่สามารถแปลงข้อมูล JSON ได้");
                        }
                    } else {
                        Serial.print("❌ เชื่อมต่อเซิร์ฟเวอร์ไม่สำเร็จ Error Code: "); Serial.println(httpResponseCode);
                    }
                    http.end(); 
                } else {
                    Serial.println("❌ WiFi Disconnected!");
                }
                delay(500); 
            }
        } 
        // 📌 [ส่วนที่ 3: ตรวจจับการกดคีย์บอร์ดบนจอ (ทำงานเมื่อพิมพ์ activeField != 0)]
        else {
            const char* key = getTouchedKey(touchX, touchY);
            if (key != nullptr) {
                if (strcmp(key, "CAP") == 0 || strcmp(key, "SHF") == 0) {
                    if (currentMode == ENGLISH) setKeyMode(ENGLISH_SHIFT);
                    else if (currentMode == ENGLISH_SHIFT) setKeyMode(ENGLISH);
                    else if (currentMode == THAI) setKeyMode(THAI_SHIFT);
                    else if (currentMode == THAI_SHIFT) setKeyMode(THAI);
                } 
                else if (strcmp(key, "LNG") == 0) {
                    if (currentMode == ENGLISH || currentMode == ENGLISH_SHIFT) setKeyMode(THAI);
                    else setKeyMode(ENGLISH);
                }
                else if (strcmp(key, "HID") == 0 || strcmp(key, "ENT") == 0) { 
                    activeField = 0; 
                    drawLoginScreen(); 
                }
                else if (strcmp(key, "DEL") == 0) { 
                    if (activeField == 1 && usernameText.length() > 0) usernameText.remove(usernameText.length() - 1);
                    else if (activeField == 2 && passwordText.length() > 0) passwordText.remove(passwordText.length() - 1);
                    updateTextBoxes(); 
                }
                else { 
                    if (activeField == 1 && usernameText.length() < 20) usernameText += key;
                    else if (activeField == 2 && passwordText.length() < 20) passwordText += key;
                    updateTextBoxes(); 
                }
            }
            delay(150); 
        }
    } 
    
    // ====================================================================
    // 📝 [หน้าจอที่ 1 : หน้าเลือกข้อสอบ]
    // ====================================================================
   else if (currentScreen == 1) {
        // 🚪 [เพิ่มใหม่] ตรวจจับการกดปุ่ม "ออกจากระบบ" ด้านบนซ้าย (ขยายพื้นที่สัมผัสให้กดง่าย X=5 ถึง 120, Y=2 ถึง 30)
        if (touchX >= 5 && touchX <= 120 && touchY >= 2 && touchY <= 30) {
            Serial.println("🚪 นักศึกษากดออกจากระบบจากหน้าเลือกวิชา...");
            
            // ลบ JWT Token ออกจากแรมและ Flash Memory
            jwtToken = "";
            preferences.begin("exam_auth", false);
            preferences.remove("jwt_token"); 
            preferences.end();
            
            // ล้างข้อมูลฟิลด์ล็อกอินเดิม
            usernameText = "";
            passwordText = "";
            activeField = 0;
            
            // เด้งกลับไปหน้าจอ Login (Screen 0)
            currentScreen = 0;
            drawLoginScreen();
            delay(500); // หน่วงเวลาสั้นๆ ป้องกันการเบิ้ลปุ่ม
            return;     // ออกจากฟังก์ชันลูปสัมผัสทันที
        }

        // 🎯 ตรวจสอบพิกัดแกน Y เมื่อเลือกจิ้มรายชื่อวิชาสอบ (ปรับขยับเงื่อนไขตาม Y=58)
        if (touchY >= 58 && touchY < (58 + (totalExams * 46))) {
            
            int selectedExamIndex = (touchY - 58) / 46; // คำนวณหาลำดับแถววิชาที่ถูกจิ้ม
            
            if (selectedExamIndex >= 0 && selectedExamIndex < totalExams) {
                int selectedExamId = examList[selectedExamIndex].id;
                String selectedExamName = examList[selectedExamIndex].name;
                
                Serial.println("\n--- นักศึกษาเลือกวิชาสอบ ---");
                Serial.print("🎯 วิชา: "); Serial.println(selectedExamName);
                Serial.print("🔑 Exam ID: "); Serial.println(selectedExamId);
                
                // สลับสถานะไปหน้าจอโหลดข้อสอบ
                fillScreen(BLACK);
                drawStringThai(120, 120, "กำลังโหลดข้อสอบ...", YELLOW);
                drawStringThai(60, 160, selectedExamName.c_str(), WHITE);
                
                // เรียกฟังก์ชันยิง API เข้าห้องสอบ
                startExamSession(selectedExamId); 
                
                delay(1500); 
            }
        }
    }

    // ====================================================================
    // ✏️ [หน้าจอที่ 2 : หน้าทำข้อสอบ] (ย้ายเข้ามาอยู่ใน if (touchPressed) แล้ว)
    // ====================================================================
    else if (currentScreen == 2) {
        
 
        // ----------------------------------------------------------------
        // 🔹 1. ตรวจจับการกดเลือกช้อยส์ ก และ ข (แถวบน)
        if (touchY >= 120 && touchY <= 160) {
            if (touchX >= 40 && touchX <= 230) { 
                userAnswers[currentQuestionIndex] = 0;
                Serial.println("Selected: ก");
                drawActiveExamScreen(); 
                delay(250); 
            }
            else if (touchX >= 250 && touchX <= 440) { 
                userAnswers[currentQuestionIndex] = 1;
                Serial.println("Selected: ข");
                drawActiveExamScreen();
                delay(250);
            }
        }
        // 🔹 2. ตรวจจับการกดเลือกช้อยส์ ค และ ง (แถวล่าง)
        else if (touchY >= 180 && touchY <= 220) {
            if (touchX >= 40 && touchX <= 230) { 
                userAnswers[currentQuestionIndex] = 2;
                Serial.println("Selected: ค");
                drawActiveExamScreen();
                delay(250);
            }
            else if (touchX >= 250 && touchX <= 440) { 
                userAnswers[currentQuestionIndex] = 3;
                Serial.println("Selected: ง");
                drawActiveExamScreen();
                delay(250);
            }
        }
      // 🔹 3. ปุ่ม "ถัดไป" / "ส่งข้อสอบ" (มุมขวาล่าง)
        else if (touchX >= 340 && touchX <= 460 && touchY >= 260 && touchY <= 300) {
            
            // 🟢 [เพิ่ม] ให้ซิงค์ข้อปัจจุบันลง DB ก่อนที่จะขยับไปข้ออื่น
            sendSingleAnswer(currentQuestionIndex);
            
            if (currentQuestionIndex < totalQuestionsLoaded - 1) {
                currentQuestionIndex++; 
                drawActiveExamScreen(); 
            } else {
                // ถ้าเป็นข้อสุดท้าย กดปุ๊บจะเข้าฟังก์ชันปิดข้อสอบ
                submitExamAnswers(); 
            }
            delay(300); 
        }
        // 🔹 4. ปุ่ม "ย้อนกลับ" (มุมซ้ายล่าง)
        else if (touchX >= 20 && touchX <= 140 && touchY >= 260 && touchY <= 300) {
            if (currentQuestionIndex > 0) { 
                
                // 🟢 [เพิ่ม] ให้ซิงค์ข้อปัจจุบันลง DB เผื่อเด็กเปลี่ยนใจแก้คำตอบข้อนี้ก่อนถอย
                sendSingleAnswer(currentQuestionIndex);
                
                currentQuestionIndex--; 
                drawActiveExamScreen(); 
            }
            delay(300);
        }
    }
// ====================================================================
    // 🏆 [หน้าจอที่ 3 : หน้าแสดงคะแนนสอบ และ ออกจากระบบ]
    // ====================================================================
    else if (currentScreen == 3) {
        // ตรวจจับการกดปุ่ม "ออกจากระบบ" สีแดงตรงกลางล่าง
        if (touchX >= 140 && touchX <= 340 && touchY >= 230 && touchY <= 280) {
            Serial.println("🚪 กำลังออกจากระบบ...");
            
            // ลบ JWT Token
            jwtToken = "";
            preferences.begin("exam_auth", false);
            preferences.remove("jwt_token"); 
            preferences.end();
            
            // ล้างข้อมูล User/Pass
            usernameText = "";
            passwordText = "";
            activeField = 0;
            
            // กลับไปหน้า Login
            currentScreen = 0;
            drawLoginScreen();
            delay(500);
           }
        }
      } 
    }
