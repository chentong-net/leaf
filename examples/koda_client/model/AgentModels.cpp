#include "AgentModels.h"

#include "JsonUtils.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace agent_client {

namespace {

const LFJSONValue* field(const LFJSONObject::Ptr& object, const char* name) {
    if (!object) return nullptr;
    LFJSONMap& values = object->raw();
    auto it = values.find(name);
    return it == values.end() ? nullptr : &it->second;
}

std::string stringValue(const LFJSONObject::Ptr& object,
                        const char* name,
                        const std::string& fallback = {}) {
    const LFJSONValue* value = field(object, name);
    return value && value->isString() ? value->asString() : fallback;
}

long long numberValue(const LFJSONObject::Ptr& object,
                      const char* name,
                      long long fallback = 0) {
    const LFJSONValue* value = field(object, name);
    return value && value->isNumber()
            ? static_cast<long long>(std::llround(value->asDouble()))
            : fallback;
}

bool boolValue(const LFJSONObject::Ptr& object,
               const char* name,
               bool fallback = false) {
    const LFJSONValue* value = field(object, name);
    return value && value->isBool() ? value->asBool() : fallback;
}

std::optional<std::string> optionalString(
        const LFJSONObject::Ptr& object,
        const char* name) {
    const LFJSONValue* value = field(object, name);
    if (!value || !value->isString()) return std::nullopt;
    return value->asString();
}

std::optional<long long> optionalNumber(
        const LFJSONObject::Ptr& object,
        const char* name) {
    const LFJSONValue* value = field(object, name);
    if (!value || !value->isNumber()) return std::nullopt;
    return static_cast<long long>(std::llround(value->asDouble()));
}

std::optional<double> optionalDouble(
        const LFJSONObject::Ptr& object,
        const char* name) {
    const LFJSONValue* value = field(object, name);
    if (!value || !value->isNumber()) return std::nullopt;
    return value->asDouble();
}

std::vector<std::string> stringArray(
        const LFJSONValue* value) {
    std::vector<std::string> result;
    if (!value || !value->isArray()) return result;
    for (const LFJSONValue& item : value->asArray()) {
        if (item.isString()) result.push_back(item.asString());
    }
    return result;
}

std::vector<std::string> stringArray(
        const LFJSONObject::Ptr& object,
        const char* name) {
    return stringArray(field(object, name));
}

std::vector<Todo> parseTodos(const LFJSONValue* value) {
    std::vector<Todo> todos;
    if (!value || !value->isArray()) return todos;
    for (const LFJSONValue& item : value->asArray()) {
        if (!item.isObject()) continue;
        LFJSONObject::Ptr object = item.asObject();
        Todo todo;
        todo.content = stringValue(object, "content");
        todo.status = stringValue(object, "status");
        todos.push_back(std::move(todo));
    }
    return todos;
}

Content parseContent(const LFJSONValue& value) {
    Content content;
    if (!value.isObject()) {
        content.rawJson = compactJson(value, 8000);
        content.text = content.rawJson;
        return content;
    }

    LFJSONObject::Ptr object = value.asObject();
    content.type = stringValue(object, "type");
    content.text = stringValue(object, "text");
    content.mime = stringValue(object, "mime");
    content.name = stringValue(object, "name");
    const bool imageContent = content.type == "image_url" || content.type == "file";
    content.rawJson = compactJson(value, imageContent ? 0 : 8000);
    return content;
}

std::vector<Content> parseContents(const LFJSONValue* value) {
    std::vector<Content> contents;
    if (!value || !value->isArray()) return contents;
    for (const LFJSONValue& item : value->asArray()) {
        contents.push_back(parseContent(item));
    }
    return contents;
}

ToolState parseToolState(const LFJSONValue* value) {
    ToolState state;
    if (!value || !value->isObject()) return state;
    LFJSONObject::Ptr object = value->asObject();
    state.status = stringValue(object, "status", "pending");
    state.error = stringValue(object, "error");
    const LFJSONValue* output = field(object, "output");
    if (output) state.outputJson = compactJson(*output, 12000);
    state.content = parseContents(field(object, "content"));
    state.outputPaths = stringArray(object, "outputPaths");

    const LFJSONValue* metadata = field(object, "metadata");
    if (metadata && metadata->isObject()) {
        state.changedPaths = stringArray(
                metadata->asObject(),
                "changedPaths");
    }
    return state;
}

Part parsePart(const LFJSONValue& value) {
    Part part;
    if (!value.isObject()) return part;
    LFJSONObject::Ptr object = value.asObject();
    part.type = stringValue(object, "type");
    part.text = stringValue(object, "text");
    part.mime = stringValue(object, "mime");
    part.name = stringValue(object, "name");
    part.callID = stringValue(object, "callID");
    part.nameID = stringValue(object, "name");

    const LFJSONValue* input = field(object, "input");
    if (input) part.inputJson = compactJson(*input, 4000);

    part.toolState = parseToolState(field(object, "state"));
    return part;
}

Question parseQuestion(const LFJSONValue& value) {
    Question question;
    if (!value.isObject()) return question;
    LFJSONObject::Ptr object = value.asObject();
    question.id = stringValue(object, "id");
    question.header = stringValue(object, "header");
    question.question = stringValue(object, "question");
    question.multiple = boolValue(object, "multiple");

    const LFJSONValue* options = field(object, "options");
    if (options && options->isArray()) {
        for (const LFJSONValue& item : options->asArray()) {
            if (!item.isObject()) continue;
            LFJSONObject::Ptr optionObject = item.asObject();
            QuestionOption option;
            option.label = stringValue(optionObject, "label");
            option.description = stringValue(optionObject, "description");
            question.options.push_back(std::move(option));
        }
    }
    return question;
}

TaskContract parseTaskContract(const LFJSONValue* value) {
    TaskContract contract;
    if (!value || !value->isObject()) return contract;
    LFJSONObject::Ptr object = value->asObject();
    contract.goal = stringValue(object, "goal");
    contract.kind = stringValue(object, "kind");
    contract.acceptance = stringArray(object, "acceptance");
    contract.constraints = stringArray(object, "constraints");
    return contract;
}

} // namespace

