#ifndef AGENT_CLIENT_MODELS_H
#define AGENT_CLIENT_MODELS_H

#include "LFJSONParser.h"

#include <optional>
#include <string>
#include <vector>

namespace agent_client {

struct Usage {
    long long input = 0;
    long long output = 0;
    long long reasoning = 0;
    long long cacheRead = 0;
    long long cacheWrite = 0;

    long long total() const {
        return input + output + cacheRead + cacheWrite;
    }
};

struct Workspace {
    std::string id;
    std::string name;
    std::string directory;
    long long createdAt = 0;
    long long updatedAt = 0;
    std::optional<long long> pinnedAt;
};

struct Todo {
    std::string content;
    std::string status;
};

struct Session {
    std::string id;
    std::string title;
    std::string directory;
    std::string agent;
    std::optional<std::string> modelConfigID;
    std::optional<std::string> promptProfileID;
    std::optional<std::string> reasoningEffort;
    std::string model;
    long long createdAt = 0;
    long long updatedAt = 0;
    std::optional<long long> pinnedAt;
    Usage usage;
    std::vector<Todo> todos;
};

struct Content {
    std::string type;
    std::string text;
    std::string mime;
    std::string name;
    std::string rawJson;
};

struct ToolState {
    std::string status = "pending";
    std::string error;
    std::string outputJson;
    std::vector<Content> content;
    std::vector<std::string> outputPaths;
    std::vector<std::string> changedPaths;
};

struct Part {
    std::string type;
    std::string text;
    std::string mime;
    std::string name;
    std::string callID;
    std::string nameID;
    std::string inputJson;
    ToolState toolState;
};

struct Message {
    std::string id;
    std::string role;
    long long createdAt = 0;
    std::optional<long long> completedAt;
    std::string model;
    std::string finish;
    std::string error;
    Usage usage;
    bool hasUsage = false;
    std::vector<Content> content;
    std::vector<Part> parts;
};

struct ModelConfigSummary {
    std::string id;
    long long revision = 0;
    std::string name;
    std::string model;
    long long contextWindow = 0;
    long long maxOutputTokens = 0;
    std::vector<std::string> supportedReasoningEfforts;
    bool hasApiKey = false;
};

struct ModelConfigDetail {
    std::string id;
    long long revision = 0;
    std::string name;
    std::string model;
    long long contextWindow = 128000;
    long long maxOutputTokens = 8192;
    std::vector<std::string> supportedReasoningEfforts;
    bool hasApiKey = false;
    bool hasExtraHeaders = false;
    long long createdAt = 0;
    long long updatedAt = 0;
    std::string baseUrl;
    std::optional<double> temperature;
    std::string webSearchProvider;
    bool hasWebSearchApiKey = false;
    std::string webFetchProvider;
    bool hasWebFetchApiKey = false;
    long long webTimeoutMs = 30000;
    long long webMaxResponseBytes = 8 * 1024 * 1024;
};

struct ModelConfigDraft {
    std::string name;
    std::string baseUrl;
    std::string model;
    long long contextWindow = 128000;
    long long maxOutputTokens = 8192;
    std::optional<double> temperature;
    std::vector<std::string> supportedReasoningEfforts;
    std::string apiKey;
    bool clearApiKey = false;
    std::string extraHeaders;
    bool clearExtraHeaders = false;
    std::string webSearchProvider;
    std::string webSearchApiKey;
    bool clearWebSearchApiKey = false;
    std::string webFetchProvider;
    std::string webFetchApiKey;
    bool clearWebFetchApiKey = false;
    long long webTimeoutMs = 30000;
    long long webMaxResponseBytes = 8 * 1024 * 1024;
};

struct ModelConfigs {
    std::vector<std::string> availableReasoningEfforts;
    std::vector<ModelConfigSummary> configs;
};

struct ModelConnectionTestResult {
    bool ok = false;
    long long latencyMs = 0;
    std::string model;
    std::string message;
};

struct ImagePlatformInfo {
    std::string platform;
    std::string displayName;
};

struct ImagePlatforms {
    std::string defaultPlatform;
    std::vector<ImagePlatformInfo> platforms;
};

struct PromptProfileSummary {
    std::string id;
    std::string name;
    std::string description;
};

struct PromptProfileDetail {
    std::string id;
    std::string name;
    std::string description;
    std::string systemPrompt;
    std::string compactionSystemPrompt;
    std::vector<std::string> compactionHeadings;
    long long createdAt = 0;
    long long updatedAt = 0;
};

struct PromptProfileDraft {
    std::string name;
    std::string description;
    std::string systemPrompt;
    std::string compactionSystemPrompt;
    std::vector<std::string> compactionHeadings;
};

struct PermissionRequest {
    std::string id;
    std::string sessionID;
    std::string callID;
    std::string action;
    std::vector<std::string> resources;
    std::vector<std::string> save;
    long long createdAt = 0;
};

struct QuestionOption {
    std::string label;
    std::string description;
};

struct Question {
    std::string id;
    std::string header;
    std::string question;
    std::vector<QuestionOption> options;
    bool multiple = false;
};

struct QuestionRequest {
    std::string id;
    std::string sessionID;
    std::string source;
    std::string title;
    std::vector<Question> questions;
    long long createdAt = 0;
};

struct QuestionAnswer {
    std::string questionID;
    std::vector<std::string> selected;
    std::string custom;
};

struct TaskContract {
    std::string goal;
    std::string kind;
    std::vector<std::string> acceptance;
    std::vector<std::string> constraints;
};

struct TaskBudget {
    long long softSteps = 0;
    long long hardSteps = 0;
    long long checkpointSteps = 0;
    long long totalSteps = 0;
    long long usedSteps = 0;
    bool exhausted = false;
};

struct TaskOutcome {
    std::string status;
    std::string summary;
    std::vector<std::string> remaining;
};

struct TaskState {
    TaskContract contract;
    std::string phase;
    std::vector<std::string> changedPaths;
    long long toolCalls = 0;
    TaskBudget budget;
    std::optional<TaskOutcome> outcome;
};

struct AgentEvent {
    std::string type;
    std::optional<long long> seq;
    long long timestamp = 0;
    LFJSONObject::Ptr object;
};

Usage parseUsage(const LFJSONValue& value, const Usage& fallback = {});
Workspace parseWorkspace(const LFJSONValue& value);
Session parseSession(const LFJSONValue& value);
std::vector<Session> parseSessions(const LFJSONValue& value);
std::vector<Workspace> parseWorkspaces(const LFJSONValue& value);
Message parseMessage(const LFJSONValue& value);
std::vector<Message> parseMessages(const LFJSONValue& value);
ModelConfigs parseModelConfigs(const LFJSONValue& value);
ModelConfigDetail parseModelConfigDetail(const LFJSONValue& value);
ModelConnectionTestResult parseModelConnectionTestResult(
        const LFJSONValue& value);
ImagePlatforms parseImagePlatforms(const LFJSONValue& value);
std::vector<PromptProfileSummary> parsePromptProfiles(const LFJSONValue& value);
PromptProfileDetail parsePromptProfileDetail(const LFJSONValue& value);
std::vector<PermissionRequest> parsePermissions(const LFJSONValue& value);
std::vector<QuestionRequest> parseQuestions(const LFJSONValue& value);
std::optional<TaskState> parseTask(const LFJSONValue& value);

} // namespace agent_client

#endif // AGENT_CLIENT_MODELS_H
