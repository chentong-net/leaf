#include "LFMathParser.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace {

LFMathExpressionPtr makeNode(LFMathExpressionType type) {
    auto node = std::make_shared<LFMathExpression>();
    node->type = type;
    return node;
}

size_t utf8Length(unsigned char first) {
    if ((first & 0x80) == 0) return 1;
    if ((first & 0xE0) == 0xC0) return 2;
    if ((first & 0xF0) == 0xE0) return 3;
    if ((first & 0xF8) == 0xF0) return 4;
    return 1;
}

uint32_t decodeUtf8(std::string_view text, size_t begin, size_t end) {
    if (begin >= end) return 0;
    const unsigned char first = static_cast<unsigned char>(text[begin]);
    uint32_t value = 0;
    const size_t length = std::min(utf8Length(first), end - begin);
    if (length == 1) return first < 0x80 ? first : 0xFFFD;
    value = first & ((1u << (7 - length)) - 1);
    for (size_t index = 1; index < length; ++index) {
        value = (value << 6) | (static_cast<unsigned char>(text[begin + index]) & 0x3F);
    }
    return value;
}

std::string encodeUtf8(uint32_t cp) {
    std::string out;
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return out;
}

LFMathRole roleFor(uint32_t cp) {
    switch (cp) {
        case '+': case 0x2212: case 0x00B1: case 0x2213: case 0x00D7:
        case 0x00F7: case 0x00B7: case 0x22C5: case 0x2217: case 0x2218:
        case 0x2295: case 0x2297: case 0x222A: case 0x2229: case 0x2216:
            return LFMathRole::Binary;
        case '=': case '<': case '>': case 0x2260: case 0x2264: case 0x2265:
        case 0x226A: case 0x226B: case 0x2248: case 0x2261: case 0x223C:
        case 0x2243: case 0x2245: case 0x221D: case 0x2208: case 0x2209:
        case 0x220B: case 0x2282: case 0x2283: case 0x2286: case 0x2287:
        case 0x2192: case 0x2190: case 0x2194: case 0x21D2: case 0x21D0:
        case 0x21D4: case 0x21A6:
            return LFMathRole::Relation;
        case '(': case '[': case 0x7B: case 0x27E8: case 0x2308: case 0x230A:
            return LFMathRole::Open;
        case ')': case ']': case 0x7D: case 0x27E9: case 0x2309: case 0x230B:
            return LFMathRole::Close;
        case ',': case ';':
            return LFMathRole::Punctuation;
        default:
            return LFMathRole::Ordinary;
    }
}

struct CommandSymbol {
    uint32_t cp;
    LFMathRole role;
    bool limits;
};

class Parser {
public:
    explicit Parser(std::string_view source) : m_source(source) {}

    LFMathParseResult run() {
        LFMathParseResult result;
        LFMathExpressionPtr root = parseRow(false);
        skipSpace();
        if (m_error.empty() && m_pos != m_source.size()) fail("unexpected token");
        if (!m_error.empty()) {
            result.error = m_error;
            result.errorOffset = m_errorOffset;
            return result;
        }
        result.root = root ? root : makeRow({});
        return result;
    }

private:
    std::string_view m_source;
    size_t m_pos = 0;
    size_t m_errorOffset = 0;
    std::string m_error;
    int m_nesting = 0;

    bool enterNested() {
        if (m_nesting >= 128) {
            fail("formula nesting is too deep");
            return false;
        }
        ++m_nesting;
        return true;
    }

    void fail(const std::string& message) {
        if (!m_error.empty()) return;
        m_error = message;
        m_errorOffset = m_pos;
    }

    void skipSpace() {
        while (m_pos < m_source.size() && std::isspace(static_cast<unsigned char>(m_source[m_pos]))) {
            ++m_pos;
        }
    }

    bool atCommand(std::string_view name) const {
        if (m_pos + 1 + name.size() > m_source.size() || m_source[m_pos] != '\\') return false;
        if (m_source.substr(m_pos + 1, name.size()) != name) return false;
        const size_t after = m_pos + 1 + name.size();
        if (after < m_source.size() && std::isalpha(static_cast<unsigned char>(m_source[after]))) return false;
        return true;
    }

    LFMathExpressionPtr makeRow(std::vector<LFMathExpressionPtr> children) {
        if (children.size() == 1) return children.front();
        auto node = makeNode(LFMathExpressionType::Row);
        auto mutableNode = std::const_pointer_cast<LFMathExpression>(node);
        mutableNode->children = std::move(children);
        return node;
    }

