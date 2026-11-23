#include "SseParser.h"

#include <utility>

namespace agent_client {

SseParser::SseParser(EventHandler handler)
    : m_handler(std::move(handler)) {
}

void SseParser::feed(std::string_view bytes) {
    m_buffer.append(bytes.data(), bytes.size());

    size_t lineEnd = 0;
    while ((lineEnd = m_buffer.find('\n')) != std::string::npos) {
        std::string line = m_buffer.substr(0, lineEnd);
        m_buffer.erase(0, lineEnd + 1);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        processLine(std::move(line));
    }
}

void SseParser::finish() {
    if (!m_buffer.empty()) {
        std::string line = std::move(m_buffer);
        m_buffer.clear();
        if (!line.empty() && line.back() == '\r') line.pop_back();
        processLine(std::move(line));
    }
    emitEvent();
}

void SseParser::processLine(std::string line) {
    if (line.empty()) {
        emitEvent();
        return;
    }
    if (line.front() == ':') return;

    const size_t colon = line.find(':');
    const std::string name = colon == std::string::npos
            ? line
            : line.substr(0, colon);
    std::string value = colon == std::string::npos
            ? std::string()
            : line.substr(colon + 1);
    if (!value.empty() && value.front() == ' ') {
        value.erase(value.begin());
    }

    if (name == "event") {
        m_event = std::move(value);
    } else if (name == "data") {
        if (!m_data.empty()) m_data.push_back('\n');
        m_data += value;
    }
}

void SseParser::emitEvent() {
    if (m_data.empty()) {
        m_event.clear();
        return;
    }
    SseEvent event;
    event.event = m_event.empty() ? "message" : m_event;
    event.data = std::move(m_data);
    m_data.clear();
    m_event.clear();
    if (m_handler) m_handler(std::move(event));
}

} // namespace agent_client
