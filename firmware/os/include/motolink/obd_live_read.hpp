#pragma once

#include <cstddef>
#include <cstdint>

namespace motolink {

// Generic SAE J1979 legacy OBD payload, not a Yamaha profile. No I/O.
// An adapter must supply one complete unpadded message from the same ECU
// session as its capability response. No CAN framing, reads or writes here.
enum class ObdMetric { coolant, engine_speed };
enum class ObdReadState { capability_unknown, unsupported, absent, invalid, decoded };
struct ObdSupport {
  bool known = false;
  uint32_t mask = 0;
};

inline ObdSupport obd_support(const uint8_t* payload, std::size_t size) {
  ObdSupport result{};
  if (!payload || size != 6 || payload[0] != 0x41 || payload[1] != 0) return result;
  result.known = true;
  for (std::size_t i = 2; i < 6; ++i) result.mask = (result.mask << 8) | payload[i];
  return result;
}

struct ObdRead {
  ObdReadState state;
  // Coolant: whole Celsius. Engine speed: quarter-RPM units.
  int32_t value;
};

inline ObdRead obd_live_read(ObdMetric metric, ObdSupport capability,
                            const uint8_t* payload, std::size_t size) {
  const bool rpm = metric == ObdMetric::engine_speed;
  if (!rpm && metric != ObdMetric::coolant) return {ObdReadState::invalid, 0};
  const unsigned pid = rpm ? 0x0C : 0x05;
  if (!capability.known) return {ObdReadState::capability_unknown, 0};
  if (!(capability.mask & (uint32_t{1} << (32 - pid)))) return {ObdReadState::unsupported, 0};
  if (size == 0) return {ObdReadState::absent, 0};
  if (!payload || size != (rpm ? 4u : 3u) || payload[0] != 0x41 || payload[1] != pid)
    return {ObdReadState::invalid, 0};
  return {ObdReadState::decoded, rpm ? (int32_t{payload[2]} << 8) | payload[3]
                                     : int32_t{payload[2]} - 40};
}

}  // namespace motolink
