#pragma once

#include <cstring>
#include "motolink/obd_fault_session.hpp"

namespace motolink {

enum class ObdFaultViewState {
  unavailable, waiting, expired, no_codes, codes,
  no_response, rejected, unsupported, invalid, too_many
};

struct ObdProfileEvidence {
  ObdFaultSession::Ticket ticket;
  uint32_t source;
  // Empty unless the caller has independently identified the full vehicle
  // and ECU variant (market, model year, variant, ECU/software as applicable).
  // This token is not inferred from a CAN source address or from a DTC.
  const char* exact_profile;
};

struct ObdFaultCatalogEntry {
  const char* exact_profile;
  const char* code;
  const char* circuit;
  const char* document_ref;  // A curated reference, not a clickable URL.
};

struct ObdFaultRow {
  ObdFaultReport::Code code{};
  const char* circuit = nullptr;
  const char* document_ref = nullptr;
};

// Point-in-time value: build a new view on every refresh or source change.
class ObdFaultPresentation {
 public:
  static ObdFaultPresentation read(const ObdFaultSession& session,
                                    ObdFaultSession::Ticket ticket, uint32_t source,
                                    uint64_t now_ms, ObdProfileEvidence identity) {
    ObdFaultPresentation view;
    switch (session.snapshot_for(ticket, source, now_ms, view.report_)) {
      case ObdFaultSnapshotState::unavailable: return view;
      case ObdFaultSnapshotState::waiting: view.state_ = ObdFaultViewState::waiting; return view;
      case ObdFaultSnapshotState::expired: view.state_ = ObdFaultViewState::expired; return view;
      case ObdFaultSnapshotState::received: break;
    }
    switch (view.report_.state) {
      case ObdFaultState::no_codes: view.state_ = ObdFaultViewState::no_codes; break;
      case ObdFaultState::codes:
        view.state_ = ObdFaultViewState::codes;
        if (identity.ticket == ticket && identity.source == source)
          view.exact_profile_ = identity.exact_profile;
        break;
      case ObdFaultState::no_response: view.state_ = ObdFaultViewState::no_response; break;
      case ObdFaultState::rejected: view.state_ = ObdFaultViewState::rejected; break;
      case ObdFaultState::unsupported: view.state_ = ObdFaultViewState::unsupported; break;
      case ObdFaultState::invalid: view.state_ = ObdFaultViewState::invalid; break;
      case ObdFaultState::too_many: view.state_ = ObdFaultViewState::too_many; break;
    }
    return view;
  }

  ObdFaultViewState state() const { return state_; }
  std::size_t count() const { return state_ == ObdFaultViewState::codes ? report_.count : 0; }

  // Catalog and profile strings are borrowed and must outlive the view/row.
  // An association identifies only a documented circuit; never infer a
  // failed part, urgency, or a recommendation to repair/replace here.
  bool row(std::size_t index, const ObdFaultCatalogEntry* catalog,
           std::size_t size, ObdFaultRow& output) const {
    output = {};
    if (index >= count()) return false;
    output.code = report_.codes[index];
    if (!catalog || !nonempty(exact_profile_)) return true;
    const ObdFaultCatalogEntry* match = nullptr;
    for (std::size_t i = 0; i < size; ++i) {
      const auto& entry = catalog[i];
      if (!nonempty(entry.exact_profile) || !nonempty(entry.code) ||
          std::strcmp(exact_profile_, entry.exact_profile) != 0 ||
          std::strcmp(output.code.data(), entry.code) != 0) continue;
      // Ambiguity or a missing citation never triggers a fallback.
      if (match || !nonempty(entry.circuit) || !nonempty(entry.document_ref)) return true;
      match = &entry;
    }
    if (match) {
      output.circuit = match->circuit;
      output.document_ref = match->document_ref;
    }
    return true;
  }

 private:
  static bool nonempty(const char* s) { return s && s[0]; }

  ObdFaultViewState state_ = ObdFaultViewState::unavailable;
  ObdFaultReport report_{ObdFaultState::invalid, 0, {}};
  const char* exact_profile_ = nullptr;
};

}  // namespace motolink
