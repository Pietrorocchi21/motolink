// Host-only synthetic examples. No external input, vehicle or adapter.
#include "motolink/obd_fault_presentation.hpp"
#include <cstdio>
#include <string>

namespace {
using namespace motolink;
struct Profile {
  std::string make, model, year, version;
};

// The only documented fixture. Never derive an identity from a fault code.
const Profile fixture{"SIM-MARCA", "SIM-A", "SIM-2026", "SIM-V1"};
const char profile_id[] = "SYNTHETIC-A-2026-V1";
const ObdFaultCatalogEntry catalog[] = {
    {profile_id, "U3FFE", "Circuito simulato A", "Fixture sintetica A"},
};

const char* identify(const Profile& p) {
  return p.make == fixture.make && p.model == fixture.model &&
         p.year == fixture.year && p.version == fixture.version ? profile_id : nullptr;
}

bool replay(ObdFaultSession& session, const char* label, const Profile& profile,
            uint64_t now, ObdFaultInput input, const ObdFaultCode* code) {
  constexpr uint32_t source = 1;
  const auto ticket = session.begin(source, now, 25);
  if (!session.complete(ticket, source, now + 1, input, code, code ? 1 : 0)) return false;
  const auto view = ObdFaultPresentation::read(session, ticket, source, now + 1,
                                                {ticket, source, identify(profile)});
  std::printf("[SINTETICO] %s | ", label);
  if (view.state() == ObdFaultViewState::no_response) {
    std::puts("Nessuna risposta. Esito sconosciuto.");
  } else if (view.state() == ObdFaultViewState::no_codes) {
    std::puts("Risposta completa senza codici.");
  } else {
    ObdFaultRow row;
    if (view.count() != 1 || !view.row(0, catalog, 1, row)) return false;
    if (row.circuit && row.document_ref)
      std::printf("%s | %s da controllare (%s)\n", row.code.data(), row.circuit, row.document_ref);
    else
      std::printf("%s | Associazione non verificata\n", row.code.data());
  }
  return true;
}
}  // namespace

int main() {
  ObdFaultSession session;
  const ObdFaultCode synthetic{"U3FFE", 5};  // Same synthetic input as DTC_REPLAY.
  using Input = ObdFaultInput;
  if (!replay(session, "profilo esatto", fixture, 0, Input::complete, &synthetic)) return 1;
  Profile other = fixture;
  other.model = "SIM-B";
  if (!replay(session, "modello vicino", other, 30, Input::complete, &synthetic)) return 1;
  other = fixture;
  other.make = "SIM-ALTRA";
  if (!replay(session, "altra marca", other, 60, Input::complete, &synthetic)) return 1;
  other = fixture;
  other.year = "SIM-2025";
  if (!replay(session, "altro anno", other, 90, Input::complete, &synthetic)) return 1;
  other = fixture;
  other.version = "SIM-V2";
  if (!replay(session, "altra versione", other, 120, Input::complete, &synthetic)) return 1;
  other.version.clear();
  if (!replay(session, "versione ignota", other, 150, Input::complete, &synthetic)) return 1;
  if (!replay(session, "silenzio", fixture, 180, Input::no_response, nullptr)) return 1;
  return replay(session, "risposta vuota", fixture, 210, Input::complete, nullptr) ? 0 : 1;
}
