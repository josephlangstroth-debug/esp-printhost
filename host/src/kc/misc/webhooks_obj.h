// SPDX-License-Identifier: GPL-3.0-only
// The concrete WebHooks (contract 4.17, 6.4 row webhooks; K/webhooks.py:303-334): the endpoint maps, seeded in Klipper's order. No server exists in file
// input, so every callback is a shell. get_status (webhooks.py:392-394) reads the printer state message.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/units/webhooks.h>

namespace ph::kc {
class Printer;

class WebHooksObj : public WebHooks {
public:
    // WebHooks.__init__: list_endpoints is a dict literal (no call), then info, emergency_stop and register_remote_method go through register_endpoint
    explicit WebHooksObj(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // webhooks.py:392-394: `state_message, state = self.printer.get_state_message()`, then {'state': state, 'state_message': state_message}
    StatusVal get_status(double eventtime) override;
    void register_endpoint(const std::string& path, EndpointFn cb) override;
    void register_mux_endpoint(const std::string& path, const std::string& key, std::optional<std::string> value, EndpointFn cb) override;
private:
    struct Mux {
        std::string key;
        std::vector<std::pair<std::optional<std::string>, EndpointFn>> values;   // insertion order
    };
    Printer& printer_;
    std::vector<std::string> paths_;               // registration order
    std::map<std::string, EndpointFn> endpoints_;
    std::map<std::string, Mux> mux_;
};

// webhooks.add_early_printer_objects (webhooks.py:459-470): the object, then GCodeHelper's five paths, then QueryStatusHelper's three
void webhooks_add_early(Printer& printer);
}  // namespace ph::kc
