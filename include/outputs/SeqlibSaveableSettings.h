#ifdef ENABLE_STORAGE
// SaveableParameter implementations for handling special things like Pattern outputs which aren't just simple variables

#pragma once

#include <Arduino.h>

#include "outputs/base_outputs.h"
#include "outputs/output.h"

#include "saveloadlib.h"

#include "functional-vlpp.h"

class LOutputSaveableSetting : public SaveableSettingBase {
    public:

    using setter_func_def = vl::Func<void(const char*)>;
    using getter_func_def = vl::Func<const char*()>;
    using prepare_func_def = vl::Func<bool(const char*, SL_PreparedValue&)>;
    using commit_func_def = vl::Func<void(const SL_PreparedValue&)>;

    setter_func_def setter_func;
    getter_func_def getter_func;
    prepare_func_def prepare_func;
    commit_func_def commit_func;

    LOutputSaveableSetting(
        const char *label,
        const char *category_name,
        setter_func_def setter_func,
        getter_func_def getter_func,
        prepare_func_def prepare_func,
        commit_func_def commit_func
    ) : setter_func(setter_func), getter_func(getter_func),
        prepare_func(prepare_func), commit_func(commit_func)
    {
        set_label(label);
        set_category(category_name);
    }

    virtual const char* get_line() override {
        static char buf[128];
        if (!sl_callable_valid(getter_func)) {
            snprintf(buf, sizeof(buf), "; %s%s", this->label, warning_label);
            return buf;
        }

        const char *current_output = getter_func();
        if (current_output != nullptr) {
            snprintf(buf, sizeof(buf), "%s=%s", this->label, current_output);
        } else {
            snprintf(buf, sizeof(buf), "; %s%s", this->label, warning_label);
        }
        return buf;
    }
    virtual bool parse_key_value(const char* key, const char* value) override {
        if (strcmp(key, this->label) != 0) {
            return false;
        }
        if (!sl_callable_valid(setter_func)) {
            // Serial.printf("WARNING!!! LOutputSaveableSetting::parse_key_value called, but setter_func is not valid! (key=%s, value=%s)\n", key, value);
            return false;
        }
        setter_func(value);
        return true;
    }

    bool prepare_value(const char* value, SL_PreparedValue& prepared) override {
        return sl_callable_valid(prepare_func) && prepare_func(value, prepared);
    }

    void commit_prepared_value(const SL_PreparedValue& prepared) override {
        if (sl_callable_valid(commit_func)) commit_func(prepared);
    }

    bool capture_snapshot(SL_SnapshotValue& snapshot) override {
        if (!sl_callable_valid(getter_func) || !snapshot.bytes) return false;
        const char* current = getter_func();
        if (!current) current = "None";
        const size_t length = strlen(current);
        if (length + 1 > snapshot.capacity) return false;
        memcpy(snapshot.bytes, current, length + 1);
        snapshot.size = length + 1;
        return true;
    }

    bool snapshot_matches(const SL_SnapshotValue& snapshot) const override {
        if (!sl_callable_valid(getter_func) || !snapshot.bytes || !snapshot.size) return false;
        const char* current = getter_func();
        if (!current) current = "None";
        if (snapshot.bytes[snapshot.size - 1] != '\0') return false;
        return strcmp(current, reinterpret_cast<const char*>(snapshot.bytes)) == 0;
    }

    size_t snapshot_size() const override {
        if (!sl_callable_valid(getter_func)) return 0;
        const char* current = getter_func();
        if (!current) current = "None";
        return strlen(current) + 1;
    }

    // the snapshot is the output's label, as text
    bool snapshot_from_text(const char* value, SL_SnapshotValue& snapshot) const override {
        if (!value || !snapshot.bytes) return false;
        const size_t length = strlen(value);
        if (length + 1 > snapshot.capacity) return false;
        memcpy(snapshot.bytes, value, length + 1);
        snapshot.size = length + 1;
        return true;
    }

    bool snapshot_text(const SL_SnapshotValue& snapshot, char* output, size_t output_size) const override {
        if (!snapshot.bytes || !snapshot.size || snapshot.bytes[snapshot.size - 1] != '\0'
            || !output || !output_size) return false;
        snprintf(output, output_size, "%s=%s", label, reinterpret_cast<const char*>(snapshot.bytes));
        return true;
    }

    bool prepare_snapshot_value(const SL_SnapshotValue& snapshot, SL_PreparedValue& prepared) override {
        if (!sl_callable_valid(prepare_func) || !snapshot.bytes
            || !snapshot.size || snapshot.bytes[snapshot.size - 1] != '\0')
            return false;
        return prepare_func(reinterpret_cast<const char*>(snapshot.bytes), prepared);
    }
};


#include "sequencer/Base/Patterns.h"

// Saves/loads a BasePattern's midi_note_event_t array.
// Each event is encoded as 6 hex chars: NNVVCC (note, velocity, channel),
// where each byte is stored as its uint8_t bit-pattern so that NOTE_OFF (-1)
// round-trips correctly as 0xff.
// Line format: key=NNVVCCNNVVCC...  (one 6-char group per event)
class SaveableMIDINoteArraySetting : public SaveableSettingBase {
    public:
    //BasePattern *pattern;
    midi_note_event_t *events;
    uint16_t array_size;

    SaveableMIDINoteArraySetting(const char *label, const char *category, midi_note_event_t *pattern, uint16_t array_size)
        : SaveableSettingBase() {
        this->set_label(label);
        this->set_category(category ? category : "");
        //this->pattern = nullptr;
        this->events = pattern;
        this->array_size = array_size;
    }

