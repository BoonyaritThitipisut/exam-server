#ifndef KEYBOARD_UI_H
#define KEYBOARD_UI_H

#include <Arduino.h>

// โหมดของคีย์บอร์ด
enum KeyMode { THAI, THAI_SHIFT, ENGLISH, ENGLISH_SHIFT, NUMERIC };

// 🟢 เพิ่มบรรทัดนี้เข้าไป เพื่อให้ไฟล์ .ino สามารถอ่านค่า currentMode ได้
extern KeyMode currentMode;

// ประกาศฟังก์ชัน
void drawKeyboard();
const char* getTouchedKey(int x, int y);
void setKeyMode(KeyMode mode);

// ดึงฟังก์ชันวาดจากไฟล์หลัก
extern void drawStringThai(int x, int y, const char *text, uint16_t color);
extern void fillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color565);
extern void drawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color565);

#define WHITE 0xFFFF
#define BLACK 0x0000
#define GRAY  0x8410
#define DARK_GRAY 0x4208
#define BLUE  0x001F

#endif