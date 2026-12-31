/*
 * NULL JSFX - checks the factory presets a host lists for a plugin (DPF patch wrapper-presets.patch,
 * Bible B45, 2026-12-27).
 * SPDX-License-Identifier: MIT
 *
 * usage: preset_list_test <plugin.clap> <plugin.so inside the .vst3 bundle>
 *
 * CLAP: the preset-discovery factory has one provider, which declares one location of kind PLUGIN
 * and lists the presets (their load keys 0, 1, 2 ...), each for this plugin's CLAP id; the
 * preset-load extension loads each one.
 * VST3: the edit controller has IUnitInfo with one program list of the same names in the same
 * order, and exactly one program-change parameter, which is the last parameter: every other
 * parameter keeps the id it had before the presets came (its index), so saved automation and
 * parameter links still find them (Bible R3, R27).
 * Both: every parameter is first set to 63 % of its range; loading preset k must give the same
 * values in the CLAP and the VST3 (to 1e-5, relative above 1); "Default" (preset 0) must give every
 * parameter its default, except the parameters a preset leaves alone (kKeep), which must keep the
 * 63 % value in every preset, in both formats.
 * Each format runs in a process of its own: the CLAP in a child (fork), which hands its lists back
 * through a pipe, the VST3 in this process. On macOS the two binaries of one plugin hold the same
 * Objective-C classes (DGL_..._PuglWindow and the others), and loading both into one process
 * crashed the test (2026-12-31), as no host ever loads both.
 * Exit code 0 when everything matches; 77 (skipped) when the plugin lists no presets (the Rack,
 * which has DPF's own programs).
 */

#include <clap/entry.h>
#include <clap/ext/params.h>
#include <clap/ext/preset-load.h>
#include <clap/factory/preset-discovery.h>
#include <clap/plugin-factory.h>
#include <clap/plugin.h>

#include "travesty/base.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/factory.h"
#include "travesty/unit.h"

#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("FAIL " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

static bool same(double a, double b)
{
    return std::fabs(a - b) <= 1e-5 * std::max(1.0, std::fabs(b));
}

// ---------------------------------------------------------------------------------------------
// CLAP

static const void* hostGetExtension(const clap_host_t*, const char*) { return nullptr; }
static void hostNoop(const clap_host_t*) {}
static const clap_host_t kHost = {
    CLAP_VERSION, nullptr, "null-jsfx-preset-list-test", "NULL JSFX", "https://nulljsfx.tech", "1.0",
    hostGetExtension, hostNoop, hostNoop, hostNoop,
};

struct Indexer {
    std::vector<clap_preset_discovery_location_t> locations;
    std::vector<std::string> locationNames;
    static bool declareFiletype(const clap_preset_discovery_indexer_t*, const clap_preset_discovery_filetype_t*) { return true; }
    static bool declareLocation(const clap_preset_discovery_indexer_t* i, const clap_preset_discovery_location_t* l)
    {
        auto* self = static_cast<Indexer*>(i->indexer_data);
        self->locations.push_back(*l);
        self->locationNames.push_back(l->name ? l->name : "");
        return true;
    }
    static bool declareSoundpack(const clap_preset_discovery_indexer_t*, const clap_preset_discovery_soundpack_t*) { return true; }
    static const void* getExtension(const clap_preset_discovery_indexer_t*, const char*) { return nullptr; }
};

struct Found {
    std::string name, key;
    std::vector<std::string> ids;
};