Usage parseUsage(const LFJSONValue& value, const Usage& fallback) {
    if (!value.isObject()) return fallback;
    LFJSONObject::Ptr object = value.asObject();
    Usage usage;
    usage.input = numberValue(object, "input");
    usage.output = numberValue(object, "output");
    usage.reasoning = numberValue(object, "reasoning");
    usage.cacheRead = numberValue(object, "cacheRead");
    usage.cacheWrite = numberValue(object, "cacheWrite");
    return usage;
}

Workspace parseWorkspace(const LFJSONValue& value) {
    Workspace workspace;
    if (!value.isObject()) return workspace;
    LFJSONObject::Ptr object = value.asObject();
    workspace.id = stringValue(object, "id");
    workspace.name = stringValue(object, "name");
    workspace.directory = stringValue(object, "directory");
    workspace.createdAt = numberValue(object, "createdAt");
    workspace.updatedAt = numberValue(object, "updatedAt");
    workspace.pinnedAt = optionalNumber(object, "pinnedAt");
    return workspace;
}

Session parseSession(const LFJSONValue& value) {
    Session session;
    if (!value.isObject()) return session;
    LFJSONObject::Ptr object = value.asObject();
    session.id = stringValue(object, "id");
    session.title = stringValue(object, "title");
    session.directory = stringValue(object, "directory");
    session.agent = stringValue(object, "agent");
    session.modelConfigID = optionalString(object, "modelConfigID");
    session.promptProfileID = optionalString(object, "promptProfileID");
    session.reasoningEffort = optionalString(object, "reasoningEffort");
    session.model = stringValue(object, "model");
    session.createdAt = numberValue(object, "createdAt");
    session.updatedAt = numberValue(object, "updatedAt");
    session.pinnedAt = optionalNumber(object, "pinnedAt");
    const LFJSONValue* usage = field(object, "usage");
    if (usage) session.usage = parseUsage(*usage);
    session.todos = parseTodos(field(object, "todos"));
    return session;
}

std::vector<Session> parseSessions(const LFJSONValue& value) {
    std::vector<Session> sessions;
    if (!value.isArray()) return sessions;
    for (const LFJSONValue& item : value.asArray()) {
        Session session = parseSession(item);
        if (!session.id.empty()) sessions.push_back(std::move(session));
    }
    return sessions;
}

std::vector<Workspace> parseWorkspaces(const LFJSONValue& value) {
    std::vector<Workspace> workspaces;
    if (!value.isArray()) return workspaces;
    for (const LFJSONValue& item : value.asArray()) {
        Workspace workspace = parseWorkspace(item);
        if (!workspace.id.empty()) workspaces.push_back(std::move(workspace));
    }
    return workspaces;
}

Message parseMessage(const LFJSONValue& value) {
    Message message;
    if (!value.isObject()) return message;
    LFJSONObject::Ptr object = value.asObject();
    message.id = stringValue(object, "id");
    message.role = stringValue(object, "role");
    message.createdAt = numberValue(object, "createdAt");
    message.completedAt = optionalNumber(object, "completedAt");
    message.model = stringValue(object, "model");
    message.finish = stringValue(object, "finish");
    message.error = stringValue(object, "error");
    const LFJSONValue* usage = field(object, "usage");
    if (usage && usage->isObject()) {
        message.usage = parseUsage(*usage);
        message.hasUsage = true;
    }
    message.content = parseContents(field(object, "content"));

    const LFJSONValue* parts = field(object, "parts");
    if (parts && parts->isArray()) {
        for (const LFJSONValue& item : parts->asArray()) {
            message.parts.push_back(parsePart(item));
        }
    }
    return message;
}

