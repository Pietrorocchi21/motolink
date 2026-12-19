#include "motolink/obd_fault_presentation.hpp"
#include <cassert>
#include <cstring>

int main() {
  using namespace motolink;
  using State = ObdFaultViewState;
  ObdFaultSession session;
  // Deliberately fictitious identifier and associations, not an OEM catalog.
  const char* profile = "SIM-ONLY/MODEL-Y/VARIANT-A/ECU-2";
  ObdFaultCatalogEntry catalog[]{
      {"SIM-ONLY/MODEL-Y/VARIANT-B/ECU-2", "P3FA0", "Other test circuit", "fixture B"},
      {profile, "P3FA0", "Test circuit A", "fixture A"},
      {profile, "C3FFF", "Missing evidence", ""},
  };
  auto ticket = session.begin(7, 100, 25);
  ObdProfileEvidence identity{ticket, 7, profile};
  auto view = [&] (uint64_t now) { return ObdFaultPresentation::read(session, ticket, 7, now, identity); };
  assert(view(100).state() == State::waiting && view(100).count() == 0);
  const ObdFaultCode codes[] = {{"P3FA0", 5}, {"U3FFE", 5}, {"C3FFF", 5}};
  assert(session.complete(ticket, 7, 105, ObdFaultInput::complete, codes, 3));
  ObdFaultRow row;
  auto current = view(110);
  assert(current.state() == State::codes && current.count() == 3);
  assert(current.row(0, catalog, 3, row) && std::strcmp(row.code.data(), "P3FA0") == 0 &&
         std::strcmp(row.circuit, "Test circuit A") == 0 && std::strcmp(row.document_ref, "fixture A") == 0);
  assert(current.row(1, catalog, 3, row) && std::strcmp(row.code.data(), "U3FFE") == 0 &&
         !row.circuit && !row.document_ref);
  assert(current.row(2, catalog, 3, row) && !row.circuit && !row.document_ref);
  assert(!current.row(3, catalog, 3, row) && !row.code[0]);

  const ObdFaultCatalogEntry duplicate[]{catalog[1], catalog[1]};
  assert(current.row(0, duplicate, 2, row) && !row.circuit && !row.document_ref);
  assert(current.row(0, catalog, 1, row) && !row.circuit && !row.document_ref); // Different exact profile.
  assert(current.row(0, nullptr, 0, row) && !row.circuit);
  identity.ticket = 0;
  assert(view(110).row(0, catalog, 3, row) && !row.circuit);  // Identity not tied to this read.
  identity = {ticket, 8, profile};
  assert(view(110).row(0, catalog, 3, row) && !row.circuit);
  assert(view(125).state() == State::expired && view(125).count() == 0);
  assert(ObdFaultPresentation::read(session, ticket, 8, 110, identity).state() == State::unavailable);

  struct Case { ObdFaultInput input; State state; };
  const Case cases[]{
      {ObdFaultInput::complete, State::no_codes}, {ObdFaultInput::no_response, State::no_response},
      {ObdFaultInput::rejected, State::rejected}, {ObdFaultInput::unsupported, State::unsupported},
      {ObdFaultInput::invalid, State::invalid},
  };
  uint64_t now = 200;
  for (const auto& test : cases) {
    const auto fresh = session.begin(7, now, 10);
    assert(view(now).state() == State::unavailable && view(now).count() == 0);
    ticket = fresh;
    assert(session.complete(ticket, 7, now, test.input, nullptr, 0));
    assert(view(now).state() == test.state && view(now).count() == 0 && !view(now).row(0, catalog, 3, row));
    now += 20;
  }
  ticket = session.begin(7, now, 10);
  assert(session.complete(ticket, 7, now, ObdFaultInput::complete, codes, ObdFaultReport::capacity + 1));
  assert(view(now).state() == State::too_many && view(now).count() == 0);
}
