#pragma once

#include <functional>
#include "status_model.h"

namespace nh {

using StatusCallback = std::function<void(const StatusSnapshot &)>;

class MqttSubscriber {
public:
    explicit MqttSubscriber(StatusCallback callback);
    void start();

private:
    StatusCallback callback_;
    StatusSnapshot watchtower_;
    StatusSnapshot aggregate_;
    bool have_watchtower_ = false;
    bool have_aggregate_ = false;
};

}  // namespace nh
