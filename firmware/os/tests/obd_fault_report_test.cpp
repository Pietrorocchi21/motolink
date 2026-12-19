#include "motolink/obd_fault_report.hpp"

#include <cassert>
#include <cstring>

using namespace motolink;

int main() {
  using Input = ObdFaultInput;
  using State = ObdFaultState;
  assert(obd_fault_report(Input::complete, nullptr, 0).state == State::no_codes);
  assert(obd_fault_report(Input::no_response, nullptr, 0).state == State::no_response);
  assert(obd_fault_report(Input::rejected, nullptr, 0).state == State::rejected);
  assert(obd_fault_report(Input::unsupported, nullptr, 0).state == State::unsupported);
  assert(obd_fault_report(Input::invalid, nullptr, 0).state == State::invalid);
  assert(obd_fault_report(Input::complete, nullptr, 1).state == State::invalid);

  char lambda[] = "P0130";
  const ObdFaultCode codes[] = {{lambda, 5}, {"U3FFF", 5}, {"B1002", 5}, {"C123A", 5}};
  auto list = obd_fault_report(Input::complete, codes, 4);
  assert(list.state == State::codes && list.count == 4);
  lambda[0] = 'X';
  assert(std::strcmp(list.codes[0].data(), "P0130") == 0);
  assert(std::strcmp(list.codes[1].data(), "U3FFF") == 0);
  assert(std::strcmp(list.codes[2].data(), "B1002") == 0);
  assert(std::strcmp(list.codes[3].data(), "C123A") == 0);
  assert(obd_fault_report(Input::no_response, codes, 4).state == State::invalid);

  const ObdFaultCode bad[] = {
    {"P013", 4}, {"P01300", 6}, {"p0130", 5}, {"M0130", 5}, {"P4130", 5},
    {"U3FFG", 5}, {"P01\0A", 5}, {"P0000", 5}, {nullptr, 5}
  };
  for (const auto& entry : bad) {
    const ObdFaultCode mixed[] = {codes[1], entry};
    const auto report = obd_fault_report(Input::complete, mixed, 2);
    assert(report.state == State::invalid && report.count == 0);
    assert(report.codes.front()[0] == 0);
  }

  ObdFaultCode full[ObdFaultReport::capacity];
  for (auto& entry : full) entry = codes[1];
  list = obd_fault_report(Input::complete, full, ObdFaultReport::capacity);
  assert(list.state == State::codes && list.count == ObdFaultReport::capacity);
  const auto overflow = obd_fault_report(Input::complete, full, ObdFaultReport::capacity + 1);
  assert(overflow.state == State::too_many && overflow.count == 0);
  assert(overflow.codes.front()[0] == 0);
}
