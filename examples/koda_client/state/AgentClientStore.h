#ifndef AGENT_CLIENT_STORE_H
#define AGENT_CLIENT_STORE_H

#include "AgentModels.h"
#include "KodaServerApi.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace agent_client {

enum class Change : std::uint32_t {
    Connection = 1u << 0,
    Sidebar = 1u << 1,
    Conversation = 1u << 2,
    Composer = 1u << 3,
    Status = 1u << 4,
    Permissions = 1u << 5,
    Task = 1u << 6
};

using ChangeFlags = std::uint32_t;
using ChangeHandler = std::function<void(ChangeFlags)>;
using ActionResult = std::function<void(bool)>;
using ConfigurationListCallback =
        std::function<void(bool ok, const std::string& message)>;
using ModelConfigCallback = std::function<void(
        bool ok,
        const ModelConfigDetail& config,
        const std::string& message)>;
using ModelConnectionTestCallback = std::function<void(
        bool ok,
        const ModelConnectionTestResult& result,
        const std::string& message)>;
using PromptProfileCallback = std::function<void(
        bool ok,
        const PromptProfileDetail& profile,
        const std::string& message)>;

struct ConversationInvalidation {
    bool full = false;
    std::vector<std::string> messageIDs;
};

struct ComposerImage {
    std::string id;
    std::string sourcePath;
    std::string previewPath;

    enum class Phase {
        Preparing,
        Ready,
        Failed
    };

    Phase phase = Phase::Preparing;
    std::string contentJson;
    std::string error;
};

inline ChangeFlags operator|(Change lhs, Change rhs) {
    return static_cast<ChangeFlags>(lhs) | static_cast<ChangeFlags>(rhs);
}

inline ChangeFlags operator|(ChangeFlags lhs, Change rhs) {
    return lhs | static_cast<ChangeFlags>(rhs);
}

inline ChangeFlags operator|(Change lhs, ChangeFlags rhs) {
    return static_cast<ChangeFlags>(lhs) | rhs;
}

inline ChangeFlags& operator|=(ChangeFlags& lhs, Change rhs) {
    lhs |= static_cast<ChangeFlags>(rhs);
    return lhs;
}

