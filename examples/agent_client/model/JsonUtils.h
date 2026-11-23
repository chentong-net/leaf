#ifndef AGENT_CLIENT_JSON_UTILS_H
#define AGENT_CLIENT_JSON_UTILS_H

#include "LFJSONParser.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace agent_client {

std::string jsonQuote(std::string_view value);
std::string compactJson(const LFJSONValue& value, size_t maxLength = 0);

class JsonWriter {
public:
    JsonWriter& beginObject();
    JsonWriter& endObject();
    JsonWriter& beginArray();
    JsonWriter& endArray();
    JsonWriter& key(std::string_view name);
    JsonWriter& string(std::string_view value);
    JsonWriter& number(double value);
    JsonWriter& boolean(bool value);
    JsonWriter& nullValue();
    JsonWriter& raw(std::string_view value);

    const std::string& str() const { return m_output; }
    std::string take() { return std::move(m_output); }

private:
    void prepareValue();
    void prepareKey();

    std::string m_output;
    std::vector<bool> m_firstValues;
    bool m_afterKey = false;
};

} // namespace agent_client

#endif // AGENT_CLIENT_JSON_UTILS_H
