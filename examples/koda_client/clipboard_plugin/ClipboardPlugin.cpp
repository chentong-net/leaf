#include "ClipboardPlugin.h"

#include "plugin/LFPlugin.h"

#include <utility>

namespace clipboard_plugin {

bool ClipboardPlugin::hasImage() {
    return false;
}

void ClipboardPlugin::readImages(Callback callback) {
    if (!callback) return;
    LFPluginCenter::dispatchToMain(
            [callback = std::move(callback)]() mutable {
                ClipboardImageReadResult result;
                result.ok = true;
                callback(result);
            });
}

void ClipboardPlugin::release(const std::string& selectionID) {
    (void)selectionID;
}

} // namespace clipboard_plugin
