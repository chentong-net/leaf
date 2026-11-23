#include "AgentSettings.h"

#include "JsonUtils.h"
#include "LFJSONParser.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

namespace agent_client {

namespace {

std::filesystem::path settingsPath() {
    const char* home = std::getenv("HOME");
    if (!home || !*home) return {};
    return std::filesystem::path(home) /
            "Library" /
            "Application Support" /
            "Leaf" /
            "agent_client" /
            "settings.json";
}

const LFJSONValue* objectField(
        const LFJSONObject::Ptr& object,
        const char* name) {
    if (!object) return nullptr;
    LFJSONMap& values = object->raw();
    auto it = values.find(name);
    return it == values.end() ? nullptr : &it->second;
}

} // namespace

AgentEndpointSettings loadAgentEndpointSettings() {
    AgentEndpointSettings settings;
    const std::filesystem::path path = settingsPath();
    if (path.empty() || !std::filesystem::exists(path)) return settings;

    try {
        std::ifstream input(path, std::ios::binary);
        const std::string content{
                std::istreambuf_iterator<char>(input),
                std::istreambuf_iterator<char>()};
        LFJSONObject::Ptr root = LFJSONParser::parse(content);
        const LFJSONValue* baseUrl = objectField(root, "baseUrl");
        const LFJSONValue* token = objectField(root, "token");
        if (baseUrl && baseUrl->isString() && !baseUrl->asString().empty()) {
            settings.baseUrl = baseUrl->asString();
        }
        if (token && token->isString()) {
            settings.token = token->asString();
        }
    } catch (...) {
    }
    return settings;
}

bool saveAgentEndpointSettings(const AgentEndpointSettings& settings) {
    const std::filesystem::path path = settingsPath();
    if (path.empty()) return false;

    try {
        std::filesystem::create_directories(path.parent_path());
        JsonWriter writer;
        writer.beginObject()
                .key("baseUrl").string(settings.baseUrl)
                .key("token").string(settings.token)
                .endObject();

        const std::filesystem::path temporary = path.string() + ".tmp";
        {
            std::ofstream output(
                    temporary,
                    std::ios::binary | std::ios::trunc);
            if (!output.is_open()) return false;
            output << writer.str();
            output.flush();
            if (!output.good()) return false;
        }
        ::chmod(temporary.c_str(), S_IRUSR | S_IWUSR);
        std::filesystem::rename(temporary, path);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace agent_client
