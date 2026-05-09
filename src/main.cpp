//
// hypr-season plugin entry points.
//
// PLUGIN_INIT registers config values, dispatchers, and the hyprctl
// command, then hands control to season::manager() which subscribes
// to Hyprland events.
//
// PLUGIN_EXIT order is critical (KNOWLEDGE.md O4):
//   1. log "exit"                -> done first so we can see ordering bugs
//   2. drop signal listeners     -> done inside Manager::exit()
//   3. flush queued pass elems   -> done inside Manager::exit()
//   4. detach decorations        -> done inside Manager::exit()
//   5. clear plugin state        -> done inside Manager::exit()
//   6. close logger              -> done last
//

#include <string>

#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprlang.hpp>

#include "Log.hpp"
#include "Manager.hpp"
#include "Season.hpp"

HANDLE g_phandle = nullptr;

namespace {

    using namespace season;

    // ----- dispatcher trampolines (KNOWLEDGE.md R2) ---------------------

    SDispatchResult dispSet   (std::string a) { return manager().dispatchSet   (std::move(a)); }
    SDispatchResult dispAuto  (std::string a) { return manager().dispatchAuto  (std::move(a)); }
    SDispatchResult dispNext  (std::string a) { return manager().dispatchNext  (std::move(a)); }
    SDispatchResult dispPrev  (std::string a) { return manager().dispatchPrev  (std::move(a)); }
    SDispatchResult dispToggle(std::string a) { return manager().dispatchToggle(std::move(a)); }
    SDispatchResult dispCycle (std::string a) { return manager().dispatchCycle (std::move(a)); }

    // ----- hyprctl ------------------------------------------------------

    std::string hyprctlSeason(eHyprCtlOutputFormat fmt, std::string args) {
        return manager().hyprctlStatus(fmt, std::move(args));
    }

    // ----- config registration -----------------------------------------

    void registerConfig() {
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:mode",
            Hyprlang::CConfigValue{(Hyprlang::STRING) "auto"});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:hemisphere",
            Hyprlang::CConfigValue{(Hyprlang::STRING) "north"});

        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:enabled",
            Hyprlang::CConfigValue{(Hyprlang::INT) 1});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:enable_border_tint",
            Hyprlang::CConfigValue{(Hyprlang::INT) 1});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:enable_particles",
            Hyprlang::CConfigValue{(Hyprlang::INT) 1});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:enable_global_tint",
            Hyprlang::CConfigValue{(Hyprlang::INT) 0});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:affect_floating_only",
            Hyprlang::CConfigValue{(Hyprlang::INT) 0});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:affect_active_only",
            Hyprlang::CConfigValue{(Hyprlang::INT) 0});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:border_width",
            Hyprlang::CConfigValue{(Hyprlang::INT) 2});

        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:intensity",
            Hyprlang::CConfigValue{(Hyprlang::FLOAT) 0.6f});
        HyprlandAPI::addConfigValue(g_phandle, "plugin:season:particle_density",
            Hyprlang::CConfigValue{(Hyprlang::FLOAT) 0.5f});
    }

    void registerDispatchers() {
        HyprlandAPI::addDispatcherV2(g_phandle, "season:set",    dispSet);
        HyprlandAPI::addDispatcherV2(g_phandle, "season:auto",   dispAuto);
        HyprlandAPI::addDispatcherV2(g_phandle, "season:next",   dispNext);
        HyprlandAPI::addDispatcherV2(g_phandle, "season:prev",   dispPrev);
        HyprlandAPI::addDispatcherV2(g_phandle, "season:cycle",  dispCycle);
        HyprlandAPI::addDispatcherV2(g_phandle, "season:toggle", dispToggle);
    }

    void registerHyprctl() {
        HyprlandAPI::registerHyprCtlCommand(g_phandle, SHyprCtlCommand{
            .name  = "season",
            .exact = true,
            .fn    = hyprctlSeason,
        });
    }

}

// --------------------------------------------------------------------
// required exported entry points
// --------------------------------------------------------------------

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    g_phandle = handle;

    season::log::open();

    // KNOWLEDGE.md D4: force a reference to the inline hash function so
    // visibility=default emits the symbol Hyprland looks up at load time.
    // (Hyprland itself performs the actual mismatch check; if hashes
    // don't match, we never reach here.)
    const std::string clientHash = __hyprland_api_get_client_hash();
    season::log::info("plugin_init", {{"client_hash", clientHash}});

    registerConfig();
    registerDispatchers();
    registerHyprctl();

    season::manager().init();

    HyprlandAPI::addNotificationV2(g_phandle, {
        {"text",  std::string{"hypr-season loaded ("} +
                  season::seasonDisplay(season::manager().currentSeason()) + ")"},
        {"time",  uint64_t{2500}},
        {"color", season::paletteFor(season::manager().currentSeason()).primary},
    });

    return PLUGIN_DESCRIPTION_INFO{
        .name        = "hypr-season",
        .description = "Seasonal effects (border tint + particles) on windows.",
        .author      = "dh",
        .version     = "0.1.0",
    };
}

APICALL EXPORT void PLUGIN_EXIT() {
    season::log::info("plugin_exit");
    season::manager().exit();
    season::log::close();
}
