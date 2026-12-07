#ifndef LEAF_LFIMAGETHUMBNAIL_H
#define LEAF_LFIMAGETHUMBNAIL_H

#include "LFDef.h"

enum class LFImageThumbnailFormat {
    Png,
    Jpeg
};

struct LFImageThumbnailOptions {
    int maxWidth = 256;
    int maxHeight = 256;
    bool preserveAspectRatio = true;
    bool allowUpscale = false;
    bool applyOrientation = true;
    LFImageThumbnailFormat format = LFImageThumbnailFormat::Png;
    int quality = 85;
};

struct LFImageThumbnailResult {
    bool ok = false;
    std::string path;
    int width = 0;
    int height = 0;
    std::string errorCode;
    std::string error;
};

using LFImageThumbnailCallback =
        std::function<void(const LFImageThumbnailResult&)>;

/**
 * Generic thumbnail generation facade.
 *
 * Input is always a local image path. The plugin writes a temporary thumbnail
 * and leaves persistence and naming to the caller.
 */
class LFImageThumbnail {
public:
    static void generate(
            const std::string& sourcePath,
            const LFImageThumbnailOptions& options,
            LFImageThumbnailCallback callback);

    static void release(const std::string& thumbnailPath);
};

#endif // LEAF_LFIMAGETHUMBNAIL_H
