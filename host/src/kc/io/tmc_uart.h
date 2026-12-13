// SPDX-License-Identifier: GPL-3.0-only
// K/extras/tmc_uart.py: the per-MCU mutexes (:61-71), MCU_TMC_uart_bitbang (:78-120) and lookup_tmc_uart_bitbang (:189-209) as far as the config phase goes (contract 6.3,
// F2b 3.11). The datagram building and the register access (:121-186, :223-250) run after the cut and are shells of plan 4 (D2).
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/reactor.h>

namespace ph::kc {

class Printer;

// tmc_uart.py:73-74 and 94-98: 9000 when the MCU constant "MCU" starts with atmega or at90usb, else 40000 (the text is "" when the constant is absent)
int tmc_uart_baud(const std::string& mcu_constant);

// tmc_uart.py:61-71: registry name `tmc_uart`, class PrinterTMCUartMutexes (no get_status); one reactor mutex per MCU
class PrinterTMCUartMutexes : public Module {
public:
    static constexpr const char* kLabel = "PrinterTMCUartMutexes";
    const char* class_label() const override { return kLabel; }
    // pmutexes.mcu_to_mutex.get(mcu), created through the reactor on the first request (tmc_uart.py:68-70)
    std::shared_ptr<Mutex> mutex_for(Printer& printer, McuModel& mcu);
private:
    std::map<const McuModel*, std::shared_ptr<Mutex>> mcu_to_mutex_;
};

// tmc_uart.py:63-71: `lookup_object('tmc_uart', None)`, else a new PrinterTMCUartMutexes added through add_object (E row `add_object tmc_uart`, by lookup_tmc_uart_mutex)
std::shared_ptr<Mutex> lookup_tmc_uart_mutex(Printer& printer, McuModel& mcu);

// tmc_uart.py:78-120, shared by every driver on one uart pin (it lives in KcPinParams::user of the rx pin, the Python's rx_pin_params['class'])
class TmcUartBitbang {
public:
    // :79-92 in order: the mutex, create_oid, alloc_command_queue, then the config callback. `select_pins_desc` is the value of the select_pins option (None or a tuple):
    // a tuple needs MCU_analog_mux and is NotPortedError("MCU_TMC_uart_bitbang.__init__ (select_pins)", 4), raised where the Python builds the mux (after the oid and the queue)
    TmcUartBitbang(Printer& printer, KcPinParams& rx_pin_params, KcPinParams& tx_pin_params, const PyVal& select_pins_desc);
    TmcUartBitbang(const TmcUartBitbang&) = delete;           // the registered config callback points at this object
    TmcUartBitbang& operator=(const TmcUartBitbang&) = delete;
    // :106-120: ConfigError "Shared TMC uarts must use the same pins" and "Shared TMC uarts need unique address or select_pins polarity"; returns the instance id (None without a mux)
    std::optional<int> register_instance(KcPinParams& rx_pin_params, KcPinParams& tx_pin_params, const PyVal& select_pins_desc, int addr);
    // :93-105 (the registered callback): config_tmcuart and the tmcuart_send query lookup
    void build_config();
    McuModel& mcu() const { return *mcu_; }
    const std::shared_ptr<Mutex>& mutex() const { return mutex_; }
    int oid() const { return oid_; }

    // shells of plan 4: the datagram exchange (tmc_uart.py:121-186)
    [[noreturn]] void reg_read();                              // NotPortedError("MCU_TMC_uart_bitbang.reg_read", 4)
    [[noreturn]] void reg_write();                             // NotPortedError("MCU_TMC_uart_bitbang.reg_write", 4)

private:
    McuModel* mcu_ = nullptr;
    std::shared_ptr<Mutex> mutex_;
    int pullup_ = 0;
    std::string rx_pin_, tx_pin_;
    int oid_ = 0;
    uint32_t cmd_queue_ = 0;
    std::map<std::pair<std::optional<int>, int>, bool> instances_;
    std::optional<QueryCommand> tmcuart_send_cmd_;
};

// tmc_uart.py:189-209 (lookup_tmc_uart_bitbang); the result of MCU_TMC_uart.__init__'s call (:218-219)
struct TmcUartLookup {
    std::optional<int> instance_id;
    int addr = 0;
    std::shared_ptr<TmcUartBitbang> uart;
};
// Reads uart_pin (required, can_pullup, share type tmc_uart_rx), tx_pin (None), select_pins (None) and uart_address (0, 0..max_addr) in that order.
// PinError "TMC uart rx and tx pins must be on the same mcu".
TmcUartLookup lookup_tmc_uart_bitbang(Config& config, int max_addr);

}  // namespace ph::kc
