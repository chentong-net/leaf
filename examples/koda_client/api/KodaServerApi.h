#ifndef AGENT_CLIENT_KODA_SERVER_API_H
#define AGENT_CLIENT_KODA_SERVER_API_H

#include "AgentModels.h"
#include "NetworkClient.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace agent_client {

struct ApiResponse {
    bool ok = false;
    int status = 0;
    std::string message;
    LFJSONValue data;
};

using ApiCallback = std::function<void(ApiResponse)>;

struct SessionEventHandlers {
    std::function<void()> onConnected;
    std::function<void(AgentEvent)> onEvent;
    std::function<void(std::string)> onError;
    std::function<void()> onClosed;
};

class KodaServerApi {
public:
    explicit KodaServerApi(std::shared_ptr<NetworkClient> network);

    void setEndpoint(std::string baseUrl);
    const std::string& baseUrl() const { return m_baseUrl; }

    void checkConnection(ApiCallback callback);
    void getWorkspaces(ApiCallback callback);
    void addWorkspace(const std::string& directory, ApiCallback callback);
    void getSessions(ApiCallback callback);
    void createSession(
            const std::string& directory,
            const std::string& title,
            const std::string& modelConfigID,
            const std::string& promptProfileID,
            const std::string& reasoningEffort,
            ApiCallback callback);
    void getModelConfigs(ApiCallback callback);
    void getModelConfig(
            const std::string& configID,
            ApiCallback callback);
    void createModelConfig(
            const ModelConfigDraft& draft,
            ApiCallback callback);
    void updateModelConfig(
            const std::string& configID,
            const ModelConfigDraft& draft,
            ApiCallback callback);
    void deleteModelConfig(
            const std::string& configID,
            ApiCallback callback);
    void testModelConfig(
            const std::string& configID,
            ApiCallback callback);
    void testModelConfigDraft(
            const ModelConfigDraft& draft,
            ApiCallback callback);
    void getImagePlatforms(ApiCallback callback);
    void prepareImage(
            const std::string& path,
            const std::string& platform,
            const std::string& modelConfigID,
            ApiCallback callback);
    void getPromptProfiles(ApiCallback callback);
    void getPromptProfile(
            const std::string& profileID,
            ApiCallback callback);
    void createPromptProfile(
            const PromptProfileDraft& draft,
            ApiCallback callback);
    void updatePromptProfile(
            const std::string& profileID,
            const PromptProfileDraft& draft,
            ApiCallback callback);
    void deletePromptProfile(
            const std::string& profileID,
            ApiCallback callback);
    void getMessages(const std::string& sessionID, ApiCallback callback);
    void getTask(const std::string& sessionID, ApiCallback callback);
    void getPermissions(const std::string& sessionID, ApiCallback callback);
    void getQuestions(const std::string& sessionID, ApiCallback callback);
    void sendPrompt(
            const std::string& sessionID,
            const std::string& text,
            const std::vector<std::string>& contentJson,
            const std::string& delivery,
            ApiCallback callback);
    void interrupt(const std::string& sessionID, ApiCallback callback);
    void replyPermission(
            const std::string& sessionID,
            const std::string& requestID,
            const std::string& reply,
            const std::string& feedback,
            ApiCallback callback);
    void replyQuestion(
            const std::string& sessionID,
            const std::string& requestID,
            const std::vector<QuestionAnswer>& answers,
            ApiCallback callback);
    void updateSessionConfiguration(
            const std::string& sessionID,
            const std::string& modelConfigID,
            const std::string& promptProfileID,
            const std::string& reasoningEffort,
            bool clearReasoningEffort,
            ApiCallback callback);
    void renameSession(
            const std::string& sessionID,
            const std::string& title,
            ApiCallback callback);
    void pinSession(
            const std::string& sessionID,
            bool pinned,
            ApiCallback callback);
    void deleteSession(
            const std::string& sessionID,
            ApiCallback callback);

    std::shared_ptr<NetworkTask> subscribeSessionEvents(
            const std::string& sessionID,
            long long afterSeq,
            SessionEventHandlers handlers);

private:
    void request(
            HttpMethod method,
            const std::string& path,
            const std::string& body,
            bool expectsJsonResponse,
            ApiCallback callback,
            int timeoutMs = 20000);
    std::string encodedSessionPath(const std::string& sessionID) const;

    std::shared_ptr<NetworkClient> m_network;
    std::string m_baseUrl;
};

} // namespace agent_client

#endif // AGENT_CLIENT_KODA_SERVER_API_H
