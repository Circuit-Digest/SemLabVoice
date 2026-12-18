#include "SemLabVoice.h"

#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------------------------------------
// Small text helpers. No heap, and nothing beyond what every Arduino core has.

static char lowerOf(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

// Names compare without case, as the module compares them
static bool sameName(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (lowerOf(*a) != lowerOf(*b)) return false;
        a++;
        b++;
    }
    return *a == *b;
}

static const char* skipSpace(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

// p is at an opening quote. Copies the text without its escapes into out (which may be the text itself: the
// copy is never longer) and returns where the string ends: after the closing quote, or at the end of a line
// that was cut. NULL when p is no string, or the text does not fit out.
static const char* parseQuoted(const char* p, char* out, size_t size) {
    if (*p != '"') return NULL;
    p++;
    size_t n = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) {
            c = *p++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'r') c = '\r';
            else if (c == 'b' || c == 'f') c = ' ';
            else if (c == 'u') {
                // A character by its number: kept when it is plain ASCII, else shown as a question mark
                unsigned int code = 0;
                uint8_t digits = 0;
                while (digits < 4 && *p) {
                    const char h = lowerOf(*p);
                    if (h >= '0' && h <= '9') code = code * 16 + (unsigned int)(h - '0');
                    else if (h >= 'a' && h <= 'f') code = code * 16 + (unsigned int)(h - 'a' + 10);
                    else break;
                    p++;
                    digits++;
                }
                c = (code >= 0x20 && code < 0x7F) ? (char)code : '?';
            }
        }
        if (out) {
            if (n + 1 >= size) return NULL;
            out[n++] = c;
        }
    }
    // Where it ends is settled first: read in place, the end mark below can land on the closing quote
    const char* end = *p == '"' ? p + 1 : p;
    if (out) out[n] = 0;
    return end;
}