class AgentClientStore final
        : public std::enable_shared_from_this<AgentClientStore> {
public:
    static std::shared_ptr<AgentClientStore> create(
            std::string baseUrl);

    ~AgentClientStore();

    void setChangeHandler(ChangeHandler handler);
    void connect();
    void reconnect(std::string baseUrl);
    void reportStartupError(std::string message);
    void retry() { connect(); }
    void clearError();

    const std::string& baseUrl() const { return m_baseUrl; }
    const std::vector<Workspace>& workspaces() const { return m_workspaces; }
    const std::vector<Session>& sessions() const { return m_sessions; }
    const std::vector<ModelConfigSummary>& modelConfigs() const {
        return m_modelConfigs.configs;
    }
    const std::vector<PromptProfileSummary>& promptProfiles() const {
        return m_promptProfiles;
    }
    const std::vector<ComposerImage>& composerImages() const {
        return m_composerImages;
    }
    const std::vector<ImagePlatformInfo>& imagePlatforms() const {
        return m_imagePlatforms.platforms;
    }
    const std::string& imagePlatformPreference() const {
        return m_imagePlatformPreference;
    }
    const ModelConfigSummary* selectedModelConfig() const;
    const Workspace* activeWorkspace() const;
    const Session* currentSession() const;
    const std::vector<Message>& messages() const { return m_messages; }
    const std::vector<PermissionRequest>& permissions() const {
        return m_permissions;
    }
    const std::vector<QuestionRequest>& questions() const {
        return m_questions;
    }
    const std::optional<TaskState>& task() const { return m_task; }
    const std::string& error() const { return m_error; }
    const std::string& compactionNote() const { return m_compactionNote; }

    const std::string& currentSessionID() const { return m_currentSessionID; }
    const std::string& activeWorkspaceID() const { return m_activeWorkspaceID; }
    const std::string& modelConfigID() const { return m_modelConfigID; }
    const std::string& promptProfileID() const { return m_promptProfileID; }
    const std::string& reasoningEffort() const { return m_reasoningEffort; }
    const std::vector<std::string>& availableReasoningEfforts() const {
        return m_modelConfigs.availableReasoningEfforts;
    }
    ConversationInvalidation takeConversationInvalidation();

    bool loading() const { return m_loading; }
    bool loadingConversation() const { return m_loadingConversation; }
    bool connected() const { return m_eventConnected; }
    bool serverConnected() const { return m_serverConnected; }
    bool running() const { return m_running; }
    bool submitting() const { return m_promptSubmitting; }
    bool pickingImages() const { return m_pickingImages; }
    bool hasReadyComposerImages() const;
    bool composerImagesReady() const;
    bool configurationLocked() const {
        return m_running || m_promptSubmitting ||
                m_configurationSubmitting;
    }
    bool configurationComplete() const;
    std::optional<Usage> contextUsage() const;
    long long contextWindow() const;
    long long maxOutputTokens() const;

    void selectWorkspace(const std::string& workspaceID);
    void selectSession(const std::string& sessionID);
    void startNewSession();
    void pickImages();
    void pasteImages();
    void removeComposerImage(const std::string& imageID);
    std::string previewPathForContentJson(
            const std::string& contentJson) const;
    void submitPrompt(const std::string& text, ActionResult callback = nullptr);
    void interrupt();
    void replyPermission(
            const std::string& requestID,
            const std::string& reply,
            const std::string& feedback = {});
    void replyQuestion(
            const std::string& requestID,
            const std::vector<QuestionAnswer>& answers,
            ActionResult callback = nullptr);

    void setModelConfigID(const std::string& configID);
    void setPromptProfileID(const std::string& profileID);
    void setReasoningEffort(const std::string& effort);
    void setImagePlatformPreference(const std::string& platform);

    void refreshModelConfigs(ConfigurationListCallback callback = nullptr);
    void loadModelConfig(
            const std::string& configID,
            ModelConfigCallback callback);
    void saveModelConfig(
            const std::string& configID,
            const ModelConfigDraft& draft,
            ModelConfigCallback callback);
    void deleteModelConfig(
            const std::string& configID,
            ActionResult callback = nullptr);
    void testModelConfig(
            const std::string& configID,
            const ModelConfigDraft& draft,
            ModelConnectionTestCallback callback);

    void refreshPromptProfiles(ConfigurationListCallback callback = nullptr);
    void loadPromptProfile(
            const std::string& profileID,
            PromptProfileCallback callback);
    void savePromptProfile(
            const std::string& profileID,
            const PromptProfileDraft& draft,
            PromptProfileCallback callback);
    void deletePromptProfile(
            const std::string& profileID,
            ActionResult callback = nullptr);

    void addWorkspace(const std::string& directory, ActionResult callback = nullptr);
    void renameSession(
            const std::string& sessionID,
            const std::string& title,
            ActionResult callback = nullptr);
    void pinSession(
            const std::string& sessionID,
            bool pinned,
            ActionResult callback = nullptr);
    void deleteSession(
            const std::string& sessionID,
            ActionResult callback = nullptr);

private:
    AgentClientStore(std::string baseUrl);

    void notify(Change change) {
        notify(static_cast<ChangeFlags>(change));
    }
    void notify(ChangeFlags changes);
    void setError(std::string message, Change change) {
        setError(std::move(message), static_cast<ChangeFlags>(change));
    }
    void setError(std::string message, ChangeFlags changes = 0);
    void invalidateConversation();
    void invalidateMessage(const std::string& messageID);
    void loadWorkspaces(std::uint64_t generation);
    void loadCollections(std::uint64_t generation);
    void initializeImagePreviewCache();
    void finishBootstrap(std::uint64_t generation);
    void syncComposerFromCurrentSession();
    void loadSessionConversation();
    void connectEvents(std::uint64_t generation);
    void scheduleReconnect(std::uint64_t generation);
    void clearEventStream();
    void handleEvent(AgentEvent event, std::uint64_t generation);
    void updateSessionFromEvent(const AgentEvent& event);
    void refreshPermissions();
    void refreshQuestions();
    void refreshMessagesAndTask();
    void requestSessionConfiguration(
            const std::string& modelConfigID,
            const std::string& promptProfileID,
            const std::string& reasoningEffort,
            bool clearReasoning);
    void createSessionAndSubmit(
            const std::string& text,
            ActionResult callback);
    void appendComposerImages(
            const std::string& selectionID,
            std::vector<std::string> imagePaths,
            std::function<void()> release);
    void processComposerImage(
            const std::string& imageID,
            const std::string& selectionID);
    void prepareComposerImageContent(
            const std::string& imageID,
            const std::string& selectionID);
    void finishComposerSelection(
            const std::string& imageID,
            const std::string& selectionID);
    void clearComposerImages(bool keepPreviews);
    std::string imagePlatformForSelection() const;

    Session* mutableCurrentSession();
    Session* findSession(const std::string& sessionID);
    ComposerImage* findComposerImage(const std::string& imageID);
    Message* findMessage(const std::string& messageID);
    Part* ensurePart(Message& message, long long index, const std::string& type);
    std::shared_ptr<KodaServerApi> m_api;
    std::string m_baseUrl;
    ChangeHandler m_onChange;

    std::vector<Workspace> m_workspaces;
    std::vector<Session> m_sessions;
    ModelConfigs m_modelConfigs;
    ImagePlatforms m_imagePlatforms;
    std::vector<PromptProfileSummary> m_promptProfiles;

    std::string m_activeWorkspaceID;
    std::string m_currentSessionID;
    std::vector<Message> m_messages;
    std::vector<PermissionRequest> m_permissions;
    std::vector<QuestionRequest> m_questions;
    std::optional<TaskState> m_task;
    std::vector<ComposerImage> m_composerImages;

    std::string m_modelConfigID;
    std::string m_promptProfileID = "coding";
    std::string m_reasoningEffort;
    std::string m_error;
    std::string m_compactionNote;

    bool m_loading = false;
    bool m_loadingConversation = false;
    bool m_serverConnected = false;
    bool m_eventConnected = false;
    bool m_running = false;
    bool m_promptSubmitting = false;
    bool m_configurationSubmitting = false;
    bool m_pickingImages = false;
    bool m_reconnectScheduled = false;
    bool m_conversationInvalidated = true;
    std::uint64_t m_bootstrapGeneration = 0;
    std::uint64_t m_sessionGeneration = 0;
    long long m_lastSeq = 0;
    std::shared_ptr<NetworkTask> m_eventTask;
    std::unordered_set<std::string> m_changedMessageIDs;
    std::string m_imagePreviewRoot;
    std::string m_clientSettingsRoot;
    std::string m_imagePlatformPreference;
    std::uint64_t m_composerImageCounter = 0;
    struct ImageSelectionState {
        int remaining = 0;
        std::function<void()> release;
    };
    std::unordered_map<std::string, ImageSelectionState>
            m_imageSelectionStates;

};

} // namespace agent_client

#endif // AGENT_CLIENT_STORE_H
