#ifndef AGENT_CLIENT_CLIPBOARD_PLUGIN_H
#define AGENT_CLIENT_CLIPBOARD_PLUGIN_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace clipboard_plugin {

struct ClipboardImageInfo {
    std::string path;
    std::string name;
    std::string mimeType;
    std::int64_t size = 0;
    int width = 0;
    int height = 0;
};

struct ClipboardImageReadResult {
    bool ok = false;
    bool hasImage = false;
    std::string selectionID;
    std::vector<ClipboardImageInfo> images;
    std::string errorCode;
    std::string error;
};

class ClipboardPlugin {
public:
    using Callback =
            std::function<void(const ClipboardImageReadResult&)>;

    static bool hasImage();
    static void readImages(Callback callback);
    static void release(const std::string& selectionID);
};

} // namespace clipboard_plugin

#endif // AGENT_CLIENT_CLIPBOARD_PLUGIN_H
