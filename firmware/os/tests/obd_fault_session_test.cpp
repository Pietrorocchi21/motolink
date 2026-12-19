#include "motolink/obd_fault_session.hpp"

#include <cassert>
#include <cstring>

using namespace motolink;

int main() {
  using Snapshot = ObdFaultSnapshotState;
  using Input = ObdFaultInput;
  ObdFaultSession reader;
  ObdFaultReport view;
  constexpr uint32_t ecu1 = 1, ecu2 = 2;
  const ObdFaultCode code{"U3FFF", 5};

  assert(reader.snapshot(99, view) == Snapshot::unavailable);
  auto a = reader.begin(ecu1, 100, 25);
  assert(a && reader.snapshot(100, view) == Snapshot::waiting);
  assert(!reader.complete(a, ecu1, 99, Input::complete, nullptr, 0));
  assert(!reader.complete(a, ecu2, 101, Input::complete, nullptr, 0));
  assert(reader.complete(a, ecu1, 102, Input::complete, &code, 1));
  assert(!reader.complete(a, ecu1, 103, Input::complete, nullptr, 0));
  assert(reader.snapshot(124, view) == Snapshot::received);
  assert(view.count == 1 && std::strcmp(view.codes[0].data(), "U3FFF") == 0);
  assert(reader.snapshot(125, view) == Snapshot::expired);
  assert(view.count == 0 && view.state == ObdFaultState::invalid && !view.codes[0][0]);

  reader.invalidate();
  assert(!reader.complete(a, ecu1, 126, Input::complete, nullptr, 0));
  assert(reader.snapshot(126, view) == Snapshot::unavailable);
  auto b = reader.begin(ecu1, 130, 25);
  assert(a != b);
  assert(!reader.complete(a, ecu1, 131, Input::complete, nullptr, 0));
  assert(reader.snapshot(131, view) == Snapshot::waiting);
  assert(!reader.complete(b, ecu1, 155, Input::complete, nullptr, 0));
  assert(reader.snapshot(155, view) == Snapshot::expired);

  auto c = reader.begin(ecu2, 160, 25);
  assert(reader.complete(c, ecu2, 164, Input::no_response, nullptr, 0));
  assert(reader.snapshot(164, view) == Snapshot::received);
  assert(view.state == ObdFaultState::no_response);
  auto d = reader.begin(ecu2, 170, 25);
  assert(d && reader.snapshot(170, view) == Snapshot::waiting);
  assert(view.state == ObdFaultState::invalid);
  assert(reader.complete(d, ecu2, 175, Input::complete, nullptr, 0));
  assert(reader.snapshot(175, view) == Snapshot::received);
  assert(view.state == ObdFaultState::no_codes);
  assert(reader.snapshot(174, view) == Snapshot::expired);
  assert(reader.begin(ecu2, 176, 0) == 0);
  assert(reader.snapshot(176, view) == Snapshot::unavailable);
}
