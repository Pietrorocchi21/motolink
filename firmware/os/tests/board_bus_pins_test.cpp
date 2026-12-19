#include "motolink/board_bus_pins.hpp"

using namespace motolink::board_bus_pins;

static_assert(imu_sclk == sd_d0 && imu_miso == sd_cmd,
              "Known conflict on the historical profile");
static_assert(profile_supported(false, false), "Minimal firmware must build");
static_assert(profile_supported(true, false), "IMU-only firmware must build");
static_assert(profile_supported(false, true), "SD-only firmware must build");
static_assert(!profile_supported(true, true), "IMU and SD must not share pins");

static_assert(gnss_sd_pins_supported(true, true, 4), "Historical GNSS RX is independent");
static_assert(!gnss_sd_pins_supported(true, true, sd_clk), "Reject shared SD clock");
static_assert(!gnss_sd_pins_supported(true, true, sd_cmd), "Reject shared SD command");
static_assert(!gnss_sd_pins_supported(true, true, sd_d0), "Reject shared SD data");
static_assert(gnss_sd_pins_supported(true, false, sd_clk), "Inactive SD leaves GNSS pin free");
static_assert(gnss_sd_pins_supported(false, true, sd_clk), "Inactive GNSS leaves SD pin free");

static_assert(imu_pins_supported(true, 5, 6), "Historical BMI270 pins must remain valid");
static_assert(!imu_pins_supported(true, imu_sclk, 6), "Reject chip select on SPI clock");
static_assert(!imu_pins_supported(true, 5, imu_miso), "Reject interrupt on SPI receive");
static_assert(!imu_pins_supported(true, 5, 5), "Reject interrupt on chip select");
static_assert(imu_pins_supported(false, 5, 5), "Ignore inactive BMI270");

static_assert(!imu_pins_supported(true, 5, 64), "Reject unsupported interrupt pin index");
static_assert(gnss_imu_pins_supported(true, true, 4, 5, 6), "Existing pin defaults coexist");
static_assert(!gnss_imu_pins_supported(true, true, imu_mosi, 5, 6), "Reject shared SPI MOSI");
static_assert(!gnss_imu_pins_supported(true, true, imu_miso, 5, 6), "Reject shared SPI MISO");
static_assert(!gnss_imu_pins_supported(true, true, imu_sclk, 5, 6), "Reject shared SPI CLK");
static_assert(!gnss_imu_pins_supported(true, true, 5, 5, 6), "Reject shared chip select");
static_assert(!gnss_imu_pins_supported(true, true, 6, 5, 6), "Reject shared interrupt");
static_assert(gnss_imu_pins_supported(false, true, 5, 5, 6), "GNSS disabled");
static_assert(gnss_imu_pins_supported(true, false, 5, 5, 6), "IMU disabled");
int main() {}
