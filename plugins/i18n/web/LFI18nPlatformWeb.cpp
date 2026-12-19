#include "LFI18nPlatform.h"

#include <emscripten/em_js.h>

#include <cstdlib>

namespace {

EM_JS(char*, leafI18nGetBrowserLanguage, (), {
    let language = "";
    try {
        if (typeof navigator !== "undefined") {
            if (Array.isArray(navigator.languages)) {
                for (const candidate of navigator.languages) {
                    if (typeof candidate === "string" && candidate.length > 0) {
                        language = candidate;
                        break;
                    }
                }
            }
            if (!language && typeof navigator.language === "string") {
                language = navigator.language;
            }
        }
    } catch (error) {
        language = "";
    }
    return stringToNewUTF8(language);
});

std::string readBrowserLanguage() {
    char* rawLanguage = leafI18nGetBrowserLanguage();
    if (!rawLanguage) {
        return "";
    }

    std::string languageTag(rawLanguage);
    std::free(rawLanguage);
    return languageTag;
}

} // namespace

void LFI18nPlatform::getSystemLanguage(LFI18nPlatformLocaleCallback callback) {
    if (!callback) {
        return;
    }

    LFI18nPlatformLocaleResult result;
    result.locale = LFLocale::fromTag(readBrowserLanguage());
    result.ok = !result.locale.isEmpty();
    if (!result.ok) {
        result.error = "system_language_unavailable";
    }

    callback(result);
}
