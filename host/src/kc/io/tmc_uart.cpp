// SPDX-License-Identifier: GPL-3.0-only
// K/extras/tmc_uart.py; see tmc_uart.h.
#include "tmc_uart.h"

#include <string>
#include <utility>
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>

namespace ph::kc {

namespace {
constexpr int kTmcBaudRate = 40000;       // tmc_uart.py:73
constexpr int kTmcBaudRateAvr = 9000;     // tmc_uart.py:74

bool starts_with(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }
}  // namespace

int tmc_uart_baud(const std::string& mcu_constant) {
    if (starts_with(mcu_constant, "atmega") || starts_with(mcu_constant, "at90usb")) return kTmcBaudRateAvr;
    return kTmcBaudRate;
}

std::shared_ptr<Mutex> PrinterTMCUartMutexes::mutex_for(Printer& printer, McuModel& mcu) {
    auto it = mcu_to_mutex_.find(&mcu);
    if (it == mcu_to_mutex_.end()) it = mcu_to_mutex_.emplace(&mcu, printer.reactor().mutex()).first;
    return it->second;
}

std::shared_ptr<Mutex> lookup_tmc_uart_mutex(Printer& printer, McuModel& mcu) {
    std::shared_ptr<PrinterTMCUartMutexes> pmutexes;
    ModulePtr found = printer.lookup_object("tmc_uart", nullptr);
    if (found) {
        pmutexes = std::static_pointer_cast<PrinterTMCUartMutexes>(found);
    } else {
        pmutexes = std::make_shared<PrinterTMCUartMutexes>();
        printer.add_object("tmc_uart", pmutexes, lbl::LookupTmcUartMutex);
    }
    return pmutexes->mutex_for(printer, mcu);
}

TmcUartBitbang::TmcUartBitbang(Printer& printer, KcPinParams& rx_pin_params, KcPinParams& tx_pin_params, const PyVal& select_pins_desc) {
    mcu_ = dynamic_cast<McuModel*>(rx_pin_params.chip);
    if (!mcu_) throw KcError("tmc uart pin " + rx_pin_params.p.pin + " is not on an mcu");
    mutex_ = lookup_tmc_uart_mutex(printer, *mcu_);
    pullup_ = rx_pin_params.p.pullup;
    rx_pin_ = rx_pin_params.p.pin;
    tx_pin_ = tx_pin_params.p.pin;
    oid_ = mcu_->create_oid();
    cmd_queue_ = mcu_->alloc_command_queue();
    if (!is_none(select_pins_desc)) throw NotPortedError("MCU_TMC_uart_bitbang.__init__ (select_pins)", 4);
    mcu_->register_config_callback([this] { build_config(); });
}

void TmcUartBitbang::build_config() {
    int baud = tmc_uart_baud(mcu_->get_constant("MCU").value_or(std::string()));
    int64_t bit_ticks = mcu_->seconds_to_clock(1. / static_cast<double>(baud));
    mcu_->add_config_cmd("config_tmcuart oid=" + std::to_string(oid_) + " rx_pin=" + rx_pin_ + " pull_up=" + std::to_string(pullup_) + " tx_pin=" + tx_pin_ +
                         " bit_time=" + std::to_string(bit_ticks));
    tmcuart_send_cmd_ = mcu_->lookup_query_command("tmcuart_send oid=%c write=%*s read=%c", "tmcuart_response oid=%c read=%*s", oid_, cmd_queue_, true);
}

std::optional<int> TmcUartBitbang::register_instance(KcPinParams& rx_pin_params, KcPinParams& tx_pin_params, const PyVal& select_pins_desc, int addr) {
    // an instance is never built over a mux in this port, so the mux of the shared object is always absent
    if (rx_pin_params.p.pin != rx_pin_ || tx_pin_params.p.pin != tx_pin_ || !is_none(select_pins_desc)) throw ConfigError("Shared TMC uarts must use the same pins");
    std::optional<int> instance_id;
    auto key = std::make_pair(instance_id, addr);
    if (instances_.count(key)) throw ConfigError("Shared TMC uarts need unique address or select_pins polarity");
    instances_[key] = true;
    return instance_id;
}

void TmcUartBitbang::reg_read() { throw NotPortedError("MCU_TMC_uart_bitbang.reg_read", 4); }
void TmcUartBitbang::reg_write() { throw NotPortedError("MCU_TMC_uart_bitbang.reg_write", 4); }

TmcUartLookup lookup_tmc_uart_bitbang(Config& config, int max_addr) {
    Printer& printer = config.get_printer();
    ChipRegistry& ppins = printer.pins();
    KcPinParams* rx_pin_params = &ppins.lookup_pin(as_str(config.get("uart_pin")), false, true, std::string("tmc_uart_rx"));
    PyVal tx_pin_desc = config.get("tx_pin", PyVal::none());
    KcPinParams* tx_pin_params = rx_pin_params;
    if (!is_none(tx_pin_desc)) tx_pin_params = &ppins.lookup_pin(as_str(tx_pin_desc), false, false, std::string("tmc_uart_tx"));
    if (rx_pin_params->chip != tx_pin_params->chip) throw PinError("TMC uart rx and tx pins must be on the same mcu");
    PyVal select_pins_desc = config.getlist("select_pins", PyVal::none());
    int addr = static_cast<int>(as_int(config.getint("uart_address", PyVal::integer(0), PyNum::integer(0), PyNum::integer(max_addr))));
    std::shared_ptr<TmcUartBitbang> mcu_uart = std::static_pointer_cast<TmcUartBitbang>(rx_pin_params->user);
    if (!mcu_uart) {
        mcu_uart = std::make_shared<TmcUartBitbang>(printer, *rx_pin_params, *tx_pin_params, select_pins_desc);
        rx_pin_params->user = mcu_uart;
    }
    TmcUartLookup out;
    out.instance_id = mcu_uart->register_instance(*rx_pin_params, *tx_pin_params, select_pins_desc, addr);
    out.addr = addr;
    out.uart = std::move(mcu_uart);
    return out;
}

}  // namespace ph::kc