struct Receiver {
    std::vector<Found> presets;
    static Receiver* self(const clap_preset_discovery_metadata_receiver_t* r) { return static_cast<Receiver*>(r->receiver_data); }
    static void onError(const clap_preset_discovery_metadata_receiver_t*, int32_t, const char* msg)
    {
        std::printf("FAIL preset discovery error: %s\n", msg ? msg : "");
        ++failures;
    }
    static bool begin(const clap_preset_discovery_metadata_receiver_t* r, const char* name, const char* key)
    {
        self(r)->presets.push_back({ name ? name : "", key ? key : "", {} });
        return true;
    }
    static void addPluginId(const clap_preset_discovery_metadata_receiver_t* r, const clap_universal_plugin_id_t* id)
    {
        if (!self(r)->presets.empty() && id && id->abi && id->id)
            self(r)->presets.back().ids.push_back(std::string(id->abi) + ":" + id->id);
    }
    static void setSoundpack(const clap_preset_discovery_metadata_receiver_t*, const char*) {}
    static void setFlags(const clap_preset_discovery_metadata_receiver_t*, uint32_t) {}
    static void addCreator(const clap_preset_discovery_metadata_receiver_t*, const char*) {}
    static void setDescription(const clap_preset_discovery_metadata_receiver_t*, const char*) {}
    static void setTimestamps(const clap_preset_discovery_metadata_receiver_t*, clap_timestamp, clap_timestamp) {}
    static void addFeature(const clap_preset_discovery_metadata_receiver_t*, const char*) {}
    static void addExtraInfo(const clap_preset_discovery_metadata_receiver_t*, const char*, const char*) {}
};

struct ClapSide {
    std::vector<std::string> names;
    std::vector<std::vector<double>> values; // per preset, per parameter (index order)
    std::vector<double> defaults, preset63;
};

