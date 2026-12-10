#include "KodaServerApi.h"

#include "JsonUtils.h"
#include "SseParser.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace agent_client {

namespace {

std::string encodePathComponent(const std::string& value) {
    std::ostringstream encoded;
    encoded << std::uppercase << std::hex;
    for (unsigned char character : value) {
        if (std::isalnum(character) ||
            character == '-' ||
            character == '_' ||
            character == '.' ||
            character == '~') {
            encoded << static_cast<char>(character);
        } else {
            encoded << '%'
                    << std::setw(2)
                    << std::setfill('0')
                    << static_cast<int>(character);
        }
    }
    return encoded.str();
}

std::string headerValue(
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::string& name) {
    for (const auto& [key, value] : headers) {
        if (key.size() != name.size()) continue;
        bool equal = true;
        for (size_t index = 0; index < key.size(); ++index) {
            if (std::tolower(static_cast<unsigned char>(key[index])) !=
                std::tolower(static_cast<unsigned char>(name[index]))) {
                equal = false;
                break;
            }
        }
        if (equal) return value;
    }
    return {};
}

bool containsEventStream(
        const std::vector<std::pair<std::string, std::string>>& headers) {
    std::string contentType = headerValue(headers, "content-type");
    std::transform(
            contentType.begin(),
            contentType.end(),
            contentType.begin(),
            [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
    return contentType.find("text/event-stream") != std::string::npos;
}

const LFJSONValue* objectField(const LFJSONObject::Ptr& object, const char* name) {
    if (!object) return nullptr;
    LFJSONMap& values = object->raw();
    auto it = values.find(name);
    return it == values.end() ? nullptr : &it->second;
}

std::string stringField(const LFJSONObject::Ptr& object, const char* name) {
    const LFJSONValue* value = objectField(object, name);
    return value && value->isString() ? value->asString() : std::string();
}

void appendStringArray(
        JsonWriter& writer,
        const std::vector<std::string>& values) {
    writer.beginArray();
    for (const std::string& value : values) {
        writer.string(value);
    }
    writer.endArray();
}

void appendSecret(
        JsonWriter& writer,
        const char* name,
        const std::string& value,
        bool clear) {
    if (clear) {
        writer.key(name).nullValue();
    } else if (!value.empty()) {
        writer.key(name).string(value);
    }
}

std::string modelConfigBody(const ModelConfigDraft& draft) {
    JsonWriter writer;
    writer.beginObject()
            .key("name").string(draft.name)
            .key("baseUrl").string(draft.baseUrl)
            .key("model").string(draft.model)
            .key("contextWindow").number(
                    static_cast<double>(draft.contextWindow))
            .key("maxOutputTokens").number(
                    static_cast<double>(draft.maxOutputTokens));
    if (draft.temperature) {
        writer.key("temperature").number(*draft.temperature);
    } else {
        writer.key("temperature").nullValue();
    }
    writer.key("supportedReasoningEfforts");
    appendStringArray(writer, draft.supportedReasoningEfforts);
    appendSecret(writer, "apiKey", draft.apiKey, draft.clearApiKey);
    appendSecret(
            writer,
            "extraHeaders",
            draft.extraHeaders,
            draft.clearExtraHeaders);
    writer.key("webSearchProvider").string(draft.webSearchProvider);
    appendSecret(
            writer,
            "webSearchApiKey",
            draft.webSearchApiKey,
            draft.clearWebSearchApiKey);
    writer.key("webFetchProvider").string(draft.webFetchProvider);
    appendSecret(
            writer,
            "webFetchApiKey",
            draft.webFetchApiKey,
            draft.clearWebFetchApiKey);
    writer.key("webTimeoutMs").number(
                    static_cast<double>(draft.webTimeoutMs))
            .key("webMaxResponseBytes").number(
                    static_cast<double>(draft.webMaxResponseBytes))
            .endObject();
    return writer.take();
}

std::string promptProfileBody(const PromptProfileDraft& draft) {
    JsonWriter writer;
    writer.beginObject().key("name").string(draft.name);
    if (!draft.description.empty()) {
        writer.key("description").string(draft.description);
    }
    writer.key("systemPrompt").string(draft.systemPrompt)
            .key("compactionSystemPrompt")
            .string(draft.compactionSystemPrompt)
            .key("compactionHeadings");
    appendStringArray(writer, draft.compactionHeadings);
    writer.endObject();
    return writer.take();
}

void setErrorFromBody(ApiResponse& response) {
    try {
        LFJSONObject::Ptr root = LFJSONParser::parse(response.message);
        const LFJSONValue* text = objectField(root, "message");
        if (text && text->isString()) {
            response.message = text->asString();
            return;
        }
    } catch (...) {
    }
    if (response.message.empty()) {
        response.message = "HTTP " + std::to_string(response.status);
    }
}

} // namespace

KodaServerApi::KodaServerApi(std::shared_ptr<NetworkClient> network)
    : m_network(std::move(network)) {
}

void KodaServerApi::setEndpoint(std::string baseUrl) {
    m_baseUrl = std::move(baseUrl);
    if (m_network) m_network->setBaseUrl(m_baseUrl);
}

void KodaServerApi::checkConnection(ApiCallback callback) {
    request(HttpMethod::Get, "/api/agents", {}, true, std::move(callback));
}

void KodaServerApi::getWorkspaces(ApiCallback callback) {
    request(HttpMethod::Get, "/api/workspaces", {}, true, std::move(callback));
}

void KodaServerApi::addWorkspace(
        const std::string& directory,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject()
            .key("directory").string(directory)
            .endObject();
    request(HttpMethod::Post, "/api/workspaces", body.str(), true, std::move(callback));
}

void KodaServerApi::getSessions(ApiCallback callback) {
    request(HttpMethod::Get, "/api/sessions", {}, true, std::move(callback));
}

void KodaServerApi::createSession(
        const std::string& directory,
        const std::string& title,
        const std::string& modelConfigID,
        const std::string& promptProfileID,
        const std::string& reasoningEffort,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject()
            .key("directory").string(directory)
            .key("title").string(title);
    if (!modelConfigID.empty()) {
        body.key("modelConfigID").string(modelConfigID);
    }
    if (!promptProfileID.empty()) {
        body.key("promptProfileID").string(promptProfileID);
    }
    if (!reasoningEffort.empty()) {
        body.key("reasoningEffort").string(reasoningEffort);
    }
    body.endObject();
    request(HttpMethod::Post, "/api/sessions", body.str(), true, std::move(callback));
}

void KodaServerApi::getModelConfigs(ApiCallback callback) {
    request(HttpMethod::Get, "/api/model-configs", {}, true, std::move(callback));
}

void KodaServerApi::getModelConfig(
        const std::string& configID,
        ApiCallback callback) {
    request(
            HttpMethod::Get,
            "/api/model-configs/" + encodePathComponent(configID),
            {},
            true,
            std::move(callback));
}

void KodaServerApi::createModelConfig(
        const ModelConfigDraft& draft,
        ApiCallback callback) {
    request(
            HttpMethod::Post,
            "/api/model-configs",
            modelConfigBody(draft),
            true,
            std::move(callback));
}

void KodaServerApi::updateModelConfig(
        const std::string& configID,
        const ModelConfigDraft& draft,
        ApiCallback callback) {
    request(
            HttpMethod::Put,
            "/api/model-configs/" + encodePathComponent(configID),
            modelConfigBody(draft),
            true,
            std::move(callback));
}

void KodaServerApi::deleteModelConfig(
        const std::string& configID,
        ApiCallback callback) {
    request(
            HttpMethod::Delete,
            "/api/model-configs/" + encodePathComponent(configID),
            {},
            true,
            std::move(callback));
}

void KodaServerApi::testModelConfig(
        const std::string& configID,
        ApiCallback callback) {
    request(
            HttpMethod::Post,
            "/api/model-configs/" +
                    encodePathComponent(configID) +
                    "/tests",
            {},
            true,
            std::move(callback),
            20000);
}

void KodaServerApi::testModelConfigDraft(
        const ModelConfigDraft& draft,
        ApiCallback callback) {
    request(
            HttpMethod::Post,
            "/api/model-config-tests",
            modelConfigBody(draft),
            true,
            std::move(callback),
            20000);
}

void KodaServerApi::getImagePlatforms(ApiCallback callback) {
    request(HttpMethod::Get, "/api/images/platforms", {}, true, std::move(callback));
}

void KodaServerApi::prepareImage(
        const std::string& path,
        const std::string& platform,
        const std::string& modelConfigID,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject().key("path").string(path);
    if (!platform.empty()) {
        body.key("platform").string(platform);
    }
    if (!modelConfigID.empty()) {
        body.key("modelConfigID").string(modelConfigID);
    }
    body.endObject();
    request(
            HttpMethod::Post,
            "/api/images",
            body.str(),
            true,
            std::move(callback),
            150000);
}

void KodaServerApi::getPromptProfiles(ApiCallback callback) {
    request(HttpMethod::Get, "/api/prompt-profiles", {}, true, std::move(callback));
}

void KodaServerApi::getPromptProfile(
        const std::string& profileID,
        ApiCallback callback) {
    request(
            HttpMethod::Get,
            "/api/prompt-profiles/" + encodePathComponent(profileID),
            {},
            true,
            std::move(callback));
}

void KodaServerApi::createPromptProfile(
        const PromptProfileDraft& draft,
        ApiCallback callback) {
    request(
            HttpMethod::Post,
            "/api/prompt-profiles",
            promptProfileBody(draft),
            true,
            std::move(callback));
}

void KodaServerApi::updatePromptProfile(
        const std::string& profileID,
        const PromptProfileDraft& draft,
        ApiCallback callback) {
    request(
            HttpMethod::Put,
            "/api/prompt-profiles/" + encodePathComponent(profileID),
            promptProfileBody(draft),
            true,
            std::move(callback));
}

void KodaServerApi::deletePromptProfile(
        const std::string& profileID,
        ApiCallback callback) {
    request(
            HttpMethod::Delete,
            "/api/prompt-profiles/" + encodePathComponent(profileID),
            {},
            true,
            std::move(callback));
}

void KodaServerApi::getMessages(
        const std::string& sessionID,
        ApiCallback callback) {
    request(
            HttpMethod::Get,
            encodedSessionPath(sessionID) + "/messages",
            {},
            true,
            std::move(callback));
}

void KodaServerApi::getTask(
        const std::string& sessionID,
        ApiCallback callback) {
    request(
            HttpMethod::Get,
            encodedSessionPath(sessionID) + "/task",
            {},
            true,
            std::move(callback));
}

void KodaServerApi::getPermissions(
        const std::string& sessionID,
        ApiCallback callback) {
    request(
            HttpMethod::Get,
            encodedSessionPath(sessionID) + "/permissions",
            {},
            true,
            std::move(callback));
}

void KodaServerApi::getQuestions(
        const std::string& sessionID,
        ApiCallback callback) {
    request(
            HttpMethod::Get,
            encodedSessionPath(sessionID) + "/questions",
            {},
            true,
            std::move(callback));
}

void KodaServerApi::sendPrompt(
        const std::string& sessionID,
        const std::string& text,
        const std::vector<std::string>& contentJson,
        const std::string& delivery,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject()
            .key("text").string(text)
            .key("content").beginArray();
    for (const std::string& content : contentJson) {
        if (!content.empty()) {
            body.raw(content);
        }
    }
    body.endArray().key("delivery").string(delivery).endObject();
    request(
            HttpMethod::Post,
            encodedSessionPath(sessionID) + "/prompts",
            body.str(),
            true,
            std::move(callback));
}

void KodaServerApi::interrupt(
        const std::string& sessionID,
        ApiCallback callback) {
    request(
            HttpMethod::Delete,
            encodedSessionPath(sessionID) + "/run",
            {},
            true,
            std::move(callback));
}

void KodaServerApi::replyPermission(
        const std::string& sessionID,
        const std::string& requestID,
        const std::string& reply,
        const std::string& feedback,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject()
            .key("reply").string(reply);
    if (!feedback.empty()) {
        body.key("feedback").string(feedback);
    }
    body.endObject();
    request(
            HttpMethod::Patch,
            encodedSessionPath(sessionID) +
                    "/permissions/" +
                    encodePathComponent(requestID),
            body.str(),
            true,
            std::move(callback));
}

void KodaServerApi::replyQuestion(
        const std::string& sessionID,
        const std::string& requestID,
        const std::vector<QuestionAnswer>& answers,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject().key("answers").beginArray();
    for (const QuestionAnswer& answer : answers) {
        body.beginObject()
                .key("questionID").string(answer.questionID)
                .key("selected").beginArray();
        for (const std::string& selected : answer.selected) {
            body.string(selected);
        }
        body.endArray();
        if (!answer.custom.empty()) {
            body.key("custom").string(answer.custom);
        }
        body.endObject();
    }
    body.endArray().endObject();
    request(
            HttpMethod::Patch,
            encodedSessionPath(sessionID) +
                    "/questions/" +
                    encodePathComponent(requestID),
            body.str(),
            true,
            std::move(callback));
}

void KodaServerApi::updateSessionConfiguration(
        const std::string& sessionID,
        const std::string& modelConfigID,
        const std::string& promptProfileID,
        const std::string& reasoningEffort,
        bool clearReasoningEffort,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject();
    if (!modelConfigID.empty()) {
        body.key("modelConfigID").string(modelConfigID);
    }
    if (!promptProfileID.empty()) {
        body.key("promptProfileID").string(promptProfileID);
    }
    if (clearReasoningEffort) {
        body.key("reasoningEffort").nullValue();
    } else if (!reasoningEffort.empty()) {
        body.key("reasoningEffort").string(reasoningEffort);
    }
    body.endObject();
    request(
            HttpMethod::Patch,
            encodedSessionPath(sessionID) + "/configuration",
            body.str(),
            true,
            std::move(callback));
}

void KodaServerApi::renameSession(
        const std::string& sessionID,
        const std::string& title,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject().key("title").string(title).endObject();
    request(
            HttpMethod::Patch,
            encodedSessionPath(sessionID),
            body.str(),
            true,
            std::move(callback));
}

void KodaServerApi::pinSession(
        const std::string& sessionID,
        bool pinned,
        ApiCallback callback) {
    JsonWriter body;
    body.beginObject().key("pinned").boolean(pinned).endObject();
    request(
            HttpMethod::Patch,
            encodedSessionPath(sessionID),
            body.str(),
            true,
            std::move(callback));
}

void KodaServerApi::deleteSession(
        const std::string& sessionID,
        ApiCallback callback) {
    request(
            HttpMethod::Delete,
            encodedSessionPath(sessionID),
            {},
            true,
            std::move(callback));
}

std::shared_ptr<NetworkTask> KodaServerApi::subscribeSessionEvents(
        const std::string& sessionID,
        long long afterSeq,
        SessionEventHandlers handlers) {
    if (!m_network) {
        if (handlers.onError) handlers.onError("网络客户端未初始化");
        return nullptr;
    }

    NetworkRequest request;
    request.method = HttpMethod::Get;
    request.path = encodedSessionPath(sessionID) +
            "/events?after=" +
            std::to_string(std::max<long long>(0, afterSeq));
    request.timeoutMs = 60000;
    request.headers.emplace_back("accept", "text/event-stream");

    auto sharedHandlers = std::make_shared<SessionEventHandlers>(
            std::move(handlers));
    auto parser = std::make_shared<SseParser>(
            [sharedHandlers](SseEvent frame) {
                if (!sharedHandlers->onEvent) return;
                try {
                    LFJSONObject::Ptr object = LFJSONParser::parse(frame.data);
                    AgentEvent event;
                    event.object = object;
                    event.type = stringField(object, "type");
                    if (event.type.empty()) event.type = frame.event;
                    const LFJSONValue* seq = objectField(object, "seq");
                    if (seq && seq->isNumber()) {
                        event.seq = static_cast<long long>(
                                std::llround(seq->asDouble()));
                    }
                    const LFJSONValue* timestamp = objectField(object, "timestamp");
                    if (timestamp && timestamp->isNumber()) {
                        event.timestamp = static_cast<long long>(
                                std::llround(timestamp->asDouble()));
                    }
                    sharedHandlers->onEvent(std::move(event));
                } catch (...) {
                }
            });

    auto connected = std::make_shared<bool>(false);
    auto errorBody = std::make_shared<std::string>();
    return m_network->openStream(
            std::move(request),
            [sharedHandlers, connected](const NetworkStreamStart& start) {
                if (!start.error.empty()) {
                    if (sharedHandlers->onError) {
                        sharedHandlers->onError(start.error);
                    }
                    return false;
                }
                if (start.status >= 200 && start.status < 300 &&
                    containsEventStream(start.headers)) {
                    *connected = true;
                    if (sharedHandlers->onConnected) {
                        sharedHandlers->onConnected();
                    }
                    return true;
                }
                *connected = false;
                return true;
            },
            [parser, connected, errorBody](std::string_view bytes) mutable {
                if (*connected) {
                    parser->feed(bytes);
                    return true;
                }
                if (errorBody->size() < 1024 * 1024) {
                    errorBody->append(bytes.data(), bytes.size());
                }
                return true;
            },
            [parser,
             connected,
             errorBody,
             sharedHandlers](
                    const NetworkStreamComplete& completion) {
                if (*connected) {
                    parser->finish();
                    if (!completion.ok && !completion.cancelled) {
                        if (sharedHandlers->onError) {
                            sharedHandlers->onError(
                                    completion.error.empty()
                                            ? "事件流连接已断开"
                                            : completion.error);
                        }
                    } else if (!completion.cancelled &&
                               sharedHandlers->onClosed) {
                        sharedHandlers->onClosed();
                    }
                    return;
                }

                if (completion.cancelled) return;
                ApiResponse response;
                response.message = *errorBody;
                response.status = completion.ok ? 200 : 0;
                setErrorFromBody(response);
                if (sharedHandlers->onError) {
                    sharedHandlers->onError(response.message);
                }
            });
}

void KodaServerApi::request(
        HttpMethod method,
        const std::string& path,
        const std::string& body,
        bool expectsJsonResponse,
        ApiCallback callback,
        int timeoutMs) {
    if (!m_network) {
        ApiResponse response;
        response.message = "网络客户端未初始化";
        if (callback) callback(std::move(response));
        return;
    }

    NetworkRequest request;
    request.method = method;
    request.path = path;
    request.body = body;
    request.timeoutMs = timeoutMs;
    if (expectsJsonResponse) {
        request.headers.emplace_back("accept", "application/json");
    }
    if (!body.empty()) {
        request.headers.emplace_back("content-type", "application/json");
    }

    m_network->send(
            std::move(request),
            [callback = std::move(callback)](NetworkResponse network) mutable {
                ApiResponse response;
                response.status = network.status;
                if (!network.error.empty()) {
                    response.message = network.error;
                    if (callback) callback(std::move(response));
                    return;
                }

                if (network.body.empty()) {
                    if (network.status >= 200 && network.status < 300) {
                        response.ok = true;
                    } else {
                        response.message = "HTTP " + std::to_string(network.status);
                    }
                    if (callback) callback(std::move(response));
                    return;
                }

                try {
                    LFJSONObject::Ptr root = LFJSONParser::parse(network.body);
                    const LFJSONValue* code = objectField(root, "code");
                    if (!code || !code->isNumber()) {
                        response.message = "响应缺少 code 字段";
                    } else if (static_cast<int>(std::llround(code->asDouble())) == 0 &&
                               network.status >= 200 &&
                               network.status < 300) {
                        response.ok = true;
                        const LFJSONValue* data = objectField(root, "data");
                        if (data) response.data = *data;
                    } else {
                        response.message = stringField(root, "message");
                        if (response.message.empty()) {
                            response.message = "HTTP " +
                                    std::to_string(network.status);
                        }
                    }
                } catch (...) {
                    response.message = network.body;
                    if (network.status >= 400) {
                        setErrorFromBody(response);
                    } else {
                        response.message = "服务端返回了无法解析的响应";
                    }
                }
                if (callback) callback(std::move(response));
            });
}

std::string KodaServerApi::encodedSessionPath(
        const std::string& sessionID) const {
    return "/api/sessions/" + encodePathComponent(sessionID);
}

} // namespace agent_client
