// SPDX-License-Identifier: GPL-3.0-only
// WebHooksObj and webhooks_add_early (K/webhooks.py:303-334, 392-394, 417-431, 459-470; F2c 3.12).
#include "webhooks_obj.h"
#include "shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include <memory>

namespace ph::kc {

WebHooksObj::WebHooksObj(Printer& printer) : printer_(printer) {
    paths_.push_back("list_endpoints");
    endpoints_["list_endpoints"] = shell_endpoint("WebHooks._handle_list_endpoints", 4);
    register_endpoint("info", shell_endpoint("WebHooks._handle_info_request", 4));
    register_endpoint("emergency_stop", shell_endpoint("WebHooks._handle_estop_request", 4));
    register_endpoint("register_remote_method", shell_endpoint("WebHooks._handle_rpc_registration", 4));
}

void WebHooksObj::register_endpoint(const std::string& path, EndpointFn cb) {
    if (endpoints_.count(path)) throw WebRequestError("Path already registered to an endpoint");
    paths_.push_back(path);
    endpoints_[path] = std::move(cb);
}

void WebHooksObj::register_mux_endpoint(const std::string& path, const std::string& key, std::optional<std::string> value, EndpointFn cb) {
    auto it = mux_.find(path);
    if (it == mux_.end()) {
        register_endpoint(path, shell_endpoint("WebHooks._handle_mux", 4));
        it = mux_.emplace(path, Mux{key, {}}).first;
    }
    Mux& m = it->second;
    const std::string shown = value ? *value : std::string("None");
    if (m.key != key)
        throw ConfigError("mux endpoint " + path + " " + key + " " + shown + " may have only one key (" + m.key + ")");
    for (const auto& v : m.values) {
        if (v.first != value) continue;
        // the Python prints the dict of the values; this prints their keys as a set, in insertion order (known deviation, as-built note)
        std::string list = "{";
        for (size_t i = 0; i < m.values.size(); i++) {
            if (i) list += ", ";
            list += m.values[i].first ? "'" + *m.values[i].first + "'" : std::string("None");
        }
        list += "}";
        throw ConfigError("mux endpoint " + path + " " + key + " " + shown + " already registered (" + list + ")");
    }
    m.values.emplace_back(std::move(value), std::move(cb));
}

StatusVal WebHooksObj::get_status(double) {
    // get_state_message() is (text, category): the category is `state`, the text `state_message`, in that key order
    auto sm = printer_.get_state_message();
    StatusVal d = StatusVal::dict();
    d.set("state", StatusVal::str(sm.second));
    d.set("state_message", StatusVal::str(sm.first));
    return d;
}

void webhooks_add_early(Printer& printer) {
    auto wh = std::make_shared<WebHooksObj>(printer);
    printer.add_object("webhooks", wh, lbl::AddEarlyPrinterObjects);
    // GCodeHelper.__init__ (webhooks.py:417-431)
    printer.lookup_object("gcode");
    struct Row { const char* path; const char* site; };
    for (const Row& r : {Row{"gcode/help", "GCodeHelper._handle_help"}, Row{"gcode/script", "GCodeHelper._handle_script"},
                         Row{"gcode/restart", "GCodeHelper._handle_restart"}, Row{"gcode/firmware_restart", "GCodeHelper._handle_firmware_restart"},
                         Row{"gcode/subscribe_output", "GCodeHelper._handle_subscribe_output"}})
        wh->register_endpoint(r.path, shell_endpoint(r.site, 4));
    // QueryStatusHelper.__init__ (webhooks.py:459-470)
    for (const Row& r : {Row{"objects/list", "QueryStatusHelper._handle_list"}, Row{"objects/query", "QueryStatusHelper._handle_query"},
                         Row{"objects/subscribe", "QueryStatusHelper._handle_subscribe"}})
        wh->register_endpoint(r.path, shell_endpoint(r.site, 4));
}

}  // namespace ph::kc
