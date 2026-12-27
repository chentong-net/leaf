#ifndef KODA_CLIENT_SSE_PARSER_H
#define KODA_CLIENT_SSE_PARSER_H

#include <functional>
#include <string>
#include <string_view>

namespace koda_client {

struct SseEvent {
    std::string event;
    std::string data;
};

class SseParser {
public:
    using EventHandler = std::function<void(SseEvent)>;

    explicit SseParser(EventHandler handler);

    void feed(std::string_view bytes);
    void finish();

private:
    void processLine(std::string line);
    void emitEvent();

    EventHandler m_handler;
    std::string m_buffer;
    std::string m_event;
    std::string m_data;
};

} // namespace koda_client

#endif // KODA_CLIENT_SSE_PARSER_H
