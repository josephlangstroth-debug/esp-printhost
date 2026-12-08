// SPDX-License-Identifier: GPL-3.0-only
// K/extras/tmc2209.py (TMC2209) with the helpers it calls in K/extras/tmc.py (TMCVirtualPinHelper, TMCCommandHelper, TMCErrorCheck data, TMCMicrostepHelper,
// TMCStealthchopHelper, TMCVcoolthrsHelper) and K/extras/tmc2130.py (TMCCurrentHelper): contract 6.3 and F2b 3.11. The Python helper classes are file-local functions of
// tmc2209.cpp; the constructor calls them in the order of the Python. The register access, the enable handling, the error checks and the command bodies run after the
// cut and are shells of plan 4 (D2).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/units/stepper.h>
#include <ph/kc/units/stepper_enable.h>
#include "tmc_fields.h"
#include "tmc_uart.h"

namespace ph::kc {

// tmc2209.py:57-106: registry name `tmc2209 <name>`, class label TMC2209
class Tmc2209 : public Module {
public:
    static constexpr const char* kLabel = "TMC2209";
    // the order of reads and registrations of F2b 3.11 steps 1-9
    explicit Tmc2209(Config& config);
    Tmc2209(const Tmc2209&) = delete;                         // the registered handlers and commands point at this object
    Tmc2209& operator=(const Tmc2209&) = delete;
    ~Tmc2209() override;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }     // tmc2209.py:73 (get_status = cmdhelper.get_status)

    class VirtualPinChip;                                    // TMCVirtualPinHelper registered as the pin chip tmc2209_<stepper> (tmc2209.cpp)
    const FieldHelper& fields() const { return fields_; }
    FieldHelper& fields() { return fields_; }

    // the DRV_STATUS entry of TMCErrorCheck (tmc.py:119-130): [last_value, reg_name, mask, err_mask, cs_actual_mask]
    struct RegInfo {
        uint32_t last_value;
        std::string reg;
        uint32_t mask, err_mask, cs_actual_mask;
    };
    RegInfo drv_status_info() const { return drv_status_; }

    // tmc.py:379-384 (_handle_mcu_identify) and :391-408 (_handle_connect, without the register init, which sends nothing in file mode)
    void handle_mcu_identify();
    void handle_connect();
    int64_t toff() const { return toff_; }                   // self.toff: 0 until the shared-enable branch of handle_connect runs

    // shells of plan 4
    [[noreturn]] void reg_read();                            // NotPortedError("MCU_TMC_uart.get_register", 4)
    [[noreturn]] void reg_write();                           // NotPortedError("MCU_TMC_uart.set_register", 4)
    [[noreturn]] void do_enable();                           // NotPortedError("TMCCommandHelper._do_enable", 4)
    [[noreturn]] void do_disable();                          // NotPortedError("TMCCommandHelper._do_disable", 4)
    [[noreturn]] void start_checks();                        // NotPortedError("TMCErrorCheck.start_checks", 4)
    [[noreturn]] void cmd_SET_TMC_FIELD();                   // NotPortedError("TMCCommandHelper.cmd_SET_TMC_FIELD", 4)
    [[noreturn]] void cmd_INIT_TMC();                        // NotPortedError("TMCCommandHelper.cmd_INIT_TMC", 4)
    [[noreturn]] void cmd_SET_TMC_CURRENT();                 // NotPortedError("TMCCommandHelper.cmd_SET_TMC_CURRENT", 4)
    [[noreturn]] void cmd_DUMP_TMC();                        // NotPortedError("TMCCommandHelper.cmd_DUMP_TMC", 4)

private:
    Printer* printer_ = nullptr;
    FieldHelper fields_;
    TmcUartLookup uart_;
    std::string name_;                                       // last word of the section name
    std::string stepper_name_;                               // the words after the first, joined by one space
    std::unique_ptr<VirtualPinChip> virtual_pin_;
    RegInfo drv_status_{0, std::string(), 0, 0, 0};
    std::shared_ptr<PrinterStepperEnable> stepper_enable_;
    McuStepper* stepper_ = nullptr;
    int64_t toff_ = 0;
};

// tmc2209.py:108-109: the table row `tmc2209`, load_config_prefix
ModulePtr tmc2209_load_config_prefix(Printer& printer, Config& config);

}  // namespace ph::kc
