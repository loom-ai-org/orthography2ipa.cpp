// The IR layout (layout.py): the canonical document to its readable form.
#pragma once

#include <string>

#include "json.hpp"

namespace o2i::ir {

// Throws Error on an unknown field or predicate node.
Value decode(const Value& doc);
// An ASCII view of a data string, for messages and role names.
std::string narrow(const S& s);

}  // namespace o2i::ir
