#include "LFImagePicker.h"

#include "LFJSONParser.h"
#include "plugin/LFNativeSender.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <sstream>

namespace {

void dispatchResult(
        LFImagePickCallback callback,
        LFImagePickResult result) {
    if (!callback) return;
    LFPluginCenter::dispatchToMain(
            [callback = std::move(callback), result = std::move(result)]() mutable {
                callback(result);
            }
    );
}

LFImagePickResult makeError(
        std::string code,
        std::string message,
        bool canceled = false) {
    LFImagePickResult result;
    result.canceled = canceled;
    result.errorCode = std::move(code);
    result.error = std::move(message);
    return result;
}

std::string buildPickArgs(const LFImagePickerOptions& options) {
    std::ostringstream output;
    output << "{\"maxSelection\":"
           << std::max(1, options.maxSelection)
           << "}";
    return output.str();
}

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

std::string buildReleaseArgs(const std::string& selectionID) {
    return "{\"selectionID\":\"" + escapeJson(selectionID) + "\"}";
}

} // namespace

void LFImagePicker::pickImages(
        const LFImagePickerOptions& options,
        LFImagePickCallback callback) {
    if (!callback) return;

    LFNativeSender::getInstance().send(
            "image_picker.pick",
            buildPickArgs(options),
            [callback = std::move(callback)](const LFMethodResult& nativeResult) mutable {
                if (!nativeResult.ok) {
                    dispatchResult(
                            std::move(callback),
                            makeError(
                                    nativeResult.canceled ? "canceled" : "pick_failed",
                                    nativeResult.error.empty()
                                            ? "image_picker_failed"
                                            : nativeResult.error,
                                    nativeResult.canceled));
                    return;
                }

                LFImagePickResult result;
                try {
                    auto root = LFJSONParser::parse(nativeResult.data);
                    if (!root) {
                        dispatchResult(
                                std::move(callback),
                                makeError("invalid_result", "image_picker_result_invalid"));
                        return;
                    }
                    if (root->contains("selectionID")) {
                        result.selectionID = root->at("selectionID").asString();
                    }
                    if (root->contains("images")) {
                        const LFJSONValue& images = root->at("images");
                        if (images.isArray()) {
                            for (const LFJSONValue& value : images.asArray()) {
                                if (!value.isObject()) continue;
                                LFJSONObject::Ptr object = value.asObject();
                                LFImageInfo image;
                                if (object->contains("path")) {
                                    image.path = object->at("path").asString();
                                }
                                if (object->contains("name")) {
                                    image.name = object->at("name").asString();
                                }
                                if (object->contains("mimeType")) {
                                    image.mimeType = object->at("mimeType").asString();
                                }
                                if (object->contains("size")) {
                                    image.size = static_cast<int64_t>(
                                            object->at("size").asDouble());
                                }
                                if (object->contains("width")) {
                                    image.width = object->at("width").asInt();
                                }
                                if (object->contains("height")) {
                                    image.height = object->at("height").asInt();
                                }
                                if (!image.path.empty()) {
                                    result.images.push_back(std::move(image));
                                }
                            }
                        }
                    }
                } catch (...) {
                    dispatchResult(
                            std::move(callback),
                            makeError("invalid_result", "image_picker_result_parse_failed"));
                    return;
                }

                if (result.selectionID.empty() || result.images.empty()) {
                    dispatchResult(
                            std::move(callback),
                            makeError("empty_result", "没有选择图片"));
                    return;
                }
                result.ok = true;
                dispatchResult(std::move(callback), std::move(result));
            }
    );
}

void LFImagePicker::release(const std::string& selectionID) {
    if (selectionID.empty()) return;
    LFNativeSender::getInstance().send(
            "image_picker.release",
            buildReleaseArgs(selectionID),
            nullptr);
}
