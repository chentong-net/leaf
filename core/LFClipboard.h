#ifndef LEAF_LFCLIPBOARD_H
#define LEAF_LFCLIPBOARD_H

#include <functional>
#include <string>
#include <string_view>

/**
 * Platform clipboard bridge used by text input components.
 */
class LFClipboard {
public:
    using ReadHandler = std::function<std::string()>;
    using WriteHandler = std::function<void(std::string_view)>;

    static void setHandlers(ReadHandler readHandler, WriteHandler writeHandler);
    static std::string readText();
    static void writeText(std::string_view text);

private:
    LFClipboard() = delete;
};

#endif // LEAF_LFCLIPBOARD_H
