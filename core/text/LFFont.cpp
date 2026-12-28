#include "text/LFFont.h"

#include "render/LFRenderer.h"

namespace {

void createChain(LFRenderer& renderer,
                 const char* name,
                 std::vector<std::string> fontNames) {
    renderer.createFontChain(name, fontNames);
}

} // namespace

void configureLFBundledFontChains(LFRenderer& renderer) {
    createChain(renderer, kLFEmojiFontFamily, {kLFEmojiFontFamily});
    createChain(renderer, kLFEmojiLightFontFamily, {kLFEmojiLightFontFamily});
    createChain(renderer, kLFEmojiMediumFontFamily, {kLFEmojiMediumFontFamily});
    createChain(renderer, kLFEmojiSemiBoldFontFamily, {kLFEmojiSemiBoldFontFamily});
    createChain(renderer, kLFEmojiBoldFontFamily, {kLFEmojiBoldFontFamily});

    createChain(
            renderer,
            kLFDefaultFontFamily,
            {kLFDefaultFontFamily, kLFEmojiFontFamily});
    createChain(
            renderer,
            fontFamilyForWeight(LFFontWeight::Medium),
            {fontFamilyForWeight(LFFontWeight::Medium), kLFEmojiMediumFontFamily});
    createChain(
            renderer,
            fontFamilyForWeight(LFFontWeight::SemiBold),
            {fontFamilyForWeight(LFFontWeight::SemiBold), kLFEmojiSemiBoldFontFamily});
    createChain(
            renderer,
            fontFamilyForWeight(LFFontWeight::Bold),
            {fontFamilyForWeight(LFFontWeight::Bold), kLFEmojiBoldFontFamily});
}