static bool clapCheck(const char* path, ClapSide& out)
{
    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "dlopen: %s\n", dlerror());
        return false;
    }
    auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
    if (!entry || !entry->init(path))
        return false;
    auto* pf = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin_descriptor_t* desc = pf ? pf->get_plugin_descriptor(pf, 0) : nullptr;
    if (!desc)
        return false;
    const std::string pluginId = std::string("clap:") + desc->id;

    auto* df = static_cast<const clap_preset_discovery_factory_t*>(entry->get_factory(CLAP_PRESET_DISCOVERY_FACTORY_ID));
    if (!df)
        return true; // no presets: names stay empty
    CHECK(entry->get_factory(CLAP_PRESET_DISCOVERY_FACTORY_ID_COMPAT) == df, "CLAP: the draft factory id gives another factory");
    CHECK(df->count(df) == 1, "CLAP: %u preset providers, want 1", df->count(df));
    const clap_preset_discovery_provider_descriptor_t* pd = df->get_descriptor(df, 0);
    if (!pd || !pd->id)
        return false;

    Indexer ix;
    clap_preset_discovery_indexer_t indexer {
        CLAP_VERSION, "null-jsfx-preset-list-test", "NULL JSFX", "https://nulljsfx.tech", "1.0", &ix,
        Indexer::declareFiletype, Indexer::declareLocation, Indexer::declareSoundpack, Indexer::getExtension,
    };
    const clap_preset_discovery_provider_t* prov = df->create(df, &indexer, pd->id);
    if (!prov || !prov->init(prov))
        return false;
    CHECK(prov->desc == pd || (prov->desc && std::strcmp(prov->desc->id, pd->id) == 0), "CLAP: provider descriptor differs");
    CHECK(ix.locations.size() == 1, "CLAP: %zu locations, want 1", ix.locations.size());
    if (ix.locations.size() != 1)
        return false;
    CHECK(ix.locations[0].kind == CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN && ix.locations[0].location == nullptr,
          "CLAP: the location is not of kind PLUGIN with no path");

    Receiver rc;
    clap_preset_discovery_metadata_receiver_t receiver {
        &rc, Receiver::onError, Receiver::begin, Receiver::addPluginId, Receiver::setSoundpack, Receiver::setFlags,
        Receiver::addCreator, Receiver::setDescription, Receiver::setTimestamps, Receiver::addFeature,
        Receiver::addExtraInfo,
    };
    CHECK(prov->get_metadata(prov, CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr, &receiver), "CLAP: get_metadata failed");
    prov->destroy(prov);

    for (size_t k = 0; k < rc.presets.size(); ++k) {
        CHECK(rc.presets[k].key == std::to_string(k), "CLAP: preset %zu has load key '%s'", k, rc.presets[k].key.c_str());
        CHECK(rc.presets[k].ids.size() == 1 && rc.presets[k].ids[0] == pluginId,
              "CLAP: preset %zu is not declared for %s alone", k, pluginId.c_str());
        out.names.push_back(rc.presets[k].name);
    }

    const clap_plugin_t* plugin = pf->create_plugin(pf, &kHost, desc->id);
    if (!plugin || !plugin->init(plugin))
        return false;
    auto* params = static_cast<const clap_plugin_params_t*>(plugin->get_extension(plugin, CLAP_EXT_PARAMS));
    auto* load = static_cast<const clap_plugin_preset_load_t*>(plugin->get_extension(plugin, CLAP_EXT_PRESET_LOAD));
    CHECK(load != nullptr, "CLAP: no preset-load extension");
    CHECK(plugin->get_extension(plugin, CLAP_EXT_PRESET_LOAD_COMPAT) == load, "CLAP: the draft preset-load id differs");
    if (!params || !load)
        return false;

    const uint32_t n = params->count(plugin);
    std::vector<clap_param_info_t> infos(n);
    for (uint32_t i = 0; i < n; ++i)
        params->get_info(plugin, i, &infos[i]);
    for (uint32_t i = 0; i < n; ++i)
        out.defaults.push_back(infos[i].default_value);

    auto read = [&]() {
        std::vector<double> v(n);
        for (uint32_t i = 0; i < n; ++i)
            params->get_value(plugin, infos[i].id, &v[i]);
        return v;
    };
    // every parameter at 63 % of its range, through a flush (the host's own parameter events)
    std::vector<clap_event_param_value_t> evs;
    for (uint32_t i = 0; i < n; ++i) {
        if (infos[i].flags & CLAP_PARAM_IS_READONLY)
            continue;
        double v = infos[i].min_value + 0.63 * (infos[i].max_value - infos[i].min_value);
        if (infos[i].flags & CLAP_PARAM_IS_STEPPED)
            v = std::round(v);
        clap_event_param_value_t e {};
        e.header.size = sizeof(e);
        e.header.type = CLAP_EVENT_PARAM_VALUE;
        e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        e.param_id = infos[i].id;
        e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
        e.value = v;
        evs.push_back(e);
    }
    struct In { std::vector<clap_event_param_value_t>* e; } in { &evs };
    clap_input_events_t inEvents {
        &in,
        [](const clap_input_events_t* l) { return uint32_t(static_cast<In*>(l->ctx)->e->size()); },
        [](const clap_input_events_t* l, uint32_t i) -> const clap_event_header_t* { return &(*static_cast<In*>(l->ctx)->e)[i].header; },
    };
    clap_output_events_t outEvents { nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; } };
    params->flush(plugin, &inEvents, &outEvents);
    out.preset63 = read();

    for (size_t k = 0; k < out.names.size(); ++k) {
        CHECK(load->from_location(plugin, CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr, std::to_string(k).c_str()),
              "CLAP: preset %zu (%s) did not load", k, out.names[k].c_str());
        out.values.push_back(read());
    }
    CHECK(!load->from_location(plugin, CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr, std::to_string(out.names.size()).c_str()),
          "CLAP: a preset past the last one loads");
    CHECK(!load->from_location(plugin, CLAP_PRESET_DISCOVERY_LOCATION_FILE, "/nonexistent.preset", "0"),
          "CLAP: a file location loads");
    plugin->destroy(plugin);
    return true;
}

// the CLAP side in a child process: it prints its own FAIL lines and writes its lists to the pipe
// (doubles as hex floats, so they come back bit for bit); this process never loads the CLAP

static void writeVec(FILE* f, const std::vector<double>& v)
{
    std::fprintf(f, "%zu", v.size());
    for (double x : v)
        std::fprintf(f, " %a", x);
    std::fprintf(f, "\n");
}

static bool readVec(FILE* f, std::vector<double>& v)
{
    size_t n = 0;
    if (std::fscanf(f, "%zu", &n) != 1 || n > 100000)
        return false;
    v.resize(n);
    for (double& x : v)
        if (std::fscanf(f, "%lf", &x) != 1)
            return false;
    return true;
}

