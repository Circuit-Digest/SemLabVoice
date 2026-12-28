// SemLabVoice: use a SemLab AI Voice Module from your own board.
//
// The module listens, understands and speaks. Your board adds what the module can't know about: its own
// hardware (relays, sensors, a GPS) and its own tools. The two talk over a serial port with AT commands, which
// this library hides.
//
//   SemLabVoice voice(Serial1);
//   voice.begin();
//   voice.addTool("get_location", "Where the device is now", "{\"type\":\"object\",\"properties\":{}}", onLocation);
//   voice.addDevice("Pump", SemLabVoice::SWITCH_OUT, onPump);
//   ...
//   voice.loop();   // in loop(), as often as you can
//
// It uses no heap: every buffer has a fixed size, which you can change with the macros below (define them
// before including this file, or with a compiler flag). Names and texts you pass in (tool names, device names,
// descriptions, schemas) are kept as pointers, so they must stay valid: use string literals or globals.
//
// The module's AT commands are documented in docs/AT_COMMANDS.md of this library's repository,
// https://github.com/Circuit-Digest/SemLabVoice
#ifndef SEMLAB_VOICE_H
#define SEMLAB_VOICE_H

#include <Arduino.h>

// The longest line read from the module, with its end. A longer line is cut, and its event or reply is then
// incomplete (SemLabArgs::truncated). The module's longest lines pass 1000 characters, but the ones this
// library asks for (tool calls, device changes) are short unless a tool takes long arguments.
#ifndef SEMLAB_LINE_SIZE
#if defined(__AVR__)
#define SEMLAB_LINE_SIZE 160
#else
#define SEMLAB_LINE_SIZE 1100
#endif
#endif

// The longest result a tool can give, as JSON. The module takes up to 900 characters.
#ifndef SEMLAB_RESULT_SIZE
#if defined(__AVR__)
#define SEMLAB_RESULT_SIZE 128
#else
#define SEMLAB_RESULT_SIZE 512
#endif
#endif

// How many tools and devices this sketch can add. The module holds at most 8 host tools and 16 devices.
#ifndef SEMLAB_MAX_TOOLS
#if defined(__AVR__)
#define SEMLAB_MAX_TOOLS 4
#else
#define SEMLAB_MAX_TOOLS 8
#endif
#endif
#ifndef SEMLAB_MAX_DEVICES
#if defined(__AVR__)
#define SEMLAB_MAX_DEVICES 6
#else
#define SEMLAB_MAX_DEVICES 16
#endif
#endif

// The arguments of a tool call: a JSON object such as {"temperature_c":22,"room":"kitchen"}. The getters read
// its top-level fields. The text belongs to the library's line buffer: read what you need before you send
// anything to the module from the handler (publish, say, command), which reuses that buffer.
class SemLabArgs {
public:
    SemLabArgs(const char* json, bool truncated) : json_(json), truncated_(truncated) {}

    // The arguments as the module sent them, for a JSON library of your own
    const char* json() const { return json_; }
    // True when the line was longer than SEMLAB_LINE_SIZE: the JSON is cut off
    bool truncated() const { return truncated_; }

    bool has(const char* key) const { return find(key) != NULL; }
    long getInt(const char* key, long fallback = 0) const;
    float getFloat(const char* key, float fallback = 0.0f) const;
    bool getBool(const char* key, bool fallback = false) const;
    // Copies a string field into out. False when the field is missing, is no string or doesn't fit.
    bool getString(const char* key, char* out, size_t size) const;

private:
    // Where the value of a top-level field starts, or NULL
    const char* find(const char* key) const;

    const char* json_;
    bool truncated_;
};

// What a tool answers: a JSON object built field by field. The LLM, or the AI app that called the tool, reads
// it and words the reply, so name the fields plainly ("latitude", not "la").
class SemLabResult {
public:
    SemLabResult(char* buffer, size_t size);