    LFMathExpressionPtr symbol(uint32_t cp, LFMathRole role, LFMathVariant variant = LFMathVariant::Normal) {
        auto node = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Symbol));
        node->codepoint = cp;
        node->text = encodeUtf8(cp);
        node->role = static_cast<uint32_t>(role);
        node->variant = variant;
        return node;
    }

    std::string readCommandName() {
        if (m_pos >= m_source.size() || m_source[m_pos] != '\\') return {};
        ++m_pos;
        if (m_pos >= m_source.size()) {
            fail("trailing backslash");
            return {};
        }
        if (!std::isalpha(static_cast<unsigned char>(m_source[m_pos]))) {
            return std::string(1, m_source[m_pos++]);
        }
        const size_t begin = m_pos;
        while (m_pos < m_source.size() && std::isalpha(static_cast<unsigned char>(m_source[m_pos]))) ++m_pos;
        return std::string(m_source.substr(begin, m_pos - begin));
    }

    std::string readRawGroup(bool trimOuterSpace) {
        skipSpace();
        if (m_pos >= m_source.size() || m_source[m_pos] != '{') {
            fail("expected '{'");
            return {};
        }
        ++m_pos;
        const size_t begin = m_pos;
        int depth = 1;
        while (m_pos < m_source.size()) {
            const char c = m_source[m_pos];
            if (c == '\\' && m_pos + 1 < m_source.size()) {
                m_pos += 2;
                continue;
            }
            if (c == '{') ++depth;
            if (c == '}' && --depth == 0) {
                std::string value(m_source.substr(begin, m_pos - begin));
                ++m_pos;
                if (trimOuterSpace) {
                    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.erase(value.begin());
                    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
                }
                return value;
            }
            ++m_pos;
        }
        fail("unclosed group");
        return {};
    }

    std::string readDelimiter() {
        skipSpace();
        if (m_pos >= m_source.size()) {
            fail("missing delimiter");
            return {};
        }
        if (m_source[m_pos] == '.') {
            ++m_pos;
            return {};
        }
        if (m_source[m_pos] == '\\') {
            const size_t saved = m_pos;
            const std::string command = readCommandName();
            static const std::unordered_map<std::string, uint32_t> delimiters = {
                {"langle", 0x27E8}, {"rangle", 0x27E9}, {"lvert", '|'}, {"rvert", '|'},
                {"vert", '|'}, {"Vert", 0x2016}, {"|", 0x2016}, {"lVert", 0x2016}, {"rVert", 0x2016}
            };
            if (command == "{") return "{";
            if (command == "}") return "}";
            if (command == "\\") return "";
            auto it = delimiters.find(command);
            if (it != delimiters.end()) return encodeUtf8(it->second);
            m_pos = saved;
            fail("unsupported delimiter");
            return {};
        }
        const size_t length = std::min(utf8Length(static_cast<unsigned char>(m_source[m_pos])), m_source.size() - m_pos);
        std::string value(m_source.substr(m_pos, length));
        m_pos += length;
        return value;
    }

    LFMathExpressionPtr parseRequiredArg() {
        skipSpace();
        if (m_pos < m_source.size() && m_source[m_pos] == '{') {
            if (!enterNested()) return makeRow({});
            ++m_pos;
            LFMathExpressionPtr row = parseRow(false);
            skipSpace();
            if (m_pos >= m_source.size() || m_source[m_pos] != '}') {
                fail("expected '}'");
                --m_nesting;
                return makeRow({});
            }
            ++m_pos;
            --m_nesting;
            return row;
        }
        return parseAtom();
    }

    LFMathExpressionPtr parseRow(bool stopAtRight) {
        std::vector<LFMathExpressionPtr> values;
        while (true) {
            skipSpace();
            if (m_pos >= m_source.size() || m_source[m_pos] == '}') break;
            if (stopAtRight && atCommand("right")) break;
            if (!m_error.empty()) break;
            LFMathExpressionPtr value = parseScriptedAtom();
            if (value) values.push_back(value);
            if (!m_error.empty()) break;
        }
        return makeRow(std::move(values));
    }

    LFMathExpressionPtr parseScriptedAtom() {
        LFMathExpressionPtr base = parseAtom();
        if (!base || !m_error.empty()) return base;
        LFMathExpressionPtr superscript;
        LFMathExpressionPtr subscript;
        while (true) {
            skipSpace();
            if (m_pos >= m_source.size()) break;
            const char marker = m_source[m_pos];
            if (marker != '^' && marker != '_' && marker != '\'') break;
            if (marker == '\'') {
                std::vector<LFMathExpressionPtr> primes;
                if (superscript) primes.push_back(superscript);
                while (m_pos < m_source.size() && m_source[m_pos] == '\'') {
                    ++m_pos;
                    primes.push_back(symbol(0x2032, LFMathRole::Ordinary));
                }
                superscript = makeRow(std::move(primes));
                continue;
            }
            ++m_pos;
            LFMathExpressionPtr value = parseRequiredArg();
            if (marker == '^') {
                if (superscript) fail("double superscript");
                superscript = value;
            } else {
                if (subscript) fail("double subscript");
                subscript = value;
            }
        }
        if (!superscript && !subscript) return base;
        auto node = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Scripts));
        node->children.push_back(base);
        node->superscript = std::move(superscript);
        node->subscript = std::move(subscript);
        if ((base->type == LFMathExpressionType::Symbol || base->type == LFMathExpressionType::Row) && base->limits) {
            node->type = LFMathExpressionType::Limits;
            node->role = base->role;
        }
        return node;
    }

    LFMathExpressionPtr parseAtom() {
        skipSpace();
        if (m_pos >= m_source.size()) {
            fail("missing argument");
            return {};
        }
        const char c = m_source[m_pos];
        if (c == '{') {
            if (!enterNested()) return {};
            ++m_pos;
            LFMathExpressionPtr row = parseRow(false);
            skipSpace();
            if (m_pos >= m_source.size() || m_source[m_pos] != '}') {
                fail("unclosed group");
                --m_nesting;
                return makeRow({});
            }
            ++m_pos;
            --m_nesting;
            return row;
        }
        if (c == '}') {
            fail("unexpected '}'");
            return {};
        }
        if (c == '\\') return parseCommand();
        if (c == '^' || c == '_') {
            fail("missing script base");
            ++m_pos;
            return {};
        }
        if (c == '&') {
            fail("unexpected alignment tab");
            ++m_pos;
            return {};
        }
        const size_t length = std::min(utf8Length(static_cast<unsigned char>(c)), m_source.size() - m_pos);
        const uint32_t cp = decodeUtf8(m_source, m_pos, m_pos + length);
        m_pos += length;
        if (cp == '-') return symbol(0x2212, LFMathRole::Binary);
        if (cp == '*') return symbol(0x2217, LFMathRole::Binary);
        return symbol(cp, roleFor(cp));
    }

    LFMathExpressionPtr wrapVariant(LFMathVariant variant, LFMathExpressionPtr child) {
        auto node = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Style));
        node->variant = variant;
        node->children.push_back(std::move(child));
        return node;
    }

    LFMathExpressionPtr wrapAccent(const std::string& accent, LFMathExpressionPtr child, bool line) {
        auto node = std::const_pointer_cast<LFMathExpression>(makeNode(line ? LFMathExpressionType::Overline : LFMathExpressionType::Accent));
        node->accent = accent;
        node->children.push_back(std::move(child));
        return node;
    }

    LFMathExpressionPtr parseDelimited() {
        if (!enterNested()) return {};
        const std::string left = readDelimiter();
        LFMathExpressionPtr body = parseRow(true);
        if (!m_error.empty()) {
            --m_nesting;
            return {};
        }
        skipSpace();
        if (!atCommand("right")) {
            fail("missing \\right");
            --m_nesting;
            return {};
        }
        readCommandName();
        const std::string right = readDelimiter();
        auto node = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
        node->leftDelimiter = left;
        node->rightDelimiter = right;
        node->children.push_back(std::move(body));
        --m_nesting;
        return node;
    }

    bool findEnvironmentEnd(const std::string& env, size_t contentBegin, size_t& contentEnd, size_t& afterEnd) {
        int depth = 1;
        size_t cursor = contentBegin;
        while (cursor < m_source.size()) {
            const size_t slash = m_source.find('\\', cursor);
            if (slash == std::string_view::npos) break;
            size_t namePos = slash + 1;
            size_t nameEnd = namePos;
            while (nameEnd < m_source.size() && std::isalpha(static_cast<unsigned char>(m_source[nameEnd]))) ++nameEnd;
            const std::string_view name = m_source.substr(namePos, nameEnd - namePos);
            if (name == "begin" || name == "end") {
                size_t brace = nameEnd;
                while (brace < m_source.size() && std::isspace(static_cast<unsigned char>(m_source[brace]))) ++brace;
                if (brace < m_source.size() && m_source[brace] == '{') {
                    const size_t close = m_source.find('}', brace + 1);
                    if (close != std::string_view::npos) {
                        const std::string_view envName = m_source.substr(brace + 1, close - brace - 1);
                        if (name == "begin") {
                            ++depth;
                        } else {
                            --depth;
                            if (depth == 0) {
                                contentEnd = slash;
                                afterEnd = close + 1;
                                return envName == env;
                            }
                        }
                        cursor = close + 1;
                        continue;
                    }
                }
            }
            cursor = slash + 1;
        }
        return false;
    }

    static std::vector<std::string> splitEnvironmentRows(std::string_view raw) {
        std::vector<std::string> rowStrings;
        size_t rowBegin = 0;
        int braceDepth = 0;
        int envDepth = 0;
        for (size_t i = 0; i < raw.size(); ++i) {
            const char c = raw[i];
            if (c == '\\') {
                if (i + 1 < raw.size() && raw[i + 1] == '\\' && braceDepth == 0 && envDepth == 0) {
                    rowStrings.push_back(std::string(raw.substr(rowBegin, i - rowBegin)));
                    i += 1;
                    rowBegin = i + 1;
                    continue;
                }
                size_t end = i + 1;
                while (end < raw.size() && std::isalpha(static_cast<unsigned char>(raw[end]))) ++end;
                const std::string_view cmd = raw.substr(i + 1, end - i - 1);
                if (cmd == "begin") ++envDepth;
                else if (cmd == "end" && envDepth > 0) --envDepth;
                i = end - 1;
                continue;
            }
            if (c == '{') ++braceDepth;
            else if (c == '}' && braceDepth > 0) --braceDepth;
        }
        rowStrings.push_back(std::string(raw.substr(rowBegin)));
        return rowStrings;
    }

    LFMathExpressionPtr parseEnvironment(const std::string& env) {
        const size_t contentBegin = m_pos;
        size_t contentEnd = 0;
        size_t afterEnd = 0;
        if (!findEnvironmentEnd(env, contentBegin, contentEnd, afterEnd)) {
            fail("mismatched environment end");
            return {};
        }
        const std::string_view raw = m_source.substr(contentBegin, contentEnd - contentBegin);
        std::vector<std::string> rawRows = splitEnvironmentRows(raw);
        auto matrix = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Matrix));
        matrix->text = env;
        for (size_t rowIndex = 0; rowIndex < rawRows.size(); ++rowIndex) {
            std::vector<std::string> rowCells;
            std::string_view rowRaw = rawRows[rowIndex];
            size_t begin = 0;
            int braceDepth = 0;
            int envDepth = 0;
            for (size_t i = 0; i <= rowRaw.size(); ++i) {
                const bool end = i == rowRaw.size();
                const char c = end ? '\0' : rowRaw[i];
                if (!end && c == '\\') {
                    size_t e = i + 1;
                    while (e < rowRaw.size() && std::isalpha(static_cast<unsigned char>(rowRaw[e]))) ++e;
                    const std::string_view cmd = rowRaw.substr(i + 1, e - i - 1);
                    if (cmd == "begin") ++envDepth;
                    else if (cmd == "end" && envDepth > 0) --envDepth;
                    i = e - 1;
                    continue;
                }
                if (!end && c == '{') ++braceDepth;
                else if (!end && c == '}' && braceDepth > 0) --braceDepth;
                else if ((end || c == '&') && braceDepth == 0 && envDepth == 0) {
                    rowCells.emplace_back(rowRaw.substr(begin, i - begin));
                    begin = i + 1;
                }
            }
            std::vector<LFMathExpressionPtr> row;
            for (const std::string& cell : rowCells) {
                std::string trimmed = cell;
                while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
                while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
                if (trimmed.empty() && rowIndex + 1 == rawRows.size() && rowCells.size() == 1) continue;
                Parser parser(trimmed);
                LFMathParseResult parsed = parser.run();
                if (!parsed.ok()) {
                    m_error = parsed.error;
                    m_errorOffset = contentBegin + parsed.errorOffset;
                    return {};
                }
                row.push_back(parsed.root);
            }
            if (!row.empty()) matrix->rows.push_back(std::move(row));
        }
        if (matrix->rows.empty()) fail("empty environment");
        LFMathExpressionPtr result = matrix;
        if (env == "pmatrix") {
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter = "(";
            wrap->rightDelimiter = ")";
            wrap->children.push_back(result);
            result = wrap;
        } else if (env == "cases") {
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter = "{";
            wrap->text = "cases";
            wrap->children.push_back(result);
            result = wrap;
        } else if (env == "bmatrix") {
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter = "["; wrap->rightDelimiter = "]"; wrap->children.push_back(result); result = wrap;
        } else if (env == "Bmatrix") {
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter = "{"; wrap->rightDelimiter = "}"; wrap->children.push_back(result); result = wrap;
        } else if (env == "vmatrix") {
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter = "|"; wrap->rightDelimiter = "|"; wrap->children.push_back(result); result = wrap;
        } else if (env == "Vmatrix") {
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter = "\xE2\x80\x96"; wrap->rightDelimiter = "\xE2\x80\x96"; wrap->children.push_back(result); result = wrap;
        }
        m_pos = afterEnd;
        return result;
    }

    LFMathExpressionPtr parseCommand() {
        const size_t commandStart = m_pos;
        const std::string name = readCommandName();
        if (!m_error.empty()) return {};
        static const std::unordered_map<std::string, CommandSymbol> symbols = {
            {"alpha",{0x03B1,LFMathRole::Ordinary,false}},{"beta",{0x03B2,LFMathRole::Ordinary,false}},
            {"gamma",{0x03B3,LFMathRole::Ordinary,false}},{"delta",{0x03B4,LFMathRole::Ordinary,false}},
            {"epsilon",{0x03F5,LFMathRole::Ordinary,false}},{"varepsilon",{0x03B5,LFMathRole::Ordinary,false}},
            {"zeta",{0x03B6,LFMathRole::Ordinary,false}},{"eta",{0x03B7,LFMathRole::Ordinary,false}},
            {"theta",{0x03B8,LFMathRole::Ordinary,false}},{"vartheta",{0x03D1,LFMathRole::Ordinary,false}},
            {"iota",{0x03B9,LFMathRole::Ordinary,false}},{"kappa",{0x03BA,LFMathRole::Ordinary,false}},
            {"lambda",{0x03BB,LFMathRole::Ordinary,false}},{"mu",{0x03BC,LFMathRole::Ordinary,false}},
            {"nu",{0x03BD,LFMathRole::Ordinary,false}},{"xi",{0x03BE,LFMathRole::Ordinary,false}},
            {"pi",{0x03C0,LFMathRole::Ordinary,false}},{"varpi",{0x03D6,LFMathRole::Ordinary,false}},
            {"rho",{0x03C1,LFMathRole::Ordinary,false}},{"varrho",{0x03F1,LFMathRole::Ordinary,false}},
            {"sigma",{0x03C3,LFMathRole::Ordinary,false}},{"varsigma",{0x03C2,LFMathRole::Ordinary,false}},
            {"tau",{0x03C4,LFMathRole::Ordinary,false}},{"upsilon",{0x03C5,LFMathRole::Ordinary,false}},
            {"phi",{0x03D5,LFMathRole::Ordinary,false}},{"varphi",{0x03C6,LFMathRole::Ordinary,false}},
            {"chi",{0x03C7,LFMathRole::Ordinary,false}},{"psi",{0x03C8,LFMathRole::Ordinary,false}},
            {"omega",{0x03C9,LFMathRole::Ordinary,false}},
            {"Gamma",{0x0393,LFMathRole::Ordinary,false}},{"Delta",{0x0394,LFMathRole::Ordinary,false}},
            {"Theta",{0x0398,LFMathRole::Ordinary,false}},{"Lambda",{0x039B,LFMathRole::Ordinary,false}},
            {"Xi",{0x039E,LFMathRole::Ordinary,false}},{"Pi",{0x03A0,LFMathRole::Ordinary,false}},
            {"Sigma",{0x03A3,LFMathRole::Ordinary,false}},{"Upsilon",{0x03A5,LFMathRole::Ordinary,false}},
            {"Phi",{0x03A6,LFMathRole::Ordinary,false}},{"Psi",{0x03A8,LFMathRole::Ordinary,false}},
            {"Omega",{0x03A9,LFMathRole::Ordinary,false}},
            {"pm",{0x00B1,LFMathRole::Binary,false}},{"mp",{0x2213,LFMathRole::Binary,false}},
            {"times",{0x00D7,LFMathRole::Binary,false}},{"div",{0x00F7,LFMathRole::Binary,false}},
            {"cdot",{0x22C5,LFMathRole::Binary,false}},{"ast",{0x2217,LFMathRole::Binary,false}},
            {"circ",{0x2218,LFMathRole::Binary,false}},{"oplus",{0x2295,LFMathRole::Binary,false}},
            {"otimes",{0x2297,LFMathRole::Binary,false}},{"cup",{0x222A,LFMathRole::Binary,false}},
            {"cap",{0x2229,LFMathRole::Binary,false}},{"setminus",{0x2216,LFMathRole::Binary,false}},
            {"le",{0x2264,LFMathRole::Relation,false}},{"leq",{0x2264,LFMathRole::Relation,false}},
            {"ge",{0x2265,LFMathRole::Relation,false}},{"geq",{0x2265,LFMathRole::Relation,false}},
            {"ne",{0x2260,LFMathRole::Relation,false}},{"neq",{0x2260,LFMathRole::Relation,false}},
            {"approx",{0x2248,LFMathRole::Relation,false}},{"equiv",{0x2261,LFMathRole::Relation,false}},
            {"sim",{0x223C,LFMathRole::Relation,false}},{"simeq",{0x2243,LFMathRole::Relation,false}},
            {"cong",{0x2245,LFMathRole::Relation,false}},{"propto",{0x221D,LFMathRole::Relation,false}},
            {"ll",{0x226A,LFMathRole::Relation,false}},{"gg",{0x226B,LFMathRole::Relation,false}},
            {"in",{0x2208,LFMathRole::Relation,false}},{"notin",{0x2209,LFMathRole::Relation,false}},
            {"ni",{0x220B,LFMathRole::Relation,false}},{"subset",{0x2282,LFMathRole::Relation,false}},
            {"supset",{0x2283,LFMathRole::Relation,false}},{"subseteq",{0x2286,LFMathRole::Relation,false}},
            {"supseteq",{0x2287,LFMathRole::Relation,false}},{"to",{0x2192,LFMathRole::Relation,false}},
            {"rightarrow",{0x2192,LFMathRole::Relation,false}},{"leftarrow",{0x2190,LFMathRole::Relation,false}},
            {"leftrightarrow",{0x2194,LFMathRole::Relation,false}},{"Rightarrow",{0x21D2,LFMathRole::Relation,false}},
            {"Leftarrow",{0x21D0,LFMathRole::Relation,false}},{"Leftrightarrow",{0x21D4,LFMathRole::Relation,false}},
            {"mapsto",{0x21A6,LFMathRole::Relation,false}},{"infty",{0x221E,LFMathRole::Ordinary,false}},
            {"partial",{0x2202,LFMathRole::Ordinary,false}},{"nabla",{0x2207,LFMathRole::Ordinary,false}},
            {"forall",{0x2200,LFMathRole::Ordinary,false}},{"exists",{0x2203,LFMathRole::Ordinary,false}},
            {"nexists",{0x2204,LFMathRole::Ordinary,false}},{"neg",{0x00AC,LFMathRole::Ordinary,false}},
            {"land",{0x2227,LFMathRole::Binary,false}},{"lor",{0x2228,LFMathRole::Binary,false}},
            {"wedge",{0x2227,LFMathRole::Binary,false}},{"vee",{0x2228,LFMathRole::Binary,false}},
            {"emptyset",{0x2205,LFMathRole::Ordinary,false}},{"varnothing",{0x2205,LFMathRole::Ordinary,false}},
            {"aleph",{0x2135,LFMathRole::Ordinary,false}},{"hbar",{0x210F,LFMathRole::Ordinary,false}},
            {"ell",{0x2113,LFMathRole::Ordinary,false}},{"Re",{0x211C,LFMathRole::Ordinary,false}},
            {"Im",{0x2111,LFMathRole::Ordinary,false}},{"angle",{0x2220,LFMathRole::Ordinary,false}},
            {"triangle",{0x25B3,LFMathRole::Ordinary,false}},{"ldots",{0x2026,LFMathRole::Ordinary,false}},
            {"dots",{0x2026,LFMathRole::Ordinary,false}},{"cdots",{0x22EF,LFMathRole::Ordinary,false}},
            {"vdots",{0x22EE,LFMathRole::Ordinary,false}},{"ddots",{0x22F1,LFMathRole::Ordinary,false}},
            {"sum",{0x2211,LFMathRole::Operator,true}},{"prod",{0x220F,LFMathRole::Operator,true}},
            {"coprod",{0x2210,LFMathRole::Operator,true}},{"int",{0x222B,LFMathRole::Operator,false}},
            {"iint",{0x222C,LFMathRole::Operator,false}},{"iiint",{0x222D,LFMathRole::Operator,false}},
            {"oint",{0x222E,LFMathRole::Operator,false}},{"bigcup",{0x22C3,LFMathRole::Operator,true}},
            {"bigcap",{0x22C2,LFMathRole::Operator,true}},
            {"lvert",{'|',LFMathRole::Open,false}},{"rvert",{'|',LFMathRole::Close,false}},
            {"vert",{'|',LFMathRole::Ordinary,false}},{"Vert",{0x2016,LFMathRole::Ordinary,false}},
            {"langle",{0x27E8,LFMathRole::Open,false}},{"rangle",{0x27E9,LFMathRole::Close,false}},
            {"{",{'{',LFMathRole::Open,false}},{"}",{'\x7d',LFMathRole::Close,false}},
            {"_",{'_',LFMathRole::Ordinary,false}},{"%",{'%',LFMathRole::Ordinary,false}},
            {"&",{'&',LFMathRole::Ordinary,false}},{"#",{'#',LFMathRole::Ordinary,false}},
            {"$",{'$',LFMathRole::Ordinary,false}}
        };
        auto symbolIt = symbols.find(name);
        if (symbolIt != symbols.end()) {
            auto value = symbol(symbolIt->second.cp, symbolIt->second.role);
            std::const_pointer_cast<LFMathExpression>(value)->limits = symbolIt->second.limits;
            return value;
        }
        if (name == ",") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=3.0f/18.0f; return n; }
        if (name == ":") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=4.0f/18.0f; return n; }
        if (name == ";") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=5.0f/18.0f; return n; }
        if (name == "!") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=-3.0f/18.0f; return n; }
        if (name == "quad") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=1.0f; return n; }
        if (name == "qquad") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=2.0f; return n; }
        if (name == " ") { auto n=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Space)); n->spaceEm=0.3333f; return n; }
        if (name == "frac" || name == "dfrac" || name == "tfrac") {
            LFMathExpressionPtr numerator = parseRequiredArg();
            LFMathExpressionPtr denominator = parseRequiredArg();
            auto fraction = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Fraction));
            fraction->numerator = numerator;
            fraction->denominator = denominator;
            if (name == "dfrac") return wrapStyle(LFMathStyle::Display, fraction);
            if (name == "tfrac") return wrapStyle(LFMathStyle::Text, fraction);
            return fraction;
        }
        if (name == "binom") {
            LFMathExpressionPtr top = parseRequiredArg();
            LFMathExpressionPtr bottom = parseRequiredArg();
            auto fraction = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Fraction));
            fraction->numerator = top;
            fraction->denominator = bottom;
            fraction->limits = true;
            auto wrap = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Delimited));
            wrap->leftDelimiter="("; wrap->rightDelimiter=")"; wrap->children.push_back(fraction);
            return wrap;
        }
        if (name == "sqrt") {
            skipSpace();
            LFMathExpressionPtr index;
            if (m_pos < m_source.size() && m_source[m_pos] == '[') {
                ++m_pos;
                const size_t indexBegin = m_pos;
                int braceDepth = 0;
                size_t indexEnd = std::string_view::npos;
                while (m_pos < m_source.size()) {
                    const char c = m_source[m_pos];
                    if (c == '\\' && m_pos + 1 < m_source.size()) {
                        m_pos += 2;
                        continue;
                    }
                    if (c == '{') ++braceDepth;
                    else if (c == '}' && braceDepth > 0) --braceDepth;
                    else if (c == ']' && braceDepth == 0) { indexEnd = m_pos; ++m_pos; break; }
                    ++m_pos;
                }
                if (indexEnd == std::string_view::npos) {
                    fail("unclosed root index");
                    return {};
                }
                Parser indexParser(m_source.substr(indexBegin, indexEnd - indexBegin));
                LFMathParseResult parsed = indexParser.run();
                if (!parsed.ok()) {
                    fail(parsed.error);
                    return {};
                }
                index = parsed.root;
            }
            LFMathExpressionPtr radicand = parseRequiredArg();
            auto root = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Sqrt));
            root->radicand = radicand;
            root->superscript = index;
            return root;
        }
        if (name == "left") return parseDelimited();
        if (name == "begin") {
            skipSpace();
            const std::string env = readRawGroup(false);
            if (!m_error.empty()) return {};
            if (env!="matrix" && env!="pmatrix" && env!="bmatrix" && env!="Bmatrix" && env!="vmatrix" && env!="Vmatrix" && env!="cases" && env!="aligned" && env!="gathered") {
                m_pos = commandStart;
                fail("unsupported environment: " + env);
                return {};
            }
            return parseEnvironment(env);
        }
        if (name == "text") {
            auto node = std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Text));
            node->text = readRawGroup(true);
            return node;
        }
        if (name == "operatorname") {
            return wrapVariant(LFMathVariant::Roman, parseRequiredArg());
        }
        static const std::unordered_map<std::string,LFMathVariant> variants = {
            {"mathrm",LFMathVariant::Roman},{"mathbf",LFMathVariant::Bold},{"mathit",LFMathVariant::Italic},
            {"mathbb",LFMathVariant::DoubleStruck},{"mathcal",LFMathVariant::Script},{"mathscr",LFMathVariant::Script},
            {"mathfrak",LFMathVariant::Fraktur},{"mathsf",LFMathVariant::SansSerif},{"mathtt",LFMathVariant::Monospace},
            {"boldsymbol",LFMathVariant::BoldItalic}
        };
        auto variantIt=variants.find(name);
        if (variantIt!=variants.end()) return wrapVariant(variantIt->second, parseRequiredArg());
        if (name=="overline" || name=="underline" || name=="bar") {
            LFMathExpressionPtr child=parseRequiredArg();
            if (name=="underline") {
                auto node=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Underline)); node->children.push_back(child); return node;
            }
            if (name=="bar") return wrapAccent("bar",child,false);
            return wrapAccent(name,child,true);
        }
        static const std::unordered_map<std::string,std::string> accents={{"hat","hat"},{"widehat","widehat"},{"tilde","tilde"},{"widetilde","widetilde"},{"vec","vec"},{"dot","dot"},{"ddot","ddot"},{"check","check"},{"breve","breve"},{"acute","acute"},{"grave","grave"}};
        auto accentIt=accents.find(name);
        if (accentIt!=accents.end()) return wrapAccent(accentIt->second,parseRequiredArg(),false);
        static const std::unordered_map<std::string,uint32_t> functions={{"sin",0},{"cos",0},{"tan",0},{"cot",0},{"sec",0},{"csc",0},{"arcsin",0},{"arccos",0},{"arctan",0},{"sinh",0},{"cosh",0},{"tanh",0},{"log",0},{"ln",0},{"lg",0},{"exp",0},{"lim",1},{"max",1},{"min",1},{"sup",1},{"inf",1},{"det",0},{"gcd",0}};
        auto functionIt=functions.find(name);
        if (functionIt!=functions.end()) {
            std::vector<LFMathExpressionPtr> letters;
            for (char ch:name) letters.push_back(symbol(static_cast<unsigned char>(ch),LFMathRole::Ordinary,LFMathVariant::Roman));
            auto row=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Row)); row->children=std::move(letters); row->limits=functionIt->second!=0; row->role=static_cast<uint32_t>(LFMathRole::Operator); return row;
        }
        m_pos = commandStart;
        fail("unsupported command: \\" + name);
        return {};
    }

    LFMathExpressionPtr wrapStyle(LFMathStyle style, LFMathExpressionPtr child) {
        auto node=std::const_pointer_cast<LFMathExpression>(makeNode(LFMathExpressionType::Style)); node->style=style; node->forceStyle=true; node->children.push_back(std::move(child)); return node;
    }
};

} // namespace

LFMathParseResult LFMathParser::parse(std::string_view source) {
    Parser parser(source);
    return parser.run();
}
