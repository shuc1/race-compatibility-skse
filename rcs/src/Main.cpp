#include <spdlog/sinks/basic_file_sink.h>
#ifndef NDEBUG
#    include <spdlog/sinks/msvc_sink.h>
#endif

#include "Config.h"
#include "Hook.h"
#include "Serialization.h"

namespace
{
    void InitLogging()
    {
        auto path = SKSE::log::log_directory();
        if (!path)
            return;

        *path /= std::format("{}.log", rcs::PROJECT_NAME);

        spdlog::sinks_init_list sinks{
            std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true),
#ifndef NDEBUG
            std::make_shared<spdlog::sinks::msvc_sink_mt>()
#endif
        };

        auto logger = std::make_shared<spdlog::logger>("global", sinks);
        logger->set_level(spdlog::level::info);
        logger->flush_on(spdlog::level::warn);

        spdlog::set_default_logger(std::move(logger));
        spdlog::set_pattern("[%=5t] [%^%L%$] %v");
    }

    void MessageHandler(SKSE::MessagingInterface::Message* a_message)
    {
        switch (a_message->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            {
                logs::info("{:*^50}"sv, "DEPENDENCIES"sv);
                if (rcs::config::ProcessConfigs()) {
                    rcs::hook::Install();
                }
                logs::info("{:*^50}"sv, "RUNTIME"sv);
                spdlog::default_logger()->flush();
                break;
            }
        case SKSE::MessagingInterface::kPreLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            {
                rcs::serialization::RevertOriginRaces();
                break;
            }
        default:
            break;
        }
    }
}

extern "C" __declspec(dllexport) constinit auto SKSEPlugin_Version = [] {
    SKSE::PluginVersionData v;
    v.PluginVersion({ rcs::VERSION_MAJOR, rcs::VERSION_MINOR, rcs::VERSION_ALTER, 0 });
    v.PluginName(rcs::PROJECT_NAME);
    v.AuthorName("shuc");
    v.UsesAddressLibrary();
    v.UsesUpdatedStructs();
    return v;
}();

extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const SKSE::QueryInterface* a_skse, SKSE::PluginInfo* a_info)
{
    a_info->infoVersion = SKSE::PluginInfo::kVersion;
    a_info->name = rcs::PROJECT_NAME.data();
    a_info->version = REL::Version{ rcs::VERSION_MAJOR, rcs::VERSION_MINOR, rcs::VERSION_ALTER, 0 }.pack();

    if (a_skse->IsEditor()) {
        logs::critical("Loaded in editor, marking as incompatible");
        return false;
    }

    return true;
}

extern "C" __declspec(dllexport) bool __cdecl
    SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    InitLogging();

    SKSE::Init(a_skse, { .log = false });

    SKSE::GetMessagingInterface()->RegisterListener(MessageHandler);
    logs::info("{} v{}+build.{}"sv, rcs::PROJECT_TITLE, rcs::VERSION, rcs::VERSION_BUILD);
    logs::info("Game version: {}"sv, a_skse->RuntimeVersion().string());

    logs::info("{:*^50}"sv, "SERIALIZATION"sv);
    rcs::serialization::Bind(SKSE::GetSerializationInterface());

    return true;
}