    void set(const char* key, int value) { set(key, (long)value); }
    void set(const char* key, unsigned int value) { set(key, (unsigned long)value); }
    void set(const char* key, long value);
    void set(const char* key, unsigned long value);
    void set(const char* key, double value, uint8_t decimals = 2);
    void set(const char* key, bool value);
    void set(const char* key, const char* value);
    // The tool failed: the LLM or the app is told so, with this reason, and nothing else is sent
    void error(const char* text);
    // A JSON object you built yourself, in place of the fields
    void raw(const char* json);

    // True when the fields did not fit SEMLAB_RESULT_SIZE: the tool then answers with an error
    bool overflowed() const { return overflow_; }
    // The finished JSON
    const char* json();

private:
    void key(const char* k);
    void put(char c);
    void put(const char* s);
    void putQuoted(const char* s);

    char* buf_;
    size_t size_;
    size_t len_;
    bool overflow_;
    bool closed_;
};

class SemLabVoice {
public:
    // A device on this board that the module knows by name (addDevice): an on/off output, an output with a
    // level of 0-100, an on/off input, or a number the board reads. The names carry a suffix because OUT, IN
    // and PWM are macros in some cores' headers.
    enum Kind { SWITCH_OUT = 0, LEVEL_OUT = 1, SWITCH_IN = 2, VALUE_IN = 3 };

    // Errors that lastError() gives beside the module's own codes 1-13 (docs/AT_COMMANDS.md)
    enum { kOk = 0, kTimeout = 100, kNoRoom = 101, kNotStarted = 102 };

    typedef void (*ToolHandler)(SemLabArgs& args, SemLabResult& result);
    typedef void (*DeviceHandler)(int value);
    typedef void (*PipelineHandler)(int pipeline);
    typedef void (*TextHandler)(int pipeline, const char* text);
    typedef void (*StateHandler)(const char* state);
    typedef void (*EventHandler)(const char* line);

    explicit SemLabVoice(Stream& port);

    // Waits until the module answers, then tells it which events this sketch wants and adds the tools and
    // devices registered so far. Start the serial port first (Serial1.begin(115200)). False when the module
    // did not answer in time, or refused a tool or a device (lastError()).
    bool begin(unsigned long timeoutMs = 15000);

    // Reads what the module sent and calls your handlers. Call it from loop(), often: a board with a small
    // serial buffer loses characters while your code is busy elsewhere.
    void loop();

    // A tool either pipeline's assistant and AI apps can call, answered by handler. description says what it does
    // and when to use it; schema is the JSON Schema of its arguments, {"type":"object","properties":{}} for
    // none. The module keeps it in flash, and it is only written again when it changed.
    bool addTool(const char* name, const char* description, const char* schema, ToolHandler handler);
    bool removeTool(const char* name);

    // A device on this board. SWITCH_OUT (on/off) and LEVEL_OUT (0-100) call handler with the value to set, at every change
    // by voice, the assistant, an AI app, the portal or an action, and once in begin() with the state the
    // module remembers. SWITCH_IN (0 or 1) and VALUE_IN (a number with a unit) have no handler: report them with
    // publish(). The module keeps the device in flash, and it is only written again when it changed.
    bool addDevice(const char* name, Kind kind, DeviceHandler handler = NULL, const char* unit = NULL);
    bool removeDevice(const char* name);

    // Reports a SWITCH_IN or VALUE_IN device. The value counts for validSeconds (0 = until the next report); after
    // that the module says it has no value, so report again before then.
    bool publish(const char* name, double value, unsigned int validSeconds = 300);
    bool publishState(const char* name, bool on, unsigned int validSeconds = 300);

    // Switches a device the module knows, on this board or on the module's own pins (0/1, or 0-100 for a level)
    bool setDevice(const char* name, int value);

    // The module has two assistants, called pipelines: 1 and 2, "Blue Chip" and "Jarvis" on a new module (the wake
    // words are the user's setting). say(), ask() and listen() use pipeline 1 unless told otherwise. On a new module
    // pipeline 2 needs a service key of the owner's first: without it they return false and lastError() is 5.

