// SPDX-License-Identifier: GPL-3.0-only
// CommandWrapper and QueryCommand (contract 4.12): serialhdl.CommandWrapper (serialhdl.py:82-96) and the file-output form of CommandQueryWrapper, over the
// Dictionary of their McuModel; the three McuModel lookups that build them. A msgproto error gets the prefix "mcu '<name>': " of the MCU that raised it.
#include <ph/kc/cmdenc.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/mcu_msg.h>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

ProtocolError mcu_error(McuModel& mcu, const std::string& what) { return ProtocolError("mcu '" + mcu.name() + "': " + what); }

// MessageParser.lookup_command (msgproto.py:309-318) in the dictionary of mcu
const MsgDef* find_command(McuModel& mcu, const std::string& msgformat) {
    std::string err;
    const MsgDef* def = CommandEncoder(mcu.dictionary()).lookup_command(msgformat, &err);
    if (def == nullptr) throw mcu_error(mcu, err);
    return def;
}

// respformat.split()[0]: the lookup has already refused a text without a first word
std::string first_word(const std::string& text) {
    size_t from = text.find_first_not_of(" \t\n\r\f\v");
    size_t to = text.find_first_of(" \t\n\r\f\v", from);
    return from == std::string::npos ? std::string() : text.substr(from, to == std::string::npos ? std::string::npos : to - from);
}

}  // namespace

CommandWrapper::CommandWrapper(McuModel& mcu, const std::string& msgformat, std::optional<uint32_t> cq)
    : mcu_(&mcu), def_(find_command(mcu, msgformat)), msgtag_(static_cast<uint32_t>(def_->id)), cq_(cq ? *cq : 0) {}

void CommandWrapper::send(const std::vector<CmdValue>& data, uint64_t minclock, uint64_t reqclock) {
    McuMsg msg;
    msg.cq = cq_;
    msg.min_clock = minclock;
    msg.req_clock = reqclock;
    std::string err;
    if (!CommandEncoder(mcu_->dictionary()).encode(*def_, data, msg.bytes, &err)) throw mcu_error(*mcu_, err);
    mcu_->sink().send(msg);
}

void CommandWrapper::send_wait_ack(const std::vector<CmdValue>&, uint64_t, uint64_t) {
    throw NotPortedError("CommandWrapper.send_wait_ack", 5);
}

uint32_t CommandWrapper::msgtag() const { return msgtag_; }

uint32_t CommandWrapper::command_queue() const { return cq_; }

// CommandQueryWrapper.__init__: both formats are looked up, the request first; oid and is_async only matter to a send, which a file-mode query never reaches
QueryCommand::QueryCommand(McuModel& mcu, const std::string& msgformat, const std::string& respformat, std::optional<int>, std::optional<uint32_t> cq, bool)
    : cmd_(mcu, msgformat, cq) {
    find_command(mcu, respformat);
    response_ = first_word(respformat);
}

void QueryCommand::send(const std::vector<CmdValue>&, uint64_t, uint64_t) { throw NotPortedError("QueryCommand.send", 5); }

CommandWrapper McuModel::lookup_command(const std::string& msgformat, std::optional<uint32_t> cq) { return CommandWrapper(*this, msgformat, cq); }

// msgparser.error only: any other exception goes through
std::optional<CommandWrapper> McuModel::try_lookup_command(const std::string& msgformat) {
    try {
        return lookup_command(msgformat);
    } catch (const ProtocolError&) {
        return std::nullopt;
    }
}

QueryCommand McuModel::lookup_query_command(const std::string& msgformat, const std::string& respformat, std::optional<int> oid, std::optional<uint32_t> cq,
                                            bool is_async) {
    return QueryCommand(*this, msgformat, respformat, oid, cq, is_async);
}

}  // namespace ph::kc