    const char *get_line() override {
        int pos = snprintf(linebuf, SL_MAX_LINE, "%s=", label);
        for (uint16_t i = 0; i < array_size && pos < SL_MAX_LINE - 6; i++) {
            uint8_t n = (uint8_t)events[i].note;
            uint8_t v = (uint8_t)events[i].velocity;
            uint8_t c = (uint8_t)events[i].channel;
            pos += snprintf(linebuf + pos, SL_MAX_LINE - pos, "%02x%02x%02x", n, v, c);
        }
        linebuf[pos] = '\0';
        return linebuf;
    }

    bool parse_key_value(const char *key, const char *value) override {
        if (strcmp(key, label) != 0) return false;
        if (events == nullptr || value == nullptr) return false;

        size_t value_len = strlen(value);
        // re-read live pointer in case pattern allocated events after construction
        //events = pattern->events;
        for (uint16_t i = 0; i < array_size; i++) {
            size_t base = (size_t)i * 6u;
            if (base + 5u >= value_len) break;
            char byte_str[3];
            byte_str[2] = '\0';

            byte_str[0] = value[base];     byte_str[1] = value[base + 1u];
            events[i].note     = (int8_t)(uint8_t)strtol(byte_str, nullptr, 16);

            byte_str[0] = value[base + 2u];   byte_str[1] = value[base + 3u];
            events[i].velocity = (int8_t)(uint8_t)strtol(byte_str, nullptr, 16);

            byte_str[0] = value[base + 4u];   byte_str[1] = value[base + 5u];
            events[i].channel  = (int8_t)(uint8_t)strtol(byte_str, nullptr, 16);
        }
        return true;
    }

    bool prepare_value(const char* value, SL_PreparedValue& prepared) override {
        return events && prepared.set_hex_bytes(value, static_cast<size_t>(array_size) * 3);
    }

    void commit_prepared_value(const SL_PreparedValue& prepared) override {
        for (uint16_t index = 0; index < array_size; ++index) {
            const unsigned char* bytes = prepared.bytes + index * 3;
            events[index].note = static_cast<int8_t>(bytes[0]);
            events[index].velocity = static_cast<int8_t>(bytes[1]);
            events[index].channel = static_cast<int8_t>(bytes[2]);
        }
    }

    bool capture_snapshot(SL_SnapshotValue& snapshot) override {
        const size_t needed = static_cast<size_t>(array_size) * 3;
        if (!events || needed > snapshot.capacity) return false;
        for (uint16_t index = 0; index < array_size; ++index) {
            snapshot.bytes[index * 3] = static_cast<unsigned char>(events[index].note);
            snapshot.bytes[index * 3 + 1] = static_cast<unsigned char>(events[index].velocity);
            snapshot.bytes[index * 3 + 2] = static_cast<unsigned char>(events[index].channel);
        }
        snapshot.size = needed;
        return true;
    }

    bool snapshot_matches(const SL_SnapshotValue& snapshot) const override {
        const size_t needed = static_cast<size_t>(array_size) * 3;
        if (!events || !snapshot.bytes || snapshot.size != needed) return false;
        for (uint16_t index = 0; index < array_size; ++index) {
            if (snapshot.bytes[index * 3] != static_cast<unsigned char>(events[index].note)
                || snapshot.bytes[index * 3 + 1] != static_cast<unsigned char>(events[index].velocity)
                || snapshot.bytes[index * 3 + 2] != static_cast<unsigned char>(events[index].channel))
                return false;
        }
        return true;
    }

    size_t snapshot_size() const override {
        return events ? static_cast<size_t>(array_size) * 3 : 0;
    }

    // the snapshot is 3 bytes per event, the same as the hex text
    bool snapshot_from_text(const char* value, SL_SnapshotValue& snapshot) const override {
        const size_t needed = static_cast<size_t>(array_size) * 3;
        if (!value || !snapshot.bytes || !events) return false;
        SL_PreparedValue decoded{snapshot.bytes, snapshot.capacity};
        if (!decoded.set_hex_bytes(value, needed)) return false;
        snapshot.size = needed;
        return true;
    }

    bool snapshot_text(const SL_SnapshotValue& snapshot, char* output, size_t output_size) const override {
        const size_t needed = static_cast<size_t>(array_size) * 3;
        if (!snapshot.bytes || snapshot.size != needed || !output || !output_size) return false;
        size_t used = snprintf(output, output_size, "%s=", label);
        for (uint16_t index = 0; index < array_size && used < output_size - 6; ++index) {
            int written = snprintf(output + used, output_size - used, "%02x%02x%02x",
                snapshot.bytes[index * 3], snapshot.bytes[index * 3 + 1], snapshot.bytes[index * 3 + 2]);
            if (written > 0) used += static_cast<size_t>(written);
        }
        return true;
    }

    bool prepare_snapshot_value(const SL_SnapshotValue& snapshot, SL_PreparedValue& prepared) override {
        const size_t needed = static_cast<size_t>(array_size) * 3;
        if (!events || !snapshot.bytes || snapshot.size != needed || needed > prepared.capacity)
            return false;
        memcpy(prepared.bytes, snapshot.bytes, needed);
        prepared.size = needed;
        return true;
    }

    void commit_snapshot_value(const SL_PreparedValue& prepared) override {
        if (!events || prepared.size != static_cast<size_t>(array_size) * 3) return;
        commit_prepared_value(prepared);
    }

    virtual size_t heap_size() const override { return sizeof(SaveableMIDINoteArraySetting); }
};

#endif