// p is at the start of a JSON value. Returns where it ends.
static const char* skipValue(const char* p) {
    if (*p == '"') {
        const char* end = parseQuoted(p, NULL, 0);
        return end ? end : p + strlen(p);
    }
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (*p) {
            if (*p == '"') {
                const char* end = parseQuoted(p, NULL, 0);
                if (!end) return p + strlen(p);
                p = end;
                continue;
            }
            if (*p == '{' || *p == '[') depth++;
            if (*p == '}' || *p == ']') {
                depth--;
                if (depth == 0) return p + 1;
            }
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

// Reads one field of an AT line up to the next comma. Returns where the next field starts, or the line's end.
static const char* readField(const char* p, char* out, size_t size) {
    size_t n = 0;
    while (*p && *p != ',') {
        if (n + 1 < size) out[n++] = *p;
        p++;
    }
    out[n] = 0;
    return *p == ',' ? p + 1 : p;
}

// "+EVT:<name>" or "+EVT:<name>,<fields>"
static bool eventIs(const char* line, const char* name) {
    const size_t n = strlen(name);
    return strncmp(line + 5, name, n) == 0 && (line[5 + n] == ',' || line[5 + n] == 0);
}

// A whole number as text. out holds at least 12 characters. Returns its length.
static size_t formatUnsigned(char* out, unsigned long value) {
    char digits[11];
    size_t n = 0;
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    for (size_t i = 0; i < n; i++) out[i] = digits[n - 1 - i];
    out[n] = 0;
    return n;
}

// A number with up to 6 decimals, without zeros at its end ("61.25", "-3", "0.5"). out holds at least 24
// characters. Arduino cores differ in how they print a float, so the library does it itself.
static void formatDecimal(char* out, double value, uint8_t decimals) {
    if (decimals > 6) decimals = 6;
    size_t n = 0;
    if (value < 0) {
        out[n++] = '-';
        value = -value;
    }
    if (value > 4000000000.0) value = 4000000000.0;
    unsigned long scale = 1;
    for (uint8_t i = 0; i < decimals; i++) scale *= 10;
    unsigned long whole = (unsigned long)value;
    unsigned long part = (unsigned long)((value - (double)whole) * (double)scale + 0.5);
    if (part >= scale) {
        whole++;
        part = 0;
    }
    n += formatUnsigned(out + n, whole);
    if (part) {
        char digits[7];
        for (uint8_t i = 0; i < decimals; i++) {
            digits[decimals - 1 - i] = (char)('0' + part % 10);
            part /= 10;
        }
        uint8_t keep = decimals;
        while (keep && digits[keep - 1] == '0') keep--;
        out[n++] = '.';
        for (uint8_t i = 0; i < keep; i++) out[n++] = digits[i];
    }
    out[n] = 0;
    if (n == 2 && out[0] == '-' && out[1] == '0') {
        out[0] = '0';  // A small negative that rounds to nothing is 0, not -0
        out[1] = 0;
    }
}

// The hash that tells whether the module's copy of a tool is this sketch's: FNV-1a over the line's characters,
// spaces outside quotes left out, since the module stores a schema without them
static const uint32_t kHashStart = 2166136261UL;

static void hashChar(uint32_t& hash, bool& inQuotes, bool& escaped, char c) {
    if (inQuotes) {
        if (escaped) escaped = false;
        else if (c == '\\') escaped = true;
        else if (c == '"') inQuotes = false;
    } else {
        if (c == ' ' || c == '\t') return;
        if (c == '"') inQuotes = true;
    }
    hash ^= (uint8_t)c;
    hash *= 16777619UL;
}

static void hashText(uint32_t& hash, bool& inQuotes, bool& escaped, const char* text) {
    while (*text) hashChar(hash, inQuotes, escaped, *text++);
}

// A string as the module quotes it in a reply: \" and \\ escaped, a line break as a space
static void hashQuoted(uint32_t& hash, bool& inQuotes, bool& escaped, const char* text) {
    hashChar(hash, inQuotes, escaped, '"');
    for (; *text; text++) {
        if (*text == '"' || *text == '\\') {
            hashChar(hash, inQuotes, escaped, '\\');
            hashChar(hash, inQuotes, escaped, *text);
        } else if (*text == '\r' || *text == '\n') {
            hashChar(hash, inQuotes, escaped, ' ');
        } else {
            hashChar(hash, inQuotes, escaped, *text);
        }
    }
    hashChar(hash, inQuotes, escaped, '"');
}

// What the module calls each SemLabVoice::Kind
static const char* const kKindNames[] = {"OUT", "PWM", "IN", "VALUE"};

// ---------------------------------------------------------------------------------------------------------
// SemLabArgs

const char* SemLabArgs::find(const char* key) const {
    if (!json_) return NULL;
    const char* p = skipSpace(json_);
    if (*p != '{') return NULL;
    p = skipSpace(p + 1);
    const size_t key_len = strlen(key);
    while (*p == '"') {
        // The key as written: keys with escapes in them are not looked for
        const char* name = p + 1;
        const char* end = parseQuoted(p, NULL, 0);
        if (!end || end == name) return NULL;
        const bool match = (size_t)(end - 1 - name) == key_len && strncmp(name, key, key_len) == 0;
        p = skipSpace(end);
        if (*p != ':') return NULL;
        p = skipSpace(p + 1);
        if (match) return p;
        p = skipSpace(skipValue(p));
        if (*p != ',') return NULL;
        p = skipSpace(p + 1);
    }
    return NULL;
}

long SemLabArgs::getInt(const char* key, long fallback) const {
    const char* v = find(key);
    if (!v) return fallback;
    if (*v == '"') v++;  // Some models send a number as text
    if (strncmp(v, "true", 4) == 0) return 1;
    if (strncmp(v, "false", 5) == 0) return 0;
    char* end = NULL;
    const double value = strtod(v, &end);  // 22.0 and 2e1 are whole numbers too
    return end == v ? fallback : (long)(value < 0 ? value - 0.5 : value + 0.5);
}

float SemLabArgs::getFloat(const char* key, float fallback) const {
    const char* v = find(key);
    if (!v) return fallback;
    if (*v == '"') v++;
    char* end = NULL;
    const double value = strtod(v, &end);
    return end == v ? fallback : (float)value;
}

bool SemLabArgs::getBool(const char* key, bool fallback) const {
    const char* v = find(key);
    if (!v) return fallback;
    if (*v == '"') v++;
    if (strncmp(v, "true", 4) == 0 || strncmp(v, "on", 2) == 0) return true;
    if (strncmp(v, "false", 5) == 0 || strncmp(v, "off", 3) == 0) return false;
    char* end = NULL;
    const double value = strtod(v, &end);
    return end == v ? fallback : value != 0;
}

bool SemLabArgs::getString(const char* key, char* out, size_t size) const {
    if (!out || !size) return false;
    out[0] = 0;
    const char* v = find(key);
    if (!v || *v != '"') return false;
    if (!parseQuoted(v, out, size)) {
        out[0] = 0;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------
// SemLabResult

SemLabResult::SemLabResult(char* buffer, size_t size) : buf_(buffer), size_(size), len_(0), overflow_(false), closed_(false) {
    put('{');
}

void SemLabResult::put(char c) {
    if (len_ + 1 < size_) {
        buf_[len_++] = c;
    } else {
        overflow_ = true;
    }
}

void SemLabResult::put(const char* s) {
    while (*s) put(*s++);
}

void SemLabResult::putQuoted(const char* s) {
    put('"');
    for (; s && *s; s++) {
        if (*s == '"' || *s == '\\') {
            put('\\');
            put(*s);
        } else if ((unsigned char)*s < 0x20) {
            put(' ');  // A line break or a tab can't stand in a JSON string as it is
        } else {
            put(*s);
        }
    }
    put('"');
}

void SemLabResult::key(const char* k) {
    if (closed_) return;
    if (len_ > 1) put(',');
    putQuoted(k);
    put(':');
}

void SemLabResult::set(const char* k, long value) {
    if (closed_) return;
    key(k);
    char text[14];
    size_t n = 0;
    if (value < 0) text[n++] = '-';
    formatUnsigned(text + n, value < 0 ? 0UL - (unsigned long)value : (unsigned long)value);
    put(text);
}

void SemLabResult::set(const char* k, unsigned long value) {
    if (closed_) return;
    key(k);
    char text[12];
    formatUnsigned(text, value);
    put(text);
}

void SemLabResult::set(const char* k, double value, uint8_t decimals) {
    if (closed_) return;
    key(k);
    char text[24];
    formatDecimal(text, value, decimals);
    put(text);
}

void SemLabResult::set(const char* k, bool value) {
    if (closed_) return;
    key(k);
    put(value ? "true" : "false");
}

void SemLabResult::set(const char* k, const char* value) {
    if (closed_) return;
    key(k);
    putQuoted(value);
}

void SemLabResult::error(const char* text) {
    len_ = 0;
    overflow_ = false;
    closed_ = false;
    put('{');
    key("error");
    putQuoted(text);
}

void SemLabResult::raw(const char* json) {
    len_ = 0;
    overflow_ = false;
    put(json);
    closed_ = true;
}

const char* SemLabResult::json() {
    if (!closed_) {
        put('}');
        closed_ = true;
    }
    buf_[len_] = 0;
    return buf_;
}

// ---------------------------------------------------------------------------------------------------------
// SemLabVoice

SemLabVoice::SemLabVoice(Stream& port)
    : port_(port), lineLen_(0), lineTruncated_(false), lineComplete_(false), lineSerial_(0), lineHash_(kHashStart),
      hashInQuotes_(false), hashEscaped_(false), toolCount_(0), deviceCount_(0), onWake_(NULL), onTranscript_(NULL),
      onReply_(NULL), onState_(NULL), onEvent_(NULL), begun_(false), resync_(false), lastError_(kOk) {
    line_[0] = 0;
}

// --- sending

void SemLabVoice::send(const char* text) {
    port_.write((const uint8_t*)text, strlen(text));
}

void SemLabVoice::send(char c) {
    port_.write((uint8_t)c);
}

void SemLabVoice::sendQuoted(const char* text) {
    send('"');
    for (; text && *text; text++) {
        if (*text == '"' || *text == '\\') send('\\');
        send((*text == '\r' || *text == '\n') ? ' ' : *text);  // A command is one line
    }
    send('"');
}

void SemLabVoice::sendNumber(long value) {
    char text[14];
    size_t n = 0;
    if (value < 0) text[n++] = '-';
    formatUnsigned(text + n, value < 0 ? 0UL - (unsigned long)value : (unsigned long)value);
    send(text);
}

void SemLabVoice::sendDecimal(double value, uint8_t decimals) {
    char text[24];
    formatDecimal(text, value, decimals);
    send(text);
}

void SemLabVoice::endLine() {
    send("\r\n");
}

// --- receiving

// Takes what has arrived. True when line_ holds a whole line.
bool SemLabVoice::pollLine() {
    while (port_.available() > 0) {
        const int c = port_.read();
        if (c < 0) break;
        if (lineComplete_) {
            // The last line has been dealt with: this character starts the next
            lineComplete_ = false;
            lineLen_ = 0;
            lineTruncated_ = false;
            lineHash_ = kHashStart;
            hashInQuotes_ = false;
            hashEscaped_ = false;
            lineSerial_++;
        }
        if (c == '\r') continue;
        if (c == '\n') {
            line_[lineLen_] = 0;
            lineComplete_ = true;
            return true;
        }
        hashChar(lineHash_, hashInQuotes_, hashEscaped_, (char)c);
        if (lineLen_ + 1 < sizeof(line_)) {
            line_[lineLen_++] = (char)c;
        } else {
            lineTruncated_ = true;
        }
    }
    return false;
}

// Waits for the result of the command just sent. Events that arrive meanwhile are handled as they come.
bool SemLabVoice::finish(Capture* capture, unsigned long timeoutMs) {
    const unsigned long start = millis();
    while (millis() - start < timeoutMs) {
        if (pollLine()) {
            const int result = handleLine(capture);
            if (result == kLineOk) return true;
            if (result == kLineError) return false;
        } else {
            yield();
        }
    }
    lastError_ = kTimeout;
    return false;
}

int SemLabVoice::handleLine(Capture* capture) {
    if (lineLen_ == 0) return kLineNone;
    if (strncmp(line_, "+EVT:", 5) == 0) {
        handleEvent();
        return kLineNone;
    }
    if (strcmp(line_, "OK") == 0) {
        lastError_ = kOk;
        return kLineOk;
    }
    if (strcmp(line_, "ERROR") == 0) {
        lastError_ = 1;
        return kLineError;
    }
    if (strncmp(line_, "+CME ERROR:", 11) == 0) {
        lastError_ = atoi(line_ + 11);
        if (lastError_ <= 0) lastError_ = 1;
        return kLineError;
    }
    if (!capture) return kLineNone;
    if (capture->mode == kCaptureReply) {
        if (capture->reply && capture->replySize && capture->reply[0] == 0 && line_[0] == '+') {
            strncpy(capture->reply, line_, capture->replySize - 1);
            capture->reply[capture->replySize - 1] = 0;
        }
    } else if (capture->mode == kCaptureTools) {
        if (strncmp(line_, "+TOOL:", 6) == 0) {
            for (uint8_t i = 0; i < toolCount_; i++) {
                if (capture->hashes[i] == lineHash_) capture->matched |= 1UL << i;
            }
        }
    } else if (capture->mode == kCaptureDevices) {
        if (strncmp(line_, "+DEV:", 5) == 0) captureDevice(capture);
    }
    return kLineNone;
}

// +DEV:"<name>",HOST,<kind>,<active>,<value>[,"<unit>"]: is this one of the sketch's devices, as it wants it?
void SemLabVoice::captureDevice(Capture* capture) {
    char* name = line_ + 6;  // Read in place: the text without its escapes is never longer
    const char* p = parseQuoted(line_ + 5, name, sizeof(line_) - 6);
    if (!p || *p != ',') return;
    char where[8], kind[8], active[4], value[12];
    p = readField(p + 1, where, sizeof(where));
    p = readField(p, kind, sizeof(kind));
    p = readField(p, active, sizeof(active));
    p = readField(p, value, sizeof(value));
    char unit[8];
    unit[0] = 0;
    if (*p == '"') parseQuoted(p, unit, sizeof(unit));
    for (uint8_t i = 0; i < deviceCount_; i++) {
        Device& d = devices_[i];
        if (!sameName(d.name, name)) continue;
        const bool same_unit = d.kind != VALUE_IN || strcmp(unit, d.unit ? d.unit : "") == 0;
        if (strcmp(where, "HOST") == 0 && strcmp(kind, kKindNames[d.kind]) == 0 && same_unit) {
            capture->matched |= 1UL << i;
            const int state = atoi(value);
            d.value = (uint8_t)(state < 0 ? 0 : state > 100 ? 100 : state);
        }
        return;
    }
}

void SemLabVoice::handleEvent() {
    if (onEvent_) {
        const unsigned int serial = lineSerial_;
        const bool was_complete = lineComplete_;
        onEvent_(line_);
        // The handler sent a command, and its reply now fills the buffer: this event's text is gone
        if (serial != lineSerial_ || was_complete != lineComplete_) return;
    }
    const char* comma = strchr(line_, ',');
    const char* fields = comma ? comma + 1 : "";
    if (eventIs(line_, "TOOLCALL")) {
        handleToolCall(fields);
    } else if (eventIs(line_, "DEV")) {
        handleDeviceEvent(fields);
    } else if (eventIs(line_, "READY")) {
        resync_ = true;
    } else if (eventIs(line_, "WAKE")) {
        if (onWake_) onWake_(atoi(fields));
    } else if (eventIs(line_, "STT") || eventIs(line_, "REPLY")) {
        const TextHandler handler = eventIs(line_, "STT") ? onTranscript_ : onReply_;
        const char* text = strchr(fields, ',');
        if (!handler || !text) return;
        char* out = (char*)text + 2;
        if (!parseQuoted(text + 1, out, sizeof(line_) - (size_t)(out - line_))) return;
        handler(atoi(fields), out);
    } else if (eventIs(line_, "STATE")) {
        char* out = (char*)fields + 1;
        if (onState_ && parseQuoted(fields, out, sizeof(line_) - (size_t)(out - line_))) onState_(out);
    }
}

// +EVT:TOOLCALL,"<id>","<name>",<arguments>
void SemLabVoice::handleToolCall(const char* fields) {
    char id[48];
    const char* p = parseQuoted(fields, id, sizeof(id));
    if (!p || *p != ',') return;
    char* name = (char*)p + 2;
    const char* after = parseQuoted(p + 1, name, sizeof(line_) - (size_t)(name - line_));
    if (!after) return;
    const char* arguments = *after == ',' ? after + 1 : "{}";
    const bool truncated = lineTruncated_;

    SemLabResult result(result_, sizeof(result_));
    const Tool* tool = NULL;
    for (uint8_t i = 0; i < toolCount_; i++) {
        if (strcmp(tools_[i].name, name) == 0) tool = &tools_[i];
    }
    if (!tool || !tool->handler) {
        // A tool left on the module by an earlier sketch: answer at once, so the turn does not wait for nothing
        result.error("This board has no tool of that name");
    } else {
        SemLabArgs args(arguments, truncated);
        tool->handler(args, result);
    }
    const char* json = result.json();
    send("AT+TOOLRESULT=");
    sendQuoted(id);
    send(',');
    send(result.overflowed() ? "{\"error\":\"The tool's answer did not fit the board's buffer\"}" : json);
    endLine();
    finish(NULL, 3000);
}

// +EVT:DEV,"<name>",<value>
void SemLabVoice::handleDeviceEvent(const char* fields) {
    char* name = (char*)fields + 1;
    const char* p = parseQuoted(fields, name, sizeof(line_) - (size_t)(name - line_));
    if (!p || *p != ',') return;
    const int value = atoi(p + 1);
    for (uint8_t i = 0; i < deviceCount_; i++) {
        const Device& d = devices_[i];
        if ((d.kind == SWITCH_OUT || d.kind == LEVEL_OUT) && d.handler && sameName(d.name, name)) {
            d.handler(value);
            return;
        }
    }
}

// --- keeping the module as this sketch wants it

bool SemLabVoice::selectEvents() {
    if (onEvent_) {
        send("AT+EVENTS=1");
    } else {
        // Only what the sketch has a use for: a small board can't take every line the module sends
        bool outputs = false;
        for (uint8_t i = 0; i < deviceCount_; i++) outputs = outputs || (devices_[i].kind <= LEVEL_OUT && devices_[i].handler);
        send("AT+EVENTS=1,\"READY");
        if (toolCount_) send(",TOOLCALL");
        if (outputs) send(",DEV");
        if (onWake_) send(",WAKE");
        if (onTranscript_) send(",STT");
        if (onReply_) send(",REPLY");
        if (onState_) send(",STATE");
        send('"');
    }
    endLine();
    return finish(NULL, 3000);
}

uint32_t SemLabVoice::toolHash(const Tool& tool) const {
    uint32_t hash = kHashStart;
    bool inQuotes = false, escaped = false;
    hashText(hash, inQuotes, escaped, "+TOOL:");
    hashQuoted(hash, inQuotes, escaped, tool.name);
    hashChar(hash, inQuotes, escaped, ',');
    hashQuoted(hash, inQuotes, escaped, tool.description);
    hashChar(hash, inQuotes, escaped, ',');
    hashText(hash, inQuotes, escaped, tool.schema);
    return hash;
}

bool SemLabVoice::sendTool(const Tool& tool) {
    send("AT+TOOLADD=");
    sendQuoted(tool.name);
    send(',');
    sendQuoted(tool.description);
    send(',');
    send(tool.schema);
    endLine();
    return finish(NULL, 8000);  // A write to the module's flash
}

// Adds the tools the module does not have as this sketch defines them. One that is already there is left
// alone, so a board that restarts does not wear the module's flash.
bool SemLabVoice::syncTools() {
    if (toolCount_ == 0) return true;
    uint32_t hashes[SEMLAB_MAX_TOOLS];
    for (uint8_t i = 0; i < toolCount_; i++) hashes[i] = toolHash(tools_[i]);
    Capture capture = {kCaptureTools, NULL, 0, 0, hashes};
    send("AT+TOOL?");
    endLine();
    if (!finish(&capture, 5000)) return false;
    bool ok = true;
    for (uint8_t i = 0; i < toolCount_; i++) {
        if (!(capture.matched & (1UL << i))) ok = sendTool(tools_[i]) && ok;
    }
    return ok;
}

bool SemLabVoice::sendDevice(const Device& device) {
    send("AT+DEVADD=");
    sendQuoted(device.name);
    send(",HOST,");
    send(kKindNames[device.kind]);
    if (device.kind == VALUE_IN && device.unit && device.unit[0]) {
        send(',');
        sendQuoted(device.unit);
    }
    endLine();
    return finish(NULL, 8000);
}

// Adds the devices the module does not have as this sketch defines them, then sets this board's outputs to
// the states the module remembers
bool SemLabVoice::syncDevices() {
    if (deviceCount_ == 0) return true;
    Capture capture = {kCaptureDevices, NULL, 0, 0, NULL};
    send("AT+DEV?");
    endLine();
    if (!finish(&capture, 5000)) return false;
    bool ok = true;
    for (uint8_t i = 0; i < deviceCount_; i++) {
        Device& d = devices_[i];
        if (!(capture.matched & (1UL << i))) {
            ok = sendDevice(d) && ok;
            d.value = 0;  // A new device starts off
        }
        if ((d.kind == SWITCH_OUT || d.kind == LEVEL_OUT) && d.handler) d.handler(d.value);
    }
    return ok;
}

// --- the sketch's side

bool SemLabVoice::begin(unsigned long timeoutMs) {
    begun_ = false;
    const unsigned long start = millis();
    bool found = false;
    while (!found && millis() - start < timeoutMs) {
        while (port_.available() > 0) port_.read();  // Whatever was said before the board was listening
        lineComplete_ = true;
        send("AT");
        endLine();
        found = finish(NULL, 500);
    }
    if (!found) {
        lastError_ = kTimeout;
        return false;
    }
    // Answers to the ATs sent while the module was still starting may yet arrive: let them pass
    const unsigned long quiet = millis();
    while (millis() - quiet < 200) {
        if (port_.available() > 0) port_.read();
        else yield();
    }
    lineComplete_ = true;
    command("ATE0");
    command("AT+CMEE=1");
    begun_ = true;
    resync_ = false;
    bool ok = selectEvents();
    ok = syncTools() && ok;
    ok = syncDevices() && ok;
    return ok;
}

void SemLabVoice::loop() {
    if (!begun_) return;
    while (pollLine()) handleLine(NULL);
    if (resync_) {
        // The module restarted. It kept the tools and devices, but not which events this board wants, and it
        // may hold other output states than this board does.
        resync_ = false;
        selectEvents();
        syncDevices();
    }
}

bool SemLabVoice::addTool(const char* name, const char* description, const char* schema, ToolHandler handler) {
    for (uint8_t i = 0; i < toolCount_; i++) {
        if (strcmp(tools_[i].name, name) == 0) {
            const Tool replaced = {name, description, schema, handler};
            tools_[i] = replaced;
            return begun_ ? syncTools() : true;
        }
    }
    if (toolCount_ >= SEMLAB_MAX_TOOLS) {
        lastError_ = kNoRoom;
        return false;
    }
    const Tool added = {name, description, schema, handler};
    tools_[toolCount_++] = added;
    if (!begun_) return true;
    const bool ok = syncTools();
    return selectEvents() && ok;
}

bool SemLabVoice::removeTool(const char* name) {
    for (uint8_t i = 0; i < toolCount_; i++) {
        if (strcmp(tools_[i].name, name) != 0) continue;
        for (uint8_t k = i; k + 1 < toolCount_; k++) tools_[k] = tools_[k + 1];
        toolCount_--;
        break;
    }
    if (!begun_) return true;
    send("AT+TOOLDEL=");
    sendQuoted(name);
    endLine();
    return finish(NULL, 8000);
}

bool SemLabVoice::addDevice(const char* name, Kind kind, DeviceHandler handler, const char* unit) {
    uint8_t slot = deviceCount_;
    for (uint8_t i = 0; i < deviceCount_; i++) {
        if (sameName(devices_[i].name, name)) slot = i;
    }
    if (slot >= SEMLAB_MAX_DEVICES) {
        lastError_ = kNoRoom;
        return false;
    }
    const Device device = {name, unit, handler, (uint8_t)kind, 0};
    devices_[slot] = device;
    if (slot == deviceCount_) deviceCount_++;
    if (!begun_) return true;
    const bool ok = syncDevices();
    return selectEvents() && ok;
}

bool SemLabVoice::removeDevice(const char* name) {
    for (uint8_t i = 0; i < deviceCount_; i++) {
        if (!sameName(devices_[i].name, name)) continue;
        for (uint8_t k = i; k + 1 < deviceCount_; k++) devices_[k] = devices_[k + 1];
        deviceCount_--;
        break;
    }
    if (!begun_) return true;
    send("AT+DEVDEL=");
    sendQuoted(name);
    endLine();
    return finish(NULL, 8000);
}

bool SemLabVoice::publish(const char* name, double value, unsigned int validSeconds) {
    send("AT+DEVPUB=");
    sendQuoted(name);
    send(',');
    sendDecimal(value, 3);
    send(',');
    sendNumber((long)validSeconds);
    endLine();
    return finish(NULL, 3000);
}

bool SemLabVoice::publishState(const char* name, bool on, unsigned int validSeconds) {
    return publish(name, on ? 1.0 : 0.0, validSeconds);
}

bool SemLabVoice::setDevice(const char* name, int value) {
    send("AT+DEVSET=");
    sendQuoted(name);
    send(',');
    sendNumber(value);
    endLine();
    return finish(NULL, 5000);
}

bool SemLabVoice::say(const char* text, int pipeline) {
    send("AT+SAY=");
    sendNumber(pipeline);
    send(',');
    sendQuoted(text);
    endLine();
    return finish(NULL, 5000);
}

bool SemLabVoice::ask(const char* text, int pipeline, bool speak) {
    send("AT+ASK=");
    sendNumber(pipeline);
    send(',');
    sendQuoted(text);
    send(speak ? ",1" : ",0");
    endLine();
    return finish(NULL, 5000);
}

bool SemLabVoice::listen(int pipeline) {
    send("AT+LISTEN=");
    sendNumber(pipeline);
    endLine();
    return finish(NULL, 5000);
}

bool SemLabVoice::cancel() {
    send("AT+CANCEL");
    endLine();
    return finish(NULL, 3000);
}

void SemLabVoice::onWake(PipelineHandler handler) {
    onWake_ = handler;
    if (begun_) selectEvents();
}

void SemLabVoice::onTranscript(TextHandler handler) {
    onTranscript_ = handler;
    if (begun_) selectEvents();
}

void SemLabVoice::onReply(TextHandler handler) {
    onReply_ = handler;
    if (begun_) selectEvents();
}

void SemLabVoice::onState(StateHandler handler) {
    onState_ = handler;
    if (begun_) selectEvents();
}

void SemLabVoice::onEvent(EventHandler handler) {
    onEvent_ = handler;
    if (begun_) selectEvents();
}

bool SemLabVoice::command(const char* line, char* reply, size_t replySize, unsigned long timeoutMs) {
    if (reply && replySize) reply[0] = 0;
    Capture capture = {(uint8_t)(reply ? kCaptureReply : kCaptureNone), reply, replySize, 0, NULL};
    send(line);
    endLine();
    return finish(&capture, timeoutMs);
}