static bool readLine(FILE* f, std::string& s)
{
    s.clear();
    for (int c; (c = std::fgetc(f)) != EOF;) {
        if (c == '\n')
            return true;
        s += char(c);
    }
    return false;
}

static bool clapCheckInChild(const char* path, ClapSide& out)
{
    int fd[2];
    if (pipe(fd) != 0)
        return false;
    std::fflush(stdout);
    std::fflush(stderr);
    const pid_t pid = fork();
    if (pid < 0)
        return false;
    if (pid == 0) {
        close(fd[0]);
        ClapSide side;
        const bool ok = clapCheck(path, side);
        FILE* f = fdopen(fd[1], "w");
        std::fprintf(f, "%d %d\n%zu\n", ok ? 1 : 0, failures, side.names.size());
        for (const std::string& name : side.names)
            std::fprintf(f, "%s\n", name.c_str());
        writeVec(f, side.defaults);
        writeVec(f, side.preset63);
        std::fprintf(f, "%zu\n", side.values.size());
        for (const auto& v : side.values)
            writeVec(f, v);
        std::fclose(f);
        std::fflush(stdout);
        std::fflush(stderr);
        _exit(0); // no static destructors of the plugin: it was destroyed above
    }
    close(fd[1]);
    FILE* f = fdopen(fd[0], "r");
    int ok = 0, childFailures = 0;
    size_t names = 0, presets = 0;
    bool read = f && std::fscanf(f, "%d %d %zu", &ok, &childFailures, &names) == 3;
    std::string line;
    read = read && readLine(f, line); // the rest of the count's line
    for (size_t k = 0; read && k < names; ++k) {
        read = readLine(f, line);
        out.names.push_back(line);
    }
    read = read && readVec(f, out.defaults) && readVec(f, out.preset63) && std::fscanf(f, "%zu", &presets) == 1;
    for (size_t k = 0; read && k < presets; ++k) {
        out.values.emplace_back();
        read = readVec(f, out.values.back());
    }
    if (f)
        std::fclose(f);
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFSIGNALED(status)) {
        std::printf("FAIL the CLAP side died of signal %d (%s)\n", WTERMSIG(status), strsignal(WTERMSIG(status)));
        return false;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || !read) {
        std::printf("FAIL the CLAP side gave no complete answer\n");
        return false;
    }
    failures += childFailures;
    return ok != 0;
}

// ---------------------------------------------------------------------------------------------
// VST3

struct Vst3Side {
    std::vector<std::string> names;
    std::vector<std::vector<double>> values;
};

static std::string utf8(const int16_t* s)
{
    std::string r;
    for (int c = 0; c < 128 && s[c]; ++c)
        r += char(s[c] & 0x7f ? s[c] : '?'); // the preset names are ASCII
    return r;
}

