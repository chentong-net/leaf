#ifndef LEAF_LFIMAGEPICKER_H
#define LEAF_LFIMAGEPICKER_H

#include "LFDef.h"

struct LFImagePickerOptions {
    int maxSelection = 1;
};

struct LFImageInfo {
    std::string path;
    std::string name;
    std::string mimeType;
    int64_t size = 0;
    int width = 0;
    int height = 0;
};

struct LFImagePickResult {
    bool ok = false;
    bool canceled = false;
    std::string selectionID;
    std::vector<LFImageInfo> images;
    std::string errorCode;
    std::string error;
};

using LFImagePickCallback = std::function<void(const LFImagePickResult&)>;

/**
 * Generic system image picker facade.
 *
 * Mobile platforms use the system photo-library picker; macOS uses an
 * image-only file chooser. The plugin returns local temporary files and does
 * not generate thumbnails, calculate hashes, or apply application policies.
 */
class LFImagePicker {
public:
    static void pickImages(
            const LFImagePickerOptions& options,
            LFImagePickCallback callback);

    static void release(const std::string& selectionID);
};

#endif // LEAF_LFIMAGEPICKER_H
