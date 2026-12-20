#pragma once
struct Io;
using esp_lcd_panel_io_handle_t = Io*;
struct esp_lcd_panel_io_event_data_t {};
struct esp_lcd_panel_io_callbacks_t {
  bool (*on_color_trans_done)(Io*, esp_lcd_panel_io_event_data_t*, void*);
};
struct Io {
  esp_lcd_panel_io_callbacks_t callbacks;
  void* context;
  void finish() { callbacks.on_color_trans_done(this, nullptr, context); }
};
constexpr int ESP_OK = 0;
inline int esp_lcd_panel_io_register_event_callbacks(Io* io,
    const esp_lcd_panel_io_callbacks_t* callbacks, void* context) {
  *io = {*callbacks, context};
  return ESP_OK;
}
