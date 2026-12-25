#pragma once

#include <array>
#include <string>

#include "status_model.h"

namespace nh {

enum class ModulePortState : uint8_t {
    Implemented,
    Partial,
    Blocked,
    NotYetPorted,
};

struct ModuleDefinition {
    const char *name;
    ModulePortState port_state;
};

struct ModuleRuntimeState {
    const char *name;
    ModulePortState port_state;
    std::string detail;
};

extern const std::array<ModuleDefinition, 12> module_catalog;

std::array<ModuleRuntimeState, 12> derive_module_states(const StatusSnapshot &snapshot);

const char *module_port_label(ModulePortState state);

}  // namespace nh