    // Speaks a text in that assistant's voice
    bool say(const char* text, int pipeline = 1);
    // Runs a turn from text, as if it had been said: the reply is spoken unless speak is false
    bool ask(const char* text, int pipeline = 1, bool speak = true);
    // Opens the microphone, as the wake word does (push-to-talk)
    bool listen(int pipeline = 1);
    // Abandons the turn in progress
    bool cancel();

    // Handlers for what happens on the module. Set them before begin(), or the module is told again.
    void onWake(PipelineHandler handler);       // A turn started
    void onTranscript(TextHandler handler);     // What was heard
    void onReply(TextHandler handler);          // What the module answers
    void onState(StateHandler handler);         // "IDLE", "LISTENING", "THINKING", "SPEAKING", ...
    // Every event line as it arrived ("+EVT:..."). Asks the module for all events: not for small boards.
    void onEvent(EventHandler handler);

    // Sends any AT command ("AT+VOL=60") and waits for its result. The first data line of the reply, such as
    // +VOL:60, is copied into reply when given.
    bool command(const char* line, char* reply = NULL, size_t replySize = 0, unsigned long timeoutMs = 5000);

    // 0 after a command that worked; otherwise the module's error code, or kTimeout, kNoRoom, kNotStarted
    int lastError() const { return lastError_; }
    // True once begin() found the module
    bool connected() const { return begun_; }

private:
    struct Tool {
        const char* name;
        const char* description;
        const char* schema;
        ToolHandler handler;
    };
    struct Device {
        const char* name;
        const char* unit;
        DeviceHandler handler;
        uint8_t kind;
        uint8_t value;   // An output's state as the module last listed it, for the handler once the list is read
    };
    // What a command's data lines are used for
    struct Capture {
        uint8_t mode;       // kCaptureNone, kCaptureReply, kCaptureTools, kCaptureDevices
        char* reply;
        size_t replySize;
        uint32_t matched;   // A bit per tool or device the module already has as this sketch wants it
        const uint32_t* hashes;  // kCaptureTools: each tool's hash, worked out before the reply arrives
    };
    enum { kCaptureNone, kCaptureReply, kCaptureTools, kCaptureDevices };
    enum { kLineNone, kLineOk, kLineError };

    // Sending
    void send(const char* text);
    void send(char c);
    void sendQuoted(const char* text);
    void sendNumber(long value);
    void sendDecimal(double value, uint8_t decimals);
    void endLine();
    bool finish(Capture* capture, unsigned long timeoutMs);

    // Receiving
    bool pollLine();
    int handleLine(Capture* capture);
    void handleEvent();
    void handleToolCall(const char* fields);
    void handleDeviceEvent(const char* fields);
    void captureDevice(Capture* capture);

    // Keeping the module as this sketch wants it
    bool selectEvents();
    bool syncTools();
    bool syncDevices();
    bool sendTool(const Tool& tool);
    bool sendDevice(const Device& device);
    uint32_t toolHash(const Tool& tool) const;

    Stream& port_;
    char line_[SEMLAB_LINE_SIZE];
    size_t lineLen_;
    bool lineTruncated_;
    bool lineComplete_;       // line_ holds a whole line: the next character starts a new one
    unsigned int lineSerial_; // Counts lines, to notice that a handler made the library read another
    // A hash of the whole line, spaces outside quotes left out, kept while it arrives: it tells whether the
    // module's copy of a tool is this sketch's, without holding a line that can pass 1400 characters
    uint32_t lineHash_;
    bool hashInQuotes_;
    bool hashEscaped_;

    Tool tools_[SEMLAB_MAX_TOOLS];
    uint8_t toolCount_;
    Device devices_[SEMLAB_MAX_DEVICES];
    uint8_t deviceCount_;
    char result_[SEMLAB_RESULT_SIZE];

    PipelineHandler onWake_;
    TextHandler onTranscript_;
    TextHandler onReply_;
    StateHandler onState_;
    EventHandler onEvent_;

    bool begun_;
    bool resync_;   // The module restarted: it forgot which events this sketch wants
    int lastError_;
};

#endif
