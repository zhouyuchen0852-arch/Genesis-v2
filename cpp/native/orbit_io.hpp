#pragma once
#include "dynamics.hpp"
#include "engine.hpp"

namespace genesis::gravity {
std::string exact(Real value);
Real parseReal(const std::string &text);
State fromWorld(Preset type, const Json &world);
Json snapshot(const State &state);
State restore(const Json &data);
} // namespace genesis::gravity
