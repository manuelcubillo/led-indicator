/**
 * @file command_parser.cpp
 * @brief Tokenizer and grammar for the BLE text protocol.
 */
#include "command_parser.h"
#include "config.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace {

constexpr size_t kMaxTokens = 8;

/** Lower-case a string in place. */
void toLower(char* s) {
    for (; *s; ++s) *s = static_cast<char>(tolower(static_cast<unsigned char>(*s)));
}

/** Split `buf` on whitespace. Returns the number of tokens found. */
size_t tokenize(char* buf, char* tokens[], size_t maxTokens) {
    size_t n = 0;
    char* save = nullptr;
    for (char* t = strtok_r(buf, " \t\r\n", &save); t && n < maxTokens;
         t = strtok_r(nullptr, " \t\r\n", &save)) {
        tokens[n++] = t;
    }
    return n;
}

/** Strict unsigned integer parse: the whole token must be digits. */
bool parseUInt(const char* s, uint64_t& out) {
    if (!s || !*s) return false;
    char* end = nullptr;
    out = strtoull(s, &end, 10);
    return *end == '\0' && isdigit(static_cast<unsigned char>(s[0]));
}

/** Strict signed integer parse. */
bool parseInt(const char* s, int64_t& out) {
    if (!s || !*s) return false;
    char* end = nullptr;
    out = strtoll(s, &end, 10);
    return *end == '\0' && end != s;
}

/** Map a target token to an LED. Returns false if unknown. */
bool parseTarget(const char* t, Command& cmd) {
    if (strcmp(t, "all") == 0)    { cmd.allLeds = true;        return true; }
    if (strcmp(t, "red") == 0)    { cmd.led = LedId::Red;     return true; }
    if (strcmp(t, "yellow") == 0) { cmd.led = LedId::Yellow;  return true; }
    if (strcmp(t, "blue") == 0)   { cmd.led = LedId::Blue;    return true; }
    return false;
}

Command invalid(const char* why) {
    Command c;
    c.error = why;
    return c;
}

/** "<target> <action> [arg]" */
Command parseLed(char* tok[], size_t n) {
    Command cmd;
    if (!parseTarget(tok[0], cmd)) return invalid("unknown command");
    if (n < 2)                     return invalid("missing action");

    const char* action = tok[1];
    uint64_t v = 0;

    if (strcmp(action, "on") == 0)  { cmd.type = CommandType::LedOn;  return cmd; }
    if (strcmp(action, "off") == 0) { cmd.type = CommandType::LedOff; return cmd; }

    if (strcmp(action, "blink") == 0) {
        cmd.type  = CommandType::LedBlink;
        cmd.value = 1000;
        if (n >= 3) {
            if (!parseUInt(tok[2], v)) return invalid("bad blink period");
            cmd.value = static_cast<uint32_t>(v);
        }
        return cmd;
    }

    if (strcmp(action, "bright") == 0) {
        if (n < 3 || !parseUInt(tok[2], v) || v > 100) return invalid("bright needs 0-100");
        cmd.type  = CommandType::LedBright;
        cmd.value = static_cast<uint32_t>(v);
        return cmd;
    }

    return invalid("unknown action");
}

/** "time <epoch> [offset_min]" */
Command parseTime(char* tok[], size_t n) {
    Command cmd;
    int64_t epoch = 0, offset = 0;
    if (n < 2 || !parseInt(tok[1], epoch) || epoch < cfg::MIN_VALID_EPOCH)
        return invalid("bad epoch");
    if (n >= 3 && (!parseInt(tok[2], offset) || offset < -720 || offset > 840))
        return invalid("bad utc offset");
    cmd.type        = CommandType::SetTime;
    cmd.epoch       = epoch;
    cmd.tzOffsetMin = static_cast<int32_t>(offset);
    return cmd;
}

/** "sleep <start> <end>" or "sleep off" */
Command parseSleep(char* tok[], size_t n) {
    Command cmd;
    if (n >= 2 && strcmp(tok[1], "off") == 0) {
        cmd.type = CommandType::DisableSchedule;
        return cmd;
    }
    uint64_t s = 0, e = 0;
    if (n < 3 || !parseUInt(tok[1], s) || !parseUInt(tok[2], e) || s > 23 || e > 23 || s == e)
        return invalid("sleep needs <start 0-23> <end 0-23>");
    cmd.type      = CommandType::SetSchedule;
    cmd.startHour = static_cast<uint8_t>(s);
    cmd.endHour   = static_cast<uint8_t>(e);
    return cmd;
}

