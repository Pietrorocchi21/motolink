#pragma once
#include "esp_err.h"

constexpr int UART_NUM_1 = 1;
constexpr int UART_PIN_NO_CHANGE = -1;
constexpr int UART_DATA_8_BITS = 8;
constexpr int UART_PARITY_DISABLE = 0;
constexpr int UART_STOP_BITS_1 = 1;
constexpr int UART_HW_FLOWCTRL_DISABLE = 0;
constexpr int UART_SCLK_DEFAULT = 0;

struct uart_config_t {
  int baud_rate, data_bits, parity, stop_bits, flow_ctrl, source_clk;
};
bool uart_is_driver_installed(int);
esp_err_t uart_param_config(int, const uart_config_t*);
esp_err_t uart_driver_install(int, int, int, int, void*, int);
esp_err_t uart_set_pin(int, int, int, int, int);
esp_err_t uart_driver_delete(int);

int uart_read_bytes(int, void*, unsigned, int);

enum uart_event_type_t { UART_DATA, UART_FIFO_OVF, UART_BUFFER_FULL, UART_FRAME_ERR, UART_PARITY_ERR, UART_BREAK };
struct uart_event_t { uart_event_type_t type; };
