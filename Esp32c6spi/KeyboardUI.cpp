#include "KeyboardUI.h"

KeyMode currentMode = ENGLISH;

// --- ชุดตัวอักษร ---
const char* keys_TH[4][12] = {
    {"ๅ", "/", "_", "ภ", "ถ", "ุ", "ึ", "ค", "ต", "จ", "ข", "ช"},
    {"ๆ", "ไ", "ำ", "พ", "ะ", "ั", "ี", "ร", "น", "ย", "บ", "ล"},
    {"ฟ", "ห", "ก", "ด", "เ", "้", "่", "า", "ส", "ว", "ง", "DEL"}, // 🟢 ปุ่มลบ (BKS เดิม)
    {"CAP", "LNG", "SHF", " ", " ", " ", " ", " ", " ", " ", "ENT", "HID"} // 🟢 เพิ่ม CAP, ENT, HID
};

const char* keys_TH_SHFT[4][12] = {
    {"+", "๑", "๒", "๓", "๔", "ู", "฿", "๕", "๖", "๗", "๘", "๙"},
    {"๐", "\"", "ฎ", "ฑ", "ธ", "ํ", "ี", "ณ", "ฯ", "ญ", "ฐ", ","},
    {"ฤ", "ฆ", "ฏ", "โ", "ฌ", "็", "๋", "ษ", "ศ", "ซ", ".", "DEL"},
    {"CAP", "LNG", "SHF", " ", " ", " ", " ", " ", " ", " ", "ENT", "HID"}
};

const char* keys_EN[4][12] = {
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "="},
    {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "[", "]"},
    {"a", "s", "d", "f", "g", "h", "j", "k", "l", ";", "'", "DEL"},
    {"CAP", "LNG", "SHF", " ", " ", " ", " ", " ", " ", " ", "ENT", "HID"}
};

const char* keys_EN_SHFT[4][12] = { // 🟢 เพิ่มชุดพิมพ์ใหญ่ภาษาอังกฤษสำหรับปุ่ม CAP
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "_", "+"},
    {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "{", "}"},
    {"A", "S", "D", "F", "G", "H", "J", "K", "L", ":", "\"", "DEL"},
    {"CAP", "LNG", "SHF", " ", " ", " ", " ", " ", " ", " ", "ENT", "HID"}
};

void setKeyMode(KeyMode mode) {
    currentMode = mode;
    drawKeyboard(); // วาดใหม่ทุกครั้งที่เปลี่ยนโหมด
}

void drawKeyboard() {
    int startX = 5;
    int startY = 140;
    int btnW = 35; 
    int btnH = 40;
    int gap = 4;

    fillRect(0, startY, 480, 180, BLACK);

    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 12; col++) {
            const char* label;
            if (currentMode == THAI) label = keys_TH[row][col];
            else if (currentMode == THAI_SHIFT) label = keys_TH_SHFT[row][col];
            else if (currentMode == ENGLISH) label = keys_EN[row][col];
            else label = keys_EN_SHFT[row][col];

            if (label[0] == '\0') continue; // ข้ามถ้าไม่มีตัวอักษร

            int bx = startX + (col * (btnW + gap));
            int by = startY + (row * (btnH + gap));
            int bw = btnW;

            // 🟢 1. เช็คสเปซบาร์ก่อน! (ปุ่มเริ่มต้นที่ row 3, col 3)
            if (row == 3 && col == 3) { 
                bw = (btnW * 7) + (gap * 6); // กินพื้นที่ 7 ช่อง
                label = "SPACE";             // เปลี่ยนข้อความที่จะโชว์บนปุ่ม
            } 
            // 🟢 2. ซ่อนช่องที่สเปซบาร์ทับอยู่ (col 4 ถึง 9)
            else if (row == 3 && col > 3 && col <= 9) {
                continue; 
            }
            // 🟢 3. ถ้าเจอช่องว่างอื่นๆ ที่ไม่ใช่สเปซบาร์ ค่อยข้าม
            else if (strcmp(label, " ") == 0) {
                continue;
            }

            // --- ส่วนกำหนดสีและวาดปุ่มเหมือนเดิม ---
            uint16_t btnColor = DARK_GRAY; 
            if ((strcmp(label, "SHF") == 0 && currentMode == THAI_SHIFT) || 
                (strcmp(label, "CAP") == 0 && currentMode == ENGLISH_SHIFT)) {
                btnColor = BLUE;
            }
            if (strcmp(label, "ENT") == 0) btnColor = 0x03E0; 
            if (strcmp(label, "HID") == 0) btnColor = 0xF800; 
            
            fillRect(bx, by, bw, btnH, btnColor);
            drawRect(bx, by, bw, btnH, WHITE);

            int textY = by + 10; 
            drawStringThai(bx + (bw/4), textY, label, WHITE);
        }
    }
}
const char* getTouchedKey(int x, int y) {
    int startX = 5;
    int startY = 140;
    int btnW = 35;
    int btnH = 40;
    int gap = 4;

    if (y < startY) return nullptr;

    int row = (y - startY) / (btnH + gap);
    int col = (x - startX) / (btnW + gap);

    if (row >= 0 && row < 4 && col >= 0 && col < 12) {
        const char* key;
        if (currentMode == THAI) key = keys_TH[row][col];
        else if (currentMode == THAI_SHIFT) key = keys_TH_SHFT[row][col];
        else if (currentMode == ENGLISH) key = keys_EN[row][col];
        else key = keys_EN_SHFT[row][col];
        
        // 🟢 อัปเดตขอบเขตปุ่ม Spacebar (คอลัมน์ 3 ถึง 9)
        if (row == 3 && col >= 3 && col <= 9) return " "; 
        
        return key;
    }
    return nullptr;
}