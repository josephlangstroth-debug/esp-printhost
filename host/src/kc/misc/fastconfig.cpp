// SPDX-License-Identifier: GPL-3.0-only
// [fastconfig] (R/fastconfig.py:22-35; F2c 3.4): reads nothing and registers the connect handler. The Python body deep-copies the configfile status without
// the two save keys, which has no recorded effect inside the cut (contract 6.4), so the body is empty.
#include <ph/kc/config.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <memory>

namespace ph::kc {
namespace {

class ImmutablePrinterConfigStatusWrapper : public Module {
public:
    ImmutablePrinterConfigStatusWrapper(Printer& printer, Config&) {
        printer.register_event_handler("klippy:connect", lbl::ImmutablePrinterConfigStatusWrapperHandleConnect, [](const EventArgs&) {});
    }
    const char* class_label() const override { return "ImmutablePrinterConfigStatusWrapper"; }
    bool has_get_status() const override { return true; }
};

}  // namespace

ModulePtr make_fastconfig(Printer& printer, Config& config) { return std::make_shared<ImmutablePrinterConfigStatusWrapper>(printer, config); }

}  // namespace ph::kc
