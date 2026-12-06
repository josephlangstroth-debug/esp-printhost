// SPDX-License-Identifier: GPL-3.0-only
// units/webhooks.h (owner R, landed by the base; the concrete class is in host/src/kc/misc/): registry name "webhooks", kLabel "WebHooks". Called in the config phase
// by motion (motion_report, query_endstops, bed_mesh: register_endpoint; motion_report: the per-stepper mux endpoints) and by io (adxl345: bulk_sensor.py:97-100). Python reaches it
// with printer.lookup_object('webhooks'), so a consumer uses lookup_as<WebHooks>("webhooks"); the object exists from the construction hook `webhooks`. Contract 4.17.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <ph/kc/module.h>
namespace ph::kc {
class WebHooks : public Module {
public:
    static constexpr const char* kLabel = "WebHooks";
    using EndpointFn = std::function<void()>;        // the Python callback(web_request): a body is plan 4's, nothing calls it before then (plan 4 may widen the parameters by amendment)
    // webhooks.py:315-318: throws WebRequestError("Path already registered to an endpoint") when the path is taken (the paths WebHooks.__init__, GCodeHelper and
    // QueryStatusHelper register themselves count: misc registers them in Klipper's order)
    virtual void register_endpoint(const std::string& path, EndpointFn cb) = 0;
    // webhooks.py:320-334: the first value of a path registers the path itself through register_endpoint (so the duplicate error above applies) and records (key, values);
    // a second key is ConfigError("mux endpoint <path> <key> <value> may have only one key (<first key>)"), a repeated value is
    // ConfigError("mux endpoint <path> <key> <value> already registered (<values>)") (a nullopt value prints as None; the value list is the library's, D42)
    virtual void register_mux_endpoint(const std::string& path, const std::string& key, std::optional<std::string> value, EndpointFn cb) = 0;
};
}  // namespace ph::kc
