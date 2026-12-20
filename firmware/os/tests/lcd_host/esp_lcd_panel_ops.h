#pragma once
struct Panel;
using esp_lcd_panel_handle_t = Panel*;
int esp_lcd_panel_draw_bitmap(Panel*, int, int, int, int, const void*);