std::vector<Message> parseMessages(const LFJSONValue& value) {
    std::vector<Message> messages;
    if (!value.isArray()) return messages;
    for (const LFJSONValue& item : value.asArray()) {
        Message message = parseMessage(item);
        if (!message.id.empty()) messages.push_back(std::move(message));
    }
    return messages;
}

ModelConfigs parseModelConfigs(const LFJSONValue& value) {
    ModelConfigs result;
    if (!value.isObject()) return result;
    LFJSONObject::Ptr object = value.asObject();
    result.availableReasoningEfforts =
            stringArray(object, "availableReasoningEfforts");

    const LFJSONValue* configs = field(object, "configs");
    if (!configs || !configs->isArray()) return result;
    for (const LFJSONValue& item : configs->asArray()) {
        if (!item.isObject()) continue;
        LFJSONObject::Ptr configObject = item.asObject();
        ModelConfigSummary config;
        config.id = stringValue(configObject, "id");
        config.revision = numberValue(configObject, "revision");
        config.name = stringValue(configObject, "name");
        config.model = stringValue(configObject, "model");
        config.contextWindow = numberValue(configObject, "contextWindow");
        config.maxOutputTokens = numberValue(configObject, "maxOutputTokens");
        config.supportedReasoningEfforts =
                stringArray(configObject, "supportedReasoningEfforts");
        config.hasApiKey = boolValue(configObject, "hasApiKey");
        if (!config.id.empty()) result.configs.push_back(std::move(config));
    }
    return result;
}

ModelConfigDetail parseModelConfigDetail(const LFJSONValue& value) {
    ModelConfigDetail config;
    if (!value.isObject()) return config;
    LFJSONObject::Ptr object = value.asObject();
    config.id = stringValue(object, "id");
    config.revision = numberValue(object, "revision");
    config.name = stringValue(object, "name");
    config.model = stringValue(object, "model");
    config.contextWindow = numberValue(object, "contextWindow", 128000);
    config.maxOutputTokens = numberValue(object, "maxOutputTokens", 8192);
    config.supportedReasoningEfforts =
            stringArray(object, "supportedReasoningEfforts");
    config.hasApiKey = boolValue(object, "hasApiKey");
    config.hasExtraHeaders = boolValue(object, "hasExtraHeaders");
    config.createdAt = numberValue(object, "createdAt");
    config.updatedAt = numberValue(object, "updatedAt");
    config.baseUrl = stringValue(object, "baseUrl");
    config.temperature = optionalDouble(object, "temperature");
    config.webSearchProvider = stringValue(object, "webSearchProvider");
    config.hasWebSearchApiKey = boolValue(object, "hasWebSearchApiKey");
    config.webFetchProvider = stringValue(object, "webFetchProvider");
    config.hasWebFetchApiKey = boolValue(object, "hasWebFetchApiKey");
    config.webTimeoutMs = numberValue(object, "webTimeoutMs", 30000);
    config.webMaxResponseBytes = numberValue(
            object,
            "webMaxResponseBytes",
            8 * 1024 * 1024);
    return config;
}

ModelConnectionTestResult parseModelConnectionTestResult(
        const LFJSONValue& value) {
    ModelConnectionTestResult result;
    if (!value.isObject()) return result;
    LFJSONObject::Ptr object = value.asObject();
    result.ok = boolValue(object, "ok");
    result.latencyMs = numberValue(object, "latencyMs");
    result.model = stringValue(object, "model");
    result.message = stringValue(object, "message");
    return result;
}

ImagePlatforms parseImagePlatforms(const LFJSONValue& value) {
    ImagePlatforms result;
    if (!value.isObject()) return result;
    LFJSONObject::Ptr object = value.asObject();
    result.defaultPlatform = stringValue(object, "defaultPlatform");

    const LFJSONValue* platforms = field(object, "platforms");
    if (!platforms || !platforms->isArray()) return result;
    for (const LFJSONValue& item : platforms->asArray()) {
        if (!item.isObject()) continue;
        LFJSONObject::Ptr platformObject = item.asObject();
        ImagePlatformInfo info;
        info.platform = stringValue(platformObject, "platform");
        info.displayName = stringValue(platformObject, "displayName");
        if (!info.platform.empty()) {
            result.platforms.push_back(std::move(info));
        }
    }
    return result;
}

