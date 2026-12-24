#pragma once

#include "status_model.h"

namespace nh {

void launcher_ui_init();
void launcher_ui_set_status(const StatusSnapshot &snapshot);

}  // namespace nh