static bool vst3Check(const char* path, Vst3Side& out, const ClapSide& clap)
{
    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        std::fprintf(stderr, "dlopen: %s\n", dlerror());
        return false;
    }
    // Linux: ModuleEntry; macOS: bundleEntry, as a host calls them (and as vst3_param_test does)
    if (auto entry = reinterpret_cast<bool (*)(void*)>(dlsym(lib, "ModuleEntry")))
        entry(lib);
    else if (auto bentry = reinterpret_cast<bool (*)()>(dlsym(lib, "bundleEntry")))
        bentry();
    auto getFactory = reinterpret_cast<v3_plugin_factory** (*)()>(dlsym(lib, "GetPluginFactory"));
    if (!getFactory)
        return false;
    v3_plugin_factory** factory = getFactory();
    struct factory_vtbl { v3_funknown u; v3_plugin_factory f; };
    factory_vtbl* F = *reinterpret_cast<factory_vtbl**>(factory);
    v3_tuid cid {};
    bool found = false;
    for (int32_t k = 0; k < F->f.num_classes(factory) && !found; ++k) {
        v3_class_info info {};
        F->f.get_class_info(factory, k, &info);
        if (std::strcmp(info.category, "Audio Module Class") == 0) {
            std::memcpy(cid, info.class_id, sizeof(v3_tuid));
            found = true;
        }
    }
    if (!found)
        return false;

    struct base_vtbl { v3_funknown u; v3_plugin_base b; };
    struct controller_vtbl { v3_funknown u; v3_plugin_base b; v3_edit_controller c; };
    struct unit_vtbl { v3_funknown u; v3_unit_information i; };
    auto query = [](void* obj, const v3_tuid iid, void** res) { (*static_cast<v3_funknown**>(obj))->query_interface(obj, iid, res); };

    v3_component** comp = nullptr;
    if (F->f.create_instance(factory, cid, v3_component_iid, reinterpret_cast<void**>(&comp)) != V3_OK || !comp)
        return false;
    v3_plugin_base** base = nullptr;
    query(comp, v3_plugin_base_iid, reinterpret_cast<void**>(&base));
    if (!base || (*reinterpret_cast<base_vtbl**>(base))->b.initialize(base, nullptr) != V3_OK)
        return false;
    v3_edit_controller** ctrl = nullptr;
    query(comp, v3_edit_controller_iid, reinterpret_cast<void**>(&ctrl));
    if (!ctrl)
        return false;
    controller_vtbl* E = *reinterpret_cast<controller_vtbl**>(ctrl);
    E->b.initialize(ctrl, nullptr);

    // the parameters: one program change, the last; every other one keeps its index as its id
    const int32_t count = E->c.get_parameter_count(ctrl);
    int32_t programs = 0;
    v3_param_id programId = 0;
    int32_t programSteps = 0;
    std::vector<v3_param_id> userIds;
    for (int32_t k = 0; k < count; ++k) {
        v3_param_info info {};
        E->c.get_parameter_info(ctrl, k, &info);
        if (info.flags & V3_PARAM_PROGRAM_CHANGE) {
            ++programs;
            programId = info.param_id;
            programSteps = info.step_count;
            CHECK(k == count - 1, "VST3: the program-change parameter is number %d of %d, not the last", k, count);
            CHECK(info.unit_id == 0, "VST3: the program-change parameter is in unit %d, not the root", info.unit_id);
        } else {
            CHECK(info.param_id == v3_param_id(k), "VST3: parameter %d has id %u (moved)", k, info.param_id);
        }
    }
    CHECK(programs == 1, "VST3: %d program-change parameters, want 1", programs);

    v3_unit_information** unit = nullptr;
    query(ctrl, v3_unit_information_iid, reinterpret_cast<void**>(&unit));
    CHECK(unit != nullptr, "VST3: the edit controller has no IUnitInfo");
    if (!unit || programs != 1)
        return false;
    unit_vtbl* U = *reinterpret_cast<unit_vtbl**>(unit);
    CHECK(U->i.get_unit_count(unit) == 1, "VST3: %d units, want 1", U->i.get_unit_count(unit));
    v3_unit_info ui {};
    CHECK(U->i.get_unit_info(unit, 0, &ui) == V3_OK && ui.id == 0 && ui.parent_unit_id == -1 && ui.program_list_id == 0,
          "VST3: the root unit is not unit 0 with program list 0");
    CHECK(U->i.get_program_list_count(unit) == 1, "VST3: %d program lists, want 1", U->i.get_program_list_count(unit));
    v3_program_list_info pl {};
    CHECK(U->i.get_program_list_info(unit, 0, &pl) == V3_OK, "VST3: no program list info");
    CHECK(pl.programCount == int32_t(clap.names.size()), "VST3: %d programs, the CLAP lists %zu", pl.programCount, clap.names.size());
    CHECK(programSteps == std::max(1, pl.programCount - 1), "VST3: program parameter has %d steps for %d programs", programSteps, pl.programCount);
    for (int32_t k = 0; k < pl.programCount; ++k) {
        v3_str_128 name {};
        CHECK(U->i.get_program_name(unit, 0, k, name) == V3_OK, "VST3: no name for program %d", k);
        out.names.push_back(utf8(name));
        v3_str_128 shown {};
        const double norm = pl.programCount > 1 ? double(k) / double(pl.programCount - 1) : 0.0;
        E->c.get_parameter_string_for_value(ctrl, programId, norm, shown);
        CHECK(utf8(shown) == out.names.back(), "VST3: program parameter at %d shows '%s', not '%s'", k, utf8(shown).c_str(),
              out.names.back().c_str());
    }

    // every parameter at 63 % of its range, as the CLAP side. The plugin's own parameters are the
    // last ones before the program change: DPF's internal ones (Latency, the MIDI CCs) come first
    std::vector<v3_param_info> infos;
    const int32_t first = count - 1 - int32_t(clap.defaults.size());
    CHECK(first >= 0, "VST3: %d parameters for the CLAP's %zu", count, clap.defaults.size());
    for (int32_t k = std::max(0, first); k < count - 1; ++k) {
        v3_param_info info {};
        E->c.get_parameter_info(ctrl, k, &info);
        infos.push_back(info);
    }
    for (const v3_param_info& info : infos)
        if (!(info.flags & V3_PARAM_READ_ONLY))
            E->c.set_parameter_normalised(ctrl, info.param_id, 0.63);
    for (int32_t k = 0; k < pl.programCount; ++k) {
        const double norm = pl.programCount > 1 ? double(k) / double(pl.programCount - 1) : 0.0;
        E->c.set_parameter_normalised(ctrl, programId, norm);
        CHECK(std::fabs(E->c.get_parameter_normalised(ctrl, programId) - norm) < 1e-9, "VST3: program parameter does not read back %d", k);
        std::vector<double> v;
        for (const v3_param_info& info : infos)
            v.push_back(E->c.normalised_parameter_to_plain(ctrl, info.param_id, E->c.get_parameter_normalised(ctrl, info.param_id)));
        out.values.push_back(v);
    }
    return true;
}

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: preset_list_test <plugin.clap> <plugin.so inside the .vst3>\n");
        return 2;
    }
    ClapSide clap;
    if (!clapCheckInChild(argv[1], clap)) {
        std::printf("FAIL the CLAP side could not run\n");
        return 1;
    }
    if (clap.names.empty() && failures == 0) {
        std::printf("no factory presets listed: skipped\n");
        return 77;
    }
    CHECK(!clap.names.empty() && clap.names[0] == "Default", "the first preset is not Default");

    Vst3Side vst3;
    if (!vst3Check(argv[2], vst3, clap)) {
        std::printf("FAIL the VST3 side could not run\n");
        return 1;
    }

    CHECK(vst3.names == clap.names, "the VST3 and CLAP preset names differ");
    const size_t n = clap.defaults.size();
    size_t kept = 0;
    for (size_t k = 0; k < clap.values.size() && k < vst3.values.size(); ++k) {
        CHECK(vst3.values[k].size() == n, "VST3 has %zu parameters, the CLAP %zu", vst3.values[k].size(), n);
        for (size_t i = 0; i < n && i < vst3.values[k].size(); ++i)
            CHECK(same(vst3.values[k][i], clap.values[k][i]), "preset %zu (%s), parameter %zu: VST3 %.9g, CLAP %.9g", k,
                  clap.names[k].c_str(), i, vst3.values[k][i], clap.values[k][i]);
    }
    // Default: every parameter at its default, but those no preset touches (kept: 63 % everywhere)
    for (size_t i = 0; i < n && !clap.values.empty(); ++i) {
        bool untouched = true;
        for (const auto& v : clap.values)
            untouched = untouched && same(v[i], clap.preset63[i]);
        if (untouched && !same(clap.defaults[i], clap.preset63[i])) {
            ++kept;
            continue;
        }
        CHECK(same(clap.values[0][i], clap.defaults[i]), "Default: parameter %zu is %.9g, its default %.9g", i,
              clap.values[0][i], clap.defaults[i]);
    }
    std::printf("%zu presets, %zu parameters (%zu kept by every preset)%s\n", clap.names.size(), n, kept,
                failures ? "" : ": ok");
    return failures ? 1 : 0;
}
