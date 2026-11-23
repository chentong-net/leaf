#include "LFClipboard.h"

#include <utility>

namespace {

LFClipboard::ReadHandler g_readHandler;
LFClipboard::WriteHandler g_writeHandler;

} // namespace

void LFClipboard::setHandlers(
        ReadHandler readHandler,
        WriteHandler writeHandler) {
    g_readHandler = std::move(readHandler);
    g_writeHandler = std::move(writeHandler);
}

std::string LFClipboard::readText() {
    return g_readHandler ? g_readHandler() : std::string();
}

void LFClipboard::writeText(std::string_view text) {
    if (g_writeHandler) g_writeHandler(text);
}
