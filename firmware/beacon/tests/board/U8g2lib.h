#pragma once
#include <string>
inline const unsigned char u8g2_font_9x15B_tf[1]={0};inline int U8G2_R0=0;inline std::string simRows[4];
struct U8G2_SSD1306_128X64_NONAME_F_HW_I2C{U8G2_SSD1306_128X64_NONAME_F_HW_I2C(int,int,int,int){}void begin(){}void setFont(const unsigned char*){}void clearBuffer(){for(auto& r:simRows)r.clear();}void drawStr(int,int y,const char* s){simRows[(y-12)/16]=s;}void sendBuffer(){}};