/** "<signal> on|off" (tok[0] already known to be a signal name). */
Command parseSignalSet(char* tok[], size_t n, SignalId id) {
    Command cmd;
    cmd.signal = id;
    if (n < 2) return invalid("signal needs on|off");
    if (strcmp(tok[1], "on") == 0)       cmd.value = 1;
    else if (strcmp(tok[1], "off") == 0) cmd.value = 0;
    else return invalid("signal needs on|off");
    cmd.type = CommandType::SignalSet;
    return cmd;
}

/**
 * "cfg <signal> <led|none> <on|blink> [period_ms] [bright] [duration_s]"
 * "cfg timeout <s>"
 */
Command parseCfg(char* tok[], size_t n) {
    Command cmd;
    uint64_t v = 0;

    if (n >= 2 && strcmp(tok[1], "timeout") == 0) {
        if (n < 3 || !parseUInt(tok[2], v) || v > SignalManager::kMaxTimeoutS)
            return invalid("cfg timeout needs 0-3600 s");
        cmd.type  = CommandType::SignalTimeout;
        cmd.value = static_cast<uint32_t>(v);
        return cmd;
    }

    if (n < 4 || !SignalManager::parse(tok[1], cmd.signal))
        return invalid("cfg <mic|cam|dnd> <led|none> <on|blink> [ms] [bright] [dur_s]");

    SignalConfig& c = cmd.sigCfg;
    if (strcmp(tok[2], "none") == 0) {
        c.led = SignalConfig::kNoLed;
    } else {
        Command t;
        if (!parseTarget(tok[2], t) || t.allLeds) return invalid("cfg led: red|yellow|blue|none");
        c.led = static_cast<uint8_t>(t.led);
    }

    if (strcmp(tok[3], "on") == 0)         c.mode = LedMode::On;
    else if (strcmp(tok[3], "blink") == 0) c.mode = LedMode::Blink;
    else return invalid("cfg mode: on|blink");

    if (n >= 5) {
        if (!parseUInt(tok[4], v) || v < cfg::BLINK_MIN_MS || v > cfg::BLINK_MAX_MS)
            return invalid("cfg period: 50-10000 ms");
        c.periodMs = static_cast<uint32_t>(v);
    }
    if (n >= 6) {
        if (!parseUInt(tok[5], v) || v > 100) return invalid("cfg bright: 0-100");
        c.brightness = static_cast<uint8_t>(v);
    }
    if (n >= 7) {
        if (!parseUInt(tok[6], v) || v > SignalManager::kMaxDurationS)
            return invalid("cfg duration: 0-86400 s");
        c.durationS = static_cast<uint32_t>(v);
    }
    cmd.type = CommandType::SignalCfg;
    return cmd;
}

}  // namespace

Command CommandParser::parse(const char* line) {
    if (!line) return invalid("empty");

    // Work on a bounded local copy: strtok_r modifies its input.
    char buf[cfg::CMD_MAX_LEN + 1];
    strncpy(buf, line, cfg::CMD_MAX_LEN);
    buf[cfg::CMD_MAX_LEN] = '\0';
    toLower(buf);

    char* tok[kMaxTokens] = {};
    const size_t n = tokenize(buf, tok, kMaxTokens);
    if (n == 0) return invalid("empty");

    if (strcmp(tok[0], "status") == 0) {
        Command c;
        c.type = CommandType::Status;
        return c;
    }
    if (strcmp(tok[0], "time") == 0)  return parseTime(tok, n);
    if (strcmp(tok[0], "sleep") == 0) return parseSleep(tok, n);
    if (strcmp(tok[0], "cfg") == 0)   return parseCfg(tok, n);
    SignalId sig;
    if (SignalManager::parse(tok[0], sig)) return parseSignalSet(tok, n, sig);
    return parseLed(tok, n);
}
