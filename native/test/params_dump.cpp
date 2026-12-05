/*
 * NULL JSFX - writes what a built CLAP plugin stores for its parameters, as a host that saves a
 * project sees it: the plugin's ids, every parameter's DPF symbol in the order DPF saves them,
 * its name, range, default, whether it is an integer and its option labels, and the keys of its
 * DPF states (file paths, patterns). The symbols come from the plugin's own saved state, so the
 * list is what REAPER and every other host keep in a project.
 * SPDX-License-Identifier: MIT
 *
 * usage: params_dump <plugin.clap> <out.json>
 *
 * native/scripts/param_symbols.py collects these files into native/param_symbols.json (--write)
 * or checks that file against them (--check, the ctest param_symbols). The web build reads
 * native/param_symbols.json to write web/fx/params.json, the map orOS Studio imports REAPER
 * projects with (web/STATE_FORMATS.md).
 *
 * The state is parsed as DPF writes it (pinned DPF, DistrhoPluginCLAP.cpp stateSave): NUL-ended
 * strings, an optional "__dpf_program__" and number (the Rack only), an optional "__dpf_state_begin__" section of key/value pairs closed by
 * "__dpf_state_end__", then "__dpf_parameters_begin__", symbol/value pairs and
 * "__dpf_parameters_end__", then the byte 0xFE and a NUL. Anything else fails.
 * Exit code 0 when the state parses and has one symbol per parameter.
 */

#include <clap/entry.h>
#include <clap/ext/params.h>
#include <clap/ext/state.h>
#include <clap/plugin-factory.h>
#include <clap/plugin.h>
#include <clap/stream.h>

#include <dlfcn.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const void* hostGetExtension(const clap_host_t*, const char*) { return nullptr; }
static void hostNoop(const clap_host_t*) {}

static const clap_host_t kHost = {
    CLAP_VERSION, nullptr, "null-jsfx-params-dump", "NULL JSFX", "https://nulljsfx.tech", "1.0",
    hostGetExtension, hostNoop, hostNoop, hostNoop,
};

static int64_t writeAll(const clap_ostream_t* s, const void* buffer, uint64_t size)
{
    auto* out = static_cast<std::vector<uint8_t>*>(s->ctx);
    const auto* b = static_cast<const uint8_t*>(buffer);
    out->insert(out->end(), b, b + size);
    return int64_t(size);
}

static std::string jsonString(const char* s)
{
    std::string o = "\"";
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p; ++p) {
        if (*p == '"' || *p == '\\') { o += '\\'; o += char(*p); }
        else if (*p < 0x20) { char e[8]; std::snprintf(e, sizeof(e), "\\u%04x", *p); o += e; }
        else o += char(*p);
    }
    return o + "\"";
}

