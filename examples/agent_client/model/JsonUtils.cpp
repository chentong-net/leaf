#include "JsonUtils.h"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace agent_client {

namespace {

void appendEscaped(std::string& output, std::string_view value) {
    output.push_back('"');
    for (unsigned char character : value) {
        switch (character) {
            case '"':
                output += "\\\"";
                break;
            case '\\':
                output += "\\\\";
                break;
            case '\b':
                output += "\\b";
                break;
            case '\f':
                output += "\\f";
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
                if (character < 0x20) {
                    std::ostringstream escaped;
                    escaped << "\\u"
                            << std::hex
                            << std::setw(4)
                            << std::setfill('0')
                            << static_cast<int>(character);
                    output += escaped.str();
                } else {
                    output.push_back(static_cast<char>(character));
                }
                break;
        }
    }
    output.push_back('"');
}

void appendCompact(
        std::string& output,
        const LFJSONValue& value,
        size_t maxLength,
        size_t depth) {
    if (maxLength > 0 && output.size() >= maxLength) {
        return;
    }
    if (depth > 12) {
        output += "\"...\"";
        return;
    }

    if (value.isNull()) {
        output += "null";
    } else if (value.isBool()) {
        output += value.asBool() ? "true" : "false";
    } else if (value.isNumber()) {
        std::ostringstream number;
        number << std::setprecision(14) << value.asDouble();
        output += number.str();
    } else if (value.isString()) {
        appendEscaped(output, value.asString());
    } else if (value.isArray()) {
        output.push_back('[');
        bool first = true;
        for (const LFJSONValue& item : value.asArray()) {
            if (maxLength > 0 && output.size() >= maxLength) break;
            if (!first) output.push_back(',');
            first = false;
            appendCompact(output, item, maxLength, depth + 1);
        }
        output.push_back(']');
    } else if (value.isObject()) {
        output.push_back('{');
        bool first = true;
        for (const auto& [name, item] : value.asObject()->raw()) {
            if (maxLength > 0 && output.size() >= maxLength) break;
            if (!first) output.push_back(',');
            first = false;
            appendEscaped(output, name);
            output.push_back(':');
            appendCompact(output, item, maxLength, depth + 1);
        }
        output.push_back('}');
    }
}

} // namespace

std::string jsonQuote(std::string_view value) {
    std::string output;
    appendEscaped(output, value);
    return output;
}

std::string compactJson(const LFJSONValue& value, size_t maxLength) {
    std::string output;
    appendCompact(output, value, maxLength, 0);
    if (maxLength > 0 && output.size() > maxLength) {
        output.resize(maxLength);
        output += "...";
    }
    return output;
}

void JsonWriter::prepareValue() {
    if (m_afterKey) {
        m_afterKey = false;
        return;
    }
    if (m_firstValues.empty()) return;
    if (!m_firstValues.back()) {
        m_output.push_back(',');
    }
    m_firstValues.back() = false;
}

void JsonWriter::prepareKey() {
    if (!m_afterKey) {
        if (m_firstValues.empty()) return;
        if (!m_firstValues.back()) {
            m_output.push_back(',');
        }
        m_firstValues.back() = false;
    }
}

JsonWriter& JsonWriter::beginObject() {
    prepareValue();
    m_output.push_back('{');
    m_firstValues.push_back(true);
    return *this;
}

JsonWriter& JsonWriter::endObject() {
    m_output.push_back('}');
    if (!m_firstValues.empty()) m_firstValues.pop_back();
    return *this;
}

JsonWriter& JsonWriter::beginArray() {
    prepareValue();
    m_output.push_back('[');
    m_firstValues.push_back(true);
    return *this;
}

JsonWriter& JsonWriter::endArray() {
    m_output.push_back(']');
    if (!m_firstValues.empty()) m_firstValues.pop_back();
    return *this;
}

JsonWriter& JsonWriter::key(std::string_view name) {
    prepareKey();
    appendEscaped(m_output, name);
    m_output.push_back(':');
    m_afterKey = true;
    return *this;
}

JsonWriter& JsonWriter::string(std::string_view value) {
    prepareValue();
    appendEscaped(m_output, value);
    return *this;
}

JsonWriter& JsonWriter::number(double value) {
    prepareValue();
    if (!std::isfinite(value)) {
        m_output += "0";
        return *this;
    }
    std::ostringstream number;
    number << std::setprecision(14) << value;
    m_output += number.str();
    return *this;
}

JsonWriter& JsonWriter::boolean(bool value) {
    prepareValue();
    m_output += value ? "true" : "false";
    return *this;
}

JsonWriter& JsonWriter::nullValue() {
    prepareValue();
    m_output += "null";
    return *this;
}

JsonWriter& JsonWriter::raw(std::string_view value) {
    prepareValue();
    m_output.append(value);
    return *this;
}

} // namespace agent_client