std::vector<PromptProfileSummary> parsePromptProfiles(const LFJSONValue& value) {
    std::vector<PromptProfileSummary> profiles;
    if (!value.isArray()) return profiles;
    for (const LFJSONValue& item : value.asArray()) {
        if (!item.isObject()) continue;
        LFJSONObject::Ptr object = item.asObject();
        PromptProfileSummary profile;
        profile.id = stringValue(object, "id");
        profile.name = stringValue(object, "name");
        profile.description = stringValue(object, "description");
        if (!profile.id.empty()) profiles.push_back(std::move(profile));
    }
    return profiles;
}

PromptProfileDetail parsePromptProfileDetail(const LFJSONValue& value) {
    PromptProfileDetail profile;
    if (!value.isObject()) return profile;
    LFJSONObject::Ptr object = value.asObject();
    profile.id = stringValue(object, "id");
    profile.name = stringValue(object, "name");
    profile.description = stringValue(object, "description");
    profile.systemPrompt = stringValue(object, "systemPrompt");
    profile.compactionSystemPrompt =
            stringValue(object, "compactionSystemPrompt");
    profile.compactionHeadings =
            stringArray(object, "compactionHeadings");
    profile.createdAt = numberValue(object, "createdAt");
    profile.updatedAt = numberValue(object, "updatedAt");
    return profile;
}

std::vector<PermissionRequest> parsePermissions(const LFJSONValue& value) {
    std::vector<PermissionRequest> permissions;
    if (!value.isArray()) return permissions;
    for (const LFJSONValue& item : value.asArray()) {
        if (!item.isObject()) continue;
        LFJSONObject::Ptr object = item.asObject();
        PermissionRequest request;
        request.id = stringValue(object, "requestID");
        if (request.id.empty()) request.id = stringValue(object, "id");
        request.sessionID = stringValue(object, "sessionID");
        request.callID = stringValue(object, "callID");
        request.action = stringValue(object, "action");
        request.resources = stringArray(object, "resources");
        request.save = stringArray(object, "save");
        request.createdAt = numberValue(object, "createdAt");
        if (request.createdAt == 0) {
            request.createdAt = numberValue(object, "timestamp");
        }
        if (!request.id.empty()) permissions.push_back(std::move(request));
    }
    return permissions;
}

std::vector<QuestionRequest> parseQuestions(const LFJSONValue& value) {
    std::vector<QuestionRequest> questions;
    if (!value.isArray()) return questions;
    for (const LFJSONValue& item : value.asArray()) {
        if (!item.isObject()) continue;
        LFJSONObject::Ptr object = item.asObject();
        QuestionRequest request;
        request.id = stringValue(object, "requestID");
        if (request.id.empty()) request.id = stringValue(object, "id");
        request.sessionID = stringValue(object, "sessionID");
        request.source = stringValue(object, "source");
        request.title = stringValue(object, "title");
        request.createdAt = numberValue(object, "createdAt");
        if (request.createdAt == 0) {
            request.createdAt = numberValue(object, "timestamp");
        }

        const LFJSONValue* prompts = field(object, "questions");
        if (prompts && prompts->isArray()) {
            for (const LFJSONValue& prompt : prompts->asArray()) {
                request.questions.push_back(parseQuestion(prompt));
            }
        }
        if (!request.id.empty()) questions.push_back(std::move(request));
    }
    return questions;
}

std::optional<TaskState> parseTask(const LFJSONValue& value) {
    if (!value.isObject()) return std::nullopt;
    LFJSONObject::Ptr root = value.asObject();
    const LFJSONValue* taskValue = field(root, "task");
    if (!taskValue || !taskValue->isObject()) return std::nullopt;

    LFJSONObject::Ptr object = taskValue->asObject();
    TaskState task;
    task.contract = parseTaskContract(field(object, "contract"));
    task.phase = stringValue(object, "phase");
    task.changedPaths = stringArray(object, "changedPaths");
    task.toolCalls = numberValue(object, "toolCalls");

    const LFJSONValue* budget = field(object, "budget");
    if (budget && budget->isObject()) {
        LFJSONObject::Ptr budgetObject = budget->asObject();
        task.budget.softSteps = numberValue(budgetObject, "softSteps");
        task.budget.hardSteps = numberValue(budgetObject, "hardSteps");
        task.budget.checkpointSteps = numberValue(
                budgetObject,
                "checkpointSteps");
        task.budget.totalSteps = numberValue(budgetObject, "totalSteps");
        task.budget.usedSteps = numberValue(budgetObject, "usedSteps");
        task.budget.exhausted = boolValue(budgetObject, "exhausted");
    }

    const LFJSONValue* outcome = field(object, "outcome");
    if (outcome && outcome->isObject()) {
        LFJSONObject::Ptr outcomeObject = outcome->asObject();
        TaskOutcome result;
        result.status = stringValue(outcomeObject, "status");
        result.summary = stringValue(outcomeObject, "summary");
        result.remaining = stringArray(outcomeObject, "remaining");
        task.outcome = std::move(result);
    }
    return task;
}

} // namespace agent_client