// the shortest decimal that reads back as the same float (DPF keeps parameters as float)
static std::string jsonNumber(double v)
{
    const float f = float(v);
    char buf[40];
    for (int p = 6; p <= 9; ++p) {
        std::snprintf(buf, sizeof(buf), "%.*g", p, double(f));
        if (std::strtof(buf, nullptr) == f)
            break;
    }
    return buf;
}

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <plugin.clap> <out.json>\n", argv[0]);
        return 2;
    }
    const char* path = argv[1];
    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "dlopen failed: %s\n", dlerror());
        return 1;
    }
    const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
    if (!entry || !entry->init(path)) {
        std::fprintf(stderr, "clap_entry missing or init failed\n");
        return 1;
    }
    const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin_descriptor_t* desc = factory->get_plugin_descriptor(factory, 0);
    const clap_plugin_t* plugin = factory->create_plugin(factory, &kHost, desc->id);
    if (!plugin || !plugin->init(plugin)) {
        std::fprintf(stderr, "create/init failed\n");
        return 1;
    }
    const auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    const auto* state = static_cast<const clap_plugin_state_t*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    if (!state) {
        std::fprintf(stderr, "%s: no state extension\n", desc->id);
        return 1;
    }

    // the default state, split at its NULs
    std::vector<uint8_t> saved;
    clap_ostream_t os { &saved, writeAll };
    if (!state->save(plugin, &os)) {
        std::fprintf(stderr, "%s: save failed\n", desc->id);
        return 1;
    }
    std::vector<std::string> parts;
    {
        std::string cur;
        size_t i = 0;
        for (; i < saved.size(); ++i) {
            if (saved[i] == 0) { parts.push_back(cur); cur.clear(); }
            else cur += char(saved[i]);
        }
        if (!cur.empty()) {
            std::fprintf(stderr, "%s: the state does not end with a NUL\n", desc->id);
            return 1;
        }
    }
    std::vector<std::string> stateKeys, symbols;
    size_t k = 0;
    const uint32_t count = params ? params->count(plugin) : 0;
    // the Rack has programs (its presets, R10 leaves them to it alone): "__dpf_program__", number
    if (k < parts.size() && parts[k] == "__dpf_program__")
        k += 2;
    if (k < parts.size() && parts[k] == "__dpf_state_begin__") {
        for (++k; k < parts.size() && parts[k] != "__dpf_state_end__"; k += 2) {
            if (k + 1 >= parts.size()) {
                std::fprintf(stderr, "%s: a state key without a value\n", desc->id);
                return 1;
            }
            stateKeys.push_back(parts[k]);
        }
        if (k >= parts.size()) {
            std::fprintf(stderr, "%s: no __dpf_state_end__\n", desc->id);
            return 1;
        }
        ++k;
    }
    if (count != 0) {
        if (k >= parts.size() || parts[k] != "__dpf_parameters_begin__") {
            std::fprintf(stderr, "%s: no __dpf_parameters_begin__\n", desc->id);
            return 1;
        }
        for (++k; k < parts.size() && parts[k] != "__dpf_parameters_end__"; k += 2) {
            if (k + 1 >= parts.size()) {
                std::fprintf(stderr, "%s: a parameter symbol without a value\n", desc->id);
                return 1;
            }
            symbols.push_back(parts[k]);
        }
        if (k >= parts.size()) {
            std::fprintf(stderr, "%s: no __dpf_parameters_end__\n", desc->id);
            return 1;
        }
        ++k;
    }
    if (k + 1 != parts.size() || parts[k] != "\xfe") {
        std::fprintf(stderr, "%s: the state does not end with 0xFE 0x00\n", desc->id);
        return 1;
    }
    if (symbols.size() != count) {
        std::fprintf(stderr, "%s: %zu symbols in the state, %u parameters\n", desc->id, symbols.size(), count);
        return 1;
    }

    std::string o = "{\n \"clap\": " + jsonString(desc->id) + ",\n \"name\": " + jsonString(desc->name) + ",\n \"states\": [";
    for (size_t i = 0; i < stateKeys.size(); ++i)
        o += (i ? ", " : "") + jsonString(stateKeys[i].c_str());
    o += "],\n \"params\": [";
    for (uint32_t i = 0; i < count; ++i) {
        clap_param_info_t info {};
        params->get_info(plugin, i, &info);
        if (symbols[i] != info.module) {
            std::fprintf(stderr, "%s: parameter %u is \"%s\" in the state, \"%s\" in its info\n", desc->id, i,
                         symbols[i].c_str(), info.module);
            return 1;
        }
        if (info.id != i) {
            std::fprintf(stderr, "%s: parameter %u has the id %u\n", desc->id, i, info.id);
            return 1;
        }
        o += i ? ",\n  {" : "\n  {";
        o += "\"symbol\": " + jsonString(symbols[i].c_str());
        o += ", \"name\": " + jsonString(info.name);
        o += ", \"min\": " + jsonNumber(info.min_value) + ", \"max\": " + jsonNumber(info.max_value);
        o += ", \"def\": " + jsonNumber(info.default_value);
        if (info.flags & CLAP_PARAM_IS_STEPPED)
            o += ", \"int\": true";
        // an integer parameter with option labels (a JSFX {A,B,C} slider): DPF's CLAP wrapper has
        // no enum flag, so the labels show as texts that are not the plain number
        if (info.flags & CLAP_PARAM_IS_STEPPED) {
            const int lo = int(std::lround(info.min_value)), hi = int(std::lround(info.max_value));
            std::vector<std::string> labels;
            bool named = false;
            for (int v = lo; v <= hi && hi - lo < 1024; ++v) {
                char text[256] = {}, plain[32];
                if (!params->value_to_text(plugin, i, double(v), text, sizeof(text))) {
                    std::fprintf(stderr, "%s: no text for value %d of %s\n", desc->id, v, symbols[i].c_str());
                    return 1;
                }
                std::snprintf(plain, sizeof(plain), "%d", v);
                named = named || std::strcmp(text, plain) != 0;
                labels.push_back(text);
            }
            if (named) {
                o += ", \"enums\": [";
                for (size_t e = 0; e < labels.size(); ++e)
                    o += (e ? ", " : "") + jsonString(labels[e].c_str());
                o += "]";
            }
        }
        o += "}";
    }
    o += count ? "\n ]\n}\n" : "]\n}\n";

    plugin->destroy(plugin);
    entry->deinit();

    FILE* f = std::fopen(argv[2], "wb");
    if (!f || std::fwrite(o.data(), 1, o.size(), f) != o.size() || std::fclose(f) != 0) {
        std::fprintf(stderr, "cannot write %s\n", argv[2]);
        return 1;
    }
    std::printf("%s: %u parameters, %zu states\n", desc->id, count, stateKeys.size());
    return 0;
}
