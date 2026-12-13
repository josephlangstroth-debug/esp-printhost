// SPDX-License-Identifier: GPL-3.0-only
// [pause_resume] (K/extras/pause_resume.py:8-32; F2c 3.9): the constructor, handle_connect (the lookup of virtual_sdcard) real; the four commands and the
// three webhooks endpoints are shells.
#include "virtual_sdcard.h"
#include "shell.h"
#include <ph/kc/config.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/webhooks.h>
#include <memory>

namespace ph::kc {
namespace {

class PauseResume : public Module {
public:
    PauseResume(Printer& printer, Config& config) {
        recover_velocity_ = as_real(config.getfloat("recover_velocity", PyVal::real(50.0)));
        // handle_connect (pause_resume.py:33-34): the object lives in the registry for the whole run, so the handler may capture it
        printer.register_event_handler("klippy:connect", lbl::PauseResumeHandleConnect, [this, &printer](const EventArgs&) {
            v_sd_ = printer.lookup_object("virtual_sdcard", nullptr);
        });
        GCodeDispatch& gcode = printer.gcode();
        gcode.register_command("PAUSE", lbl::PauseResumeCmdPAUSE, shell_handler(lbl::PauseResumeCmdPAUSE, 4), false, "Pauses the current print");
        gcode.register_command("RESUME", lbl::PauseResumeCmdRESUME, shell_handler(lbl::PauseResumeCmdRESUME, 4), false, "Resumes the print from a pause");
        gcode.register_command("CLEAR_PAUSE", lbl::PauseResumeCmdCLEARPAUSE, shell_handler(lbl::PauseResumeCmdCLEARPAUSE, 4), false,
                               "Clears the current paused state without resuming the print");
        gcode.register_command("CANCEL_PRINT", lbl::PauseResumeCmdCANCELPRINT, shell_handler(lbl::PauseResumeCmdCANCELPRINT, 4), false, "Cancel the current print");
        std::shared_ptr<WebHooks> webhooks = printer.lookup_as<WebHooks>("webhooks");
        webhooks->register_endpoint("pause_resume/cancel", shell_endpoint(lbl::PauseResumeHandleCancelRequest, 4));
        webhooks->register_endpoint("pause_resume/pause", shell_endpoint(lbl::PauseResumeHandlePauseRequest, 4));
        webhooks->register_endpoint("pause_resume/resume", shell_endpoint(lbl::PauseResumeHandleResumeRequest, 4));
    }
    const char* class_label() const override { return "PauseResume"; }
    bool has_get_status() const override { return true; }
private:
    double recover_velocity_ = 50.0;
    ModulePtr v_sd_;   // set by handle_connect: virtual_sdcard, or nothing when the printer has none
};

}  // namespace

ModulePtr make_pause_resume(Printer& printer, Config& config) { return std::make_shared<PauseResume>(printer, config); }

}  // namespace ph::kc
