#include "LFImageThumbnail.h"

#include "LFJSONParser.h"
#include "plugin/LFNativeSender.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <sstream>

namespace {

std::string escapeJson(const std::string& value) {
    std::string output;
    output.reserve(value.size() + 8);
    for (char character : value) {
        switch (character) {
            case '\\':
                output += "\\\\";
                break;
            case '"':
                output += "\\\"";
                break;
            case '\n':
                output += "\\n";
                break;
            case '\r':
                output += "\\r";
                break;
            case '\t':
                output += "\\t";
                break;
            default:
                output.push_back(character);
                break;
        }
    }
    return output;
}

std::string buildArgs(
        const std::string& sourcePath,
        const LFImageThumbnailOptions& options) {
    std::ostringstream output;
    output << "{"
           << "\"sourcePath\":\"" << escapeJson(sourcePath) << "\","
           << "\"maxWidth\":" << std::max(1, options.maxWidth) << ","
           << "\"maxHeight\":" << std::max(1, options.maxHeight) << ","
           << "\"preserveAspectRatio\":"
           << (options.preserveAspectRatio ? "true" : "false") << ","
           << "\"allowUpscale\":"
           << (options.allowUpscale ? "true" : "false") << ","
           << "\"applyOrientation\":"
           << (options.applyOrientation ? "true" : "false") << ","
           << "\"format\":\""
           << (options.format == LFImageThumbnailFormat::Jpeg ? "jpeg" : "png")
           << "\","
           << "\"quality\":" << std::clamp(options.quality, 1, 100)
           << "}";
    return output.str();
}

void dispatchResult(
        LFImageThumbnailCallback callback,
        LFImageThumbnailResult result) {
    if (!callback) return;
    LFPluginCenter::dispatchToMain(
            [callback = std::move(callback), result = std::move(result)]() mutable {
                callback(result);
            }
    );
}

LFImageThumbnailResult makeError(
        std::string code,
        std::string message) {
    LFImageThumbnailResult result;
    result.errorCode = std::move(code);
    result.error = std::move(message);
    return result;
}

} // namespace

void LFImageThumbnail::generate(
        const std::string& sourcePath,
        const LFImageThumbnailOptions& options,
        LFImageThumbnailCallback callback) {
    if (!callback) return;
    if (sourcePath.empty()) {
        dispatchResult(std::move(callback), makeError("invalid_args", "图片来源不能为空"));
        return;
    }

    LFNativeSender::getInstance().send(
            "image_thumbnail.create",
            buildArgs(sourcePath, options),
            [callback = std::move(callback)](const LFMethodResult& nativeResult) mutable {
                if (!nativeResult.ok) {
                    dispatchResult(
                            std::move(callback),
                            makeError(
                                    nativeResult.error.empty()
                                            ? "thumbnail_failed"
                                            : nativeResult.error,
                                    nativeResult.error.empty()
                                            ? "缩略图生成失败"
                                            : nativeResult.error));
                    return;
                }
                LFImageThumbnailResult result;
                try {
                    auto root = LFJSONParser::parse(nativeResult.data);
                    if (!root) {
                        dispatchResult(
                                std::move(callback),
                                makeError("invalid_result", "缩略图结果无效"));
                        return;
                    }
                    if (root->contains("path")) {
                        result.path = root->at("path").asString();
                    }
                    if (root->contains("width")) {
                        result.width = root->at("width").asInt();
                    }
                    if (root->contains("height")) {
                        result.height = root->at("height").asInt();
                    }
                } catch (...) {
                    dispatchResult(
                            std::move(callback),
                            makeError("invalid_result", "缩略图结果解析失败"));
                    return;
                }
                if (result.path.empty()) {
                    dispatchResult(
                            std::move(callback),
                            makeError("empty_result", "缩略图路径为空"));
                    return;
                }
                result.ok = true;
                dispatchResult(std::move(callback), std::move(result));
            }
    );
}

void LFImageThumbnail::release(const std::string& thumbnailPath) {
    if (thumbnailPath.empty()) return;
    LFNativeSender::getInstance().send(
            "image_thumbnail.release",
            "{\"path\":\"" + escapeJson(thumbnailPath) + "\"}",
            nullptr);
}
