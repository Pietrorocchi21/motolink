#pragma once
#include "motolink/storage.hpp"

namespace motolink {

// Writes at most one synthetic event, using the existing collision protection.
// Returns a static error label, or nullptr if the file was finalized.
const char* write_storage_probe(Storage& storage, uint32_t now_ms);

}  // namespace motolink
