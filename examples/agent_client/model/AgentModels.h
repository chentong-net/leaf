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

struct RuntimeInfo {
    std::string workspaceDirectory;
    std::string dataDir;
};

struct HealthInfo {
    bool ok = false;
    std::string version;
    std::string model;
    long long contextWindow = 0;
    long long maxOutputTokens = 0;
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

struct ModelConfigs {
    std::vector<std::string> availableReasoningEfforts;
    std::vector<ModelConfigSummary> configs;
};

struct PromptProfileSummary {
    std::string id;
    std::string name;
    std::string description;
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
RuntimeInfo parseRuntimeInfo(const LFJSONValue& value);
HealthInfo parseHealthInfo(const LFJSONValue& value);
ModelConfigs parseModelConfigs(const LFJSONValue& value);
std::vector<PromptProfileSummary> parsePromptProfiles(const LFJSONValue& value);
std::vector<PermissionRequest> parsePermissions(const LFJSONValue& value);
std::vector<QuestionRequest> parseQuestions(const LFJSONValue& value);
std::optional<TaskState> parseTask(const LFJSONValue& value);

} // namespace agent_client

#endif // AGENT_CLIENT_MODELS_H
