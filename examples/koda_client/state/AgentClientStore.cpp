#include "AgentClientStore.h"

#include "ClipboardPlugin.h"
#include "JsonUtils.h"
#include "HashUtils.h"
#include "LFEngine.h"
#include "LFImagePicker.h"
#include "LFImageThumbnail.h"
#include "LFPathProvider.h"
#include "HttplibNetworkClient.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <utility>

namespace agent_client {

namespace {

void postToMain(std::function<void()> task) {
    if (!task) return;
    LFPluginCenter::dispatchToMain(std::move(task));
}

long long nowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
}

const LFJSONValue* jsonField(const LFJSONObject::Ptr& object, const char* name) {
    if (!object) return nullptr;
    LFJSONMap& values = object->raw();
    auto it = values.find(name);
    return it == values.end() ? nullptr : &it->second;
}

std::string jsonString(const LFJSONObject::Ptr& object, const char* name) {
    const LFJSONValue* value = jsonField(object, name);
    return value && value->isString() ? value->asString() : std::string();
}

long long jsonNumber(
        const LFJSONObject::Ptr& object,
        const char* name,
        long long fallback = 0) {
    const LFJSONValue* value = jsonField(object, name);
    return value && value->isNumber()
            ? static_cast<long long>(std::llround(value->asDouble()))
            : fallback;
}

std::vector<std::string> jsonStringArray(
        const LFJSONObject::Ptr& object,
        const char* name) {
    std::vector<std::string> result;
    const LFJSONValue* value = jsonField(object, name);
    if (!value || !value->isArray()) return result;
    for (const LFJSONValue& item : value->asArray()) {
        if (item.isString()) result.push_back(item.asString());
    }
    return result;
}

std::vector<Content> parseEventContent(const LFJSONObject::Ptr& object);

ToolState parseToolStateEvent(const LFJSONObject::Ptr& object) {
    ToolState state;
    state.status = jsonString(object, "status");
    state.error = jsonString(object, "error");
    const LFJSONValue* output = jsonField(object, "output");
    if (output) state.outputJson = compactJson(*output, 12000);
    state.content = parseEventContent(object);
    state.outputPaths = jsonStringArray(object, "outputPaths");

    const LFJSONValue* metadata = jsonField(object, "metadata");
    if (metadata && metadata->isObject()) {
        state.changedPaths = jsonStringArray(metadata->asObject(), "changedPaths");
    }
    return state;
}

std::vector<Content> parseEventContent(const LFJSONObject::Ptr& object) {
    std::vector<Content> result;
    const LFJSONValue* values = jsonField(object, "content");
    if (!values || !values->isArray()) return result;
    for (const LFJSONValue& value : values->asArray()) {
        if (!value.isObject()) continue;
        LFJSONObject::Ptr contentObject = value.asObject();
        Content content;
        content.type = jsonString(contentObject, "type");
        content.text = jsonString(contentObject, "text");
        content.mime = jsonString(contentObject, "mime");
        content.name = jsonString(contentObject, "name");
        content.rawJson = compactJson(value, 8000);
        result.push_back(std::move(content));
    }
    return result;
}

std::optional<TaskState> parseTaskEvent(const AgentEvent& event) {
    const LFJSONValue* task = jsonField(event.object, "task");
    if (!task) return std::nullopt;
    LFJSONMap wrapper;
    wrapper["task"] = *task;
    return parseTask(LFJSONValue(std::move(wrapper)));
}

void sortSessions(std::vector<Session>& sessions) {
    std::stable_sort(
            sessions.begin(),
            sessions.end(),
            [](const Session& left, const Session& right) {
                if (left.pinnedAt.has_value() != right.pinnedAt.has_value()) {
                    return left.pinnedAt.has_value();
                }
                if (left.pinnedAt && right.pinnedAt &&
                    *left.pinnedAt != *right.pinnedAt) {
                    return *left.pinnedAt > *right.pinnedAt;
                }
                return left.updatedAt > right.updatedAt;
            });
}

ModelConfigSummary modelConfigSummary(const ModelConfigDetail& config) {
    ModelConfigSummary summary;
    summary.id = config.id;
    summary.revision = config.revision;
    summary.name = config.name;
    summary.model = config.model;
    summary.contextWindow = config.contextWindow;
    summary.maxOutputTokens = config.maxOutputTokens;
    summary.supportedReasoningEfforts = config.supportedReasoningEfforts;
    summary.hasApiKey = config.hasApiKey;
    return summary;
}

PromptProfileSummary promptProfileSummary(
        const PromptProfileDetail& profile) {
    PromptProfileSummary summary;
    summary.id = profile.id;
    summary.name = profile.name;
    summary.description = profile.description;
    return summary;
}

void sortPromptProfiles(std::vector<PromptProfileSummary>& profiles) {
    std::stable_sort(
            profiles.begin(),
            profiles.end(),
            [](const PromptProfileSummary& left,
               const PromptProfileSummary& right) {
                if (left.id == "coding" && right.id == "coding") {
                    return false;
                }
                if (left.id == "coding") return true;
                if (right.id == "coding") return false;
                return left.name < right.name;
            });
}

} // namespace

std::shared_ptr<AgentClientStore> AgentClientStore::create(
        std::string baseUrl) {
    return std::shared_ptr<AgentClientStore>(
            new AgentClientStore(std::move(baseUrl)));
}

AgentClientStore::AgentClientStore(std::string baseUrl)
    : m_baseUrl(std::move(baseUrl))
    , m_api(std::make_shared<KodaServerApi>(
              std::make_shared<HttplibNetworkClient>())) {
    m_api->setEndpoint(m_baseUrl);
}

AgentClientStore::~AgentClientStore() {
    ++m_sessionGeneration;
    clearEventStream();
}

void AgentClientStore::setChangeHandler(ChangeHandler handler) {
    m_onChange = std::move(handler);
}

void AgentClientStore::notify(ChangeFlags changes) {
    if (m_onChange) m_onChange(changes);
}

void AgentClientStore::clearError() {
    if (m_error.empty()) return;
    m_error.clear();
    notify(Change::Status);
}

void AgentClientStore::setError(std::string message, ChangeFlags changes) {
    m_error = std::move(message);
    notify(changes | Change::Status);
}

ConversationInvalidation AgentClientStore::takeConversationInvalidation() {
    ConversationInvalidation result;
    result.full = m_conversationInvalidated;
    if (!result.full) {
        result.messageIDs.assign(
                m_changedMessageIDs.begin(),
                m_changedMessageIDs.end());
    }
    m_conversationInvalidated = false;
    m_changedMessageIDs.clear();
    return result;
}

void AgentClientStore::invalidateConversation() {
    m_conversationInvalidated = true;
    m_changedMessageIDs.clear();
}

void AgentClientStore::invalidateMessage(const std::string& messageID) {
    if (m_conversationInvalidated || messageID.empty()) return;
    m_changedMessageIDs.insert(messageID);
}

void AgentClientStore::connect() {
    clearEventStream();
    ++m_sessionGeneration;
    const std::uint64_t generation = ++m_bootstrapGeneration;
    m_loading = true;
    m_loadingConversation = false;
    m_serverConnected = false;
    m_eventConnected = false;
    m_running = false;
    m_promptSubmitting = false;
    m_configurationSubmitting = false;
    m_pickingImages = false;
    m_compactionNote = "暂无上下文压缩记录";
    m_error.clear();
    m_workspaces.clear();
    m_sessions.clear();
    m_modelConfigs = {};
    m_imagePlatforms = {};
    m_promptProfiles.clear();
    m_modelConfigID.clear();
    m_promptProfileID = "coding";
    m_reasoningEffort.clear();
    m_activeWorkspaceID.clear();
    m_currentSessionID.clear();
    m_messages.clear();
    m_permissions.clear();
    m_questions.clear();
    m_task.reset();
    clearComposerImages(false);
    m_lastSeq = 0;
    invalidateConversation();
    m_api->setEndpoint(m_baseUrl);
    initializeImagePreviewCache();
    notify(Change::Connection | Change::Sidebar | Change::Conversation |
           Change::Composer | Change::Status | Change::Permissions | Change::Task);

    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->checkConnection([weak, generation](ApiResponse response) mutable {
        postToMain([weak, generation, response = std::move(response)]() mutable {
            auto self = weak.lock();
            if (!self || generation != self->m_bootstrapGeneration) return;
            if (response.ok) {
                self->m_serverConnected = true;
                self->loadWorkspaces(generation);
            } else {
                self->m_loading = false;
                self->m_serverConnected = false;
                self->setError(
                        response.message,
                        Change::Connection |
                        Change::Sidebar |
                        Change::Conversation |
                        Change::Composer |
                        Change::Permissions |
                        Change::Task);
            }
        });
    });
}

void AgentClientStore::reconnect(std::string baseUrl) {
    m_baseUrl = std::move(baseUrl);
    connect();
}

void AgentClientStore::reportStartupError(std::string message) {
    m_loading = false;
    m_serverConnected = false;
    setError(
            std::move(message),
            Change::Connection |
            Change::Sidebar |
            Change::Conversation |
            Change::Composer |
            Change::Permissions |
            Change::Task);
}

void AgentClientStore::loadWorkspaces(std::uint64_t generation) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getWorkspaces(
            [weak, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self ||
                                generation != self->m_bootstrapGeneration) {
                                return;
                            }
                            if (!response.ok) {
                                self->m_loading = false;
                                self->setError(
                                        response.message,
                                        Change::Conversation |
                                        Change::Sidebar |
                                        Change::Composer);
                                return;
                            }
                            self->m_workspaces =
                                    parseWorkspaces(response.data);
                            self->loadCollections(generation);
                        });
            });
}

void AgentClientStore::loadCollections(std::uint64_t generation) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getSessions([weak, generation](ApiResponse response) mutable {
        postToMain([weak, generation, response = std::move(response)]() mutable {
            auto self = weak.lock();
            if (!self || generation != self->m_bootstrapGeneration) return;
            if (!response.ok) {
                self->m_loading = false;
                self->setError(
                        response.message,
                        Change::Conversation |
                        Change::Sidebar |
                        Change::Composer);
                return;
            }
            self->m_sessions = parseSessions(response.data);
            sortSessions(self->m_sessions);

            self->m_api->getModelConfigs(
                    [weak, generation](ApiResponse configsResponse) mutable {
                        postToMain(
                                [weak,
                                 generation,
                                 response = std::move(configsResponse)]() mutable {
                                    auto self = weak.lock();
                                    if (!self ||
                                        generation != self->m_bootstrapGeneration) {
                                        return;
                                    }
                                    if (response.ok) {
                                        self->m_modelConfigs =
                                                parseModelConfigs(response.data);
                                    } else {
                                        self->m_error = response.message;
                                    }

                                    self->m_api->getPromptProfiles(
                                            [weak, generation](
                                                    ApiResponse profilesResponse) mutable {
                                                postToMain(
                                                        [weak,
                                                         generation,
                                                         response = std::move(profilesResponse)]() mutable {
                                                            auto self = weak.lock();
                                                            if (!self ||
                                                                generation !=
                                                                        self->m_bootstrapGeneration) {
                                                                return;
                                                            }
                                                            if (response.ok) {
                                                                self->m_promptProfiles =
                                                                        parsePromptProfiles(response.data);
                                                            } else if (self->m_error.empty()) {
                                                                self->m_error = response.message;
                                                            }
                                                            self->m_api->getImagePlatforms(
                                                                    [weak, generation](
                                                                            ApiResponse imageResponse) mutable {
                                                                        postToMain(
                                                                                [weak,
                                                                                 generation,
                                                                                 response = std::move(imageResponse)]() mutable {
                                                                                    auto self = weak.lock();
                                                                                    if (!self ||
                                                                                        generation != self->m_bootstrapGeneration) {
                                                                                        return;
                                                                                    }
                                                                                    if (response.ok) {
                                                                                        self->m_imagePlatforms =
                                                                                                parseImagePlatforms(response.data);
                                                                                    }
                                                                                    self->finishBootstrap(generation);
                                                                                });
                                                                    });
                                                        });
                                            });
                                });
                    });
        });
    });
}

void AgentClientStore::finishBootstrap(std::uint64_t generation) {
    if (generation != m_bootstrapGeneration) return;
    m_loading = false;
    if (m_promptProfileID.empty() && !m_promptProfiles.empty()) {
        m_promptProfileID = m_promptProfiles.front().id;
    }
    if (m_modelConfigID.empty() && !m_modelConfigs.configs.empty()) {
        m_modelConfigID = m_modelConfigs.configs.front().id;
    }

    if (!m_workspaces.empty()) {
        m_activeWorkspaceID = m_workspaces.front().id;
        const Workspace& workspace = m_workspaces.front();
        auto session = std::find_if(
                m_sessions.begin(),
                m_sessions.end(),
                [&workspace](const Session& candidate) {
                    return candidate.directory == workspace.directory;
                });
        if (session != m_sessions.end()) {
            selectSession(session->id);
            notify(Change::Connection | Change::Sidebar | Change::Composer);
            return;
        }
    }

    m_currentSessionID.clear();
    m_messages.clear();
    m_permissions.clear();
    m_questions.clear();
    m_task.reset();
    invalidateConversation();
    notify(Change::Connection | Change::Sidebar | Change::Conversation |
           Change::Composer | Change::Status | Change::Permissions | Change::Task);
}

const Workspace* AgentClientStore::activeWorkspace() const {
    auto it = std::find_if(
            m_workspaces.begin(),
            m_workspaces.end(),
            [this](const Workspace& workspace) {
                return workspace.id == m_activeWorkspaceID;
            });
    return it == m_workspaces.end() ? nullptr : &*it;
}

const ModelConfigSummary* AgentClientStore::selectedModelConfig() const {
    if (m_modelConfigID.empty()) return nullptr;
    auto it = std::find_if(
            m_modelConfigs.configs.begin(),
            m_modelConfigs.configs.end(),
            [this](const ModelConfigSummary& config) {
                return config.id == m_modelConfigID;
            });
    return it == m_modelConfigs.configs.end() ? nullptr : &*it;
}

const Session* AgentClientStore::currentSession() const {
    if (m_currentSessionID.empty()) return nullptr;
    auto it = std::find_if(
            m_sessions.begin(),
            m_sessions.end(),
            [this](const Session& session) {
                return session.id == m_currentSessionID;
            });
    return it == m_sessions.end() ? nullptr : &*it;
}

Session* AgentClientStore::mutableCurrentSession() {
    return const_cast<Session*>(currentSession());
}

Session* AgentClientStore::findSession(const std::string& sessionID) {
    auto it = std::find_if(
            m_sessions.begin(),
            m_sessions.end(),
            [&sessionID](const Session& session) {
                return session.id == sessionID;
            });
    return it == m_sessions.end() ? nullptr : &*it;
}

ComposerImage* AgentClientStore::findComposerImage(
        const std::string& imageID) {
    auto iterator = std::find_if(
            m_composerImages.begin(),
            m_composerImages.end(),
            [&imageID](const ComposerImage& image) {
                return image.id == imageID;
            });
    return iterator == m_composerImages.end() ? nullptr : &*iterator;
}

void AgentClientStore::initializeImagePreviewCache() {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    LFPathProvider::getApplicationSupportPath(
            [weak](const LFPathProviderResult& result) {
                auto self = weak.lock();
                if (!self || !result.ok || result.path.empty()) return;
                const std::filesystem::path clientRoot =
                        std::filesystem::u8path(result.path) /
                        "koda_client";
                const std::filesystem::path root =
                        clientRoot / "previews";
                std::error_code error;
                std::filesystem::create_directories(root, error);
                if (!error) {
                    self->m_imagePreviewRoot = root.u8string();
                    self->m_clientSettingsRoot = clientRoot.u8string();
                    const std::filesystem::path preferenceFile =
                            clientRoot / "image-platform.txt";
                    std::ifstream input(preferenceFile);
                    if (input.is_open() && self->m_imagePlatformPreference.empty()) {
                        std::string preference;
                        std::getline(input, preference);
                        if (!preference.empty()) {
                            self->m_imagePlatformPreference =
                                    std::move(preference);
                        }
                    } else if (!self->m_imagePlatformPreference.empty()) {
                        std::ofstream output(
                                preferenceFile,
                                std::ios::binary | std::ios::trunc);
                        if (output.is_open()) {
                            output << self->m_imagePlatformPreference;
                        }
                    }
                    if (!self->m_composerImages.empty()) {
                        self->notify(Change::Composer);
                    }
                }
            });
}

bool AgentClientStore::hasReadyComposerImages() const {
    return std::any_of(
            m_composerImages.begin(),
            m_composerImages.end(),
            [](const ComposerImage& image) {
                return image.phase == ComposerImage::Phase::Ready &&
                        !image.contentJson.empty();
            });
}

bool AgentClientStore::composerImagesReady() const {
    return std::all_of(
            m_composerImages.begin(),
            m_composerImages.end(),
            [](const ComposerImage& image) {
                return image.phase == ComposerImage::Phase::Ready &&
                        !image.contentJson.empty();
            });
}

std::string AgentClientStore::previewPathForContentJson(
        const std::string& contentJson) const {
    if (contentJson.empty() || m_imagePreviewRoot.empty()) return {};
    const std::string hash = sha256Hex(contentJson);
    const std::filesystem::path path =
            std::filesystem::u8path(m_imagePreviewRoot) /
            (hash + ".png");
    std::error_code error;
    return std::filesystem::is_regular_file(path, error) && !error
            ? path.u8string()
            : std::string();
}

std::string AgentClientStore::imagePlatformForSelection() const {
    if (!m_imagePlatformPreference.empty()) {
        const auto preferred = std::find_if(
                m_imagePlatforms.platforms.begin(),
                m_imagePlatforms.platforms.end(),
                [this](const ImagePlatformInfo& platform) {
                    return platform.platform == m_imagePlatformPreference;
                });
        if (preferred != m_imagePlatforms.platforms.end()) {
            return preferred->platform;
        }
    }
    const ModelConfigSummary* model = selectedModelConfig();
    if (model && model->model == "deepseek-flash") {
        const auto deepseek = std::find_if(
                m_imagePlatforms.platforms.begin(),
                m_imagePlatforms.platforms.end(),
                [](const ImagePlatformInfo& platform) {
                    return platform.platform == "deepseek-files";
                });
        if (deepseek != m_imagePlatforms.platforms.end()) {
            return deepseek->platform;
        }
    }
    const auto fallback = std::find_if(
            m_imagePlatforms.platforms.begin(),
            m_imagePlatforms.platforms.end(),
            [this](const ImagePlatformInfo& platform) {
                return platform.platform == m_imagePlatforms.defaultPlatform;
            });
    if (fallback != m_imagePlatforms.platforms.end()) {
        return fallback->platform;
    }
    return m_imagePlatforms.platforms.empty()
            ? std::string()
            : m_imagePlatforms.platforms.front().platform;
}

std::optional<Usage> AgentClientStore::contextUsage() const {
    for (auto it = m_messages.rbegin(); it != m_messages.rend(); ++it) {
        if (it->role == "assistant" && it->hasUsage) {
            return it->usage;
        }
    }
    return std::nullopt;
}

bool AgentClientStore::configurationComplete() const {
    const ModelConfigSummary* model = selectedModelConfig();
    if (!model) return false;
    if (m_promptProfileID.empty()) return false;
    const bool profileExists = std::any_of(
            m_promptProfiles.begin(),
            m_promptProfiles.end(),
            [this](const PromptProfileSummary& profile) {
                return profile.id == m_promptProfileID;
            });
    if (m_promptProfileID != "coding" && !profileExists) return false;
    if (!m_reasoningEffort.empty() &&
        std::find(
                model->supportedReasoningEfforts.begin(),
                model->supportedReasoningEfforts.end(),
                m_reasoningEffort) ==
                model->supportedReasoningEfforts.end()) {
        return false;
    }
    return true;
}

long long AgentClientStore::contextWindow() const {
    const ModelConfigSummary* model = selectedModelConfig();
    if (model && model->contextWindow > 0) {
        return model->contextWindow;
    }
    return 0;
}

long long AgentClientStore::maxOutputTokens() const {
    const ModelConfigSummary* model = selectedModelConfig();
    if (model && model->maxOutputTokens > 0) {
        return model->maxOutputTokens;
    }
    return 0;
}

void AgentClientStore::syncComposerFromCurrentSession() {
    const Session* session = currentSession();
    if (session) {
        m_modelConfigID = session->modelConfigID.value_or(std::string());
        m_promptProfileID =
                session->promptProfileID.value_or(std::string("coding"));
        m_reasoningEffort =
                session->reasoningEffort.value_or(std::string());
        if (m_modelConfigID.empty() && !m_modelConfigs.configs.empty()) {
            m_modelConfigID = m_modelConfigs.configs.front().id;
        }
        return;
    }

    if (m_modelConfigID.empty() && !m_modelConfigs.configs.empty()) {
        m_modelConfigID = m_modelConfigs.configs.front().id;
    }
    if (m_promptProfileID.empty()) {
        m_promptProfileID = m_promptProfiles.empty()
                ? "coding"
                : m_promptProfiles.front().id;
    }
}

void AgentClientStore::selectWorkspace(const std::string& workspaceID) {
    if (m_promptSubmitting) return;
    auto workspace = std::find_if(
            m_workspaces.begin(),
            m_workspaces.end(),
            [&workspaceID](const Workspace& candidate) {
                return candidate.id == workspaceID;
            });
    if (workspace == m_workspaces.end()) return;

    m_activeWorkspaceID = workspaceID;
    m_error.clear();
    auto session = std::find_if(
            m_sessions.begin(),
            m_sessions.end(),
            [&workspace](const Session& candidate) {
                return candidate.directory == workspace->directory;
            });
    if (session != m_sessions.end()) {
        selectSession(session->id);
    } else {
        startNewSession();
    }
    notify(Change::Sidebar);
}

void AgentClientStore::selectSession(const std::string& sessionID) {
    if (m_promptSubmitting) return;
    const Session* session = findSession(sessionID);
    if (!session || sessionID == m_currentSessionID) return;

    m_currentSessionID = sessionID;
    m_error.clear();
    auto workspace = std::find_if(
            m_workspaces.begin(),
            m_workspaces.end(),
            [session](const Workspace& candidate) {
                return candidate.directory == session->directory;
            });
    if (workspace != m_workspaces.end()) {
        m_activeWorkspaceID = workspace->id;
    }

    ++m_sessionGeneration;
    clearEventStream();
    m_messages.clear();
    m_permissions.clear();
    m_questions.clear();
    m_task.reset();
    clearComposerImages(false);
    m_running = false;
    m_configurationSubmitting = false;
    m_compactionNote = "暂无上下文压缩记录";
    m_loadingConversation = true;
    m_lastSeq = 0;
    invalidateConversation();
    syncComposerFromCurrentSession();
    notify(Change::Sidebar | Change::Conversation | Change::Composer |
           Change::Status | Change::Permissions | Change::Task);
    loadSessionConversation();
}

void AgentClientStore::loadSessionConversation() {
    if (m_currentSessionID.empty()) return;
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();

    m_api->getMessages(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) {
                                self->m_messages = parseMessages(response.data);
                                self->invalidateConversation();
                            } else {
                                self->m_error = response.message;
                            }
                            self->m_loadingConversation = false;
                            self->notify(Change::Conversation | Change::Status);
                            self->connectEvents(generation);
                        });
            });

    m_api->getTask(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) self->m_task = parseTask(response.data);
                            self->notify(Change::Task);
                        });
            });

    m_api->getPermissions(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) {
                                self->m_permissions =
                                        parsePermissions(response.data);
                            }
                            self->notify(Change::Permissions);
                        });
            });

    m_api->getQuestions(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) {
                                self->m_questions = parseQuestions(response.data);
                            }
                            self->notify(Change::Permissions);
                        });
            });
}

void AgentClientStore::startNewSession() {
    if (m_promptSubmitting) return;
    ++m_sessionGeneration;
    clearEventStream();
    m_currentSessionID.clear();
    m_messages.clear();
    m_permissions.clear();
    m_questions.clear();
    m_task.reset();
    clearComposerImages(false);
    m_running = false;
    m_configurationSubmitting = false;
    m_loadingConversation = false;
    m_lastSeq = 0;
    m_modelConfigID = m_modelConfigs.configs.empty()
            ? std::string()
            : m_modelConfigs.configs.front().id;
    m_promptProfileID = "coding";
    m_reasoningEffort.clear();
    m_compactionNote = "暂无上下文压缩记录";
    m_error.clear();
    invalidateConversation();
    syncComposerFromCurrentSession();
    notify(Change::Sidebar | Change::Conversation | Change::Composer |
           Change::Status | Change::Permissions | Change::Task);
}

void AgentClientStore::pickImages() {
    if (m_pickingImages || m_promptSubmitting) return;
    m_pickingImages = true;
    notify(Change::Composer);

    LFImagePickerOptions options;
    options.maxSelection = 6;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    LFImagePicker::pickImages(
            options,
            [weak](const LFImagePickResult& result) mutable {
                postToMain([weak, result]() mutable {
                    auto self = weak.lock();
                    if (!self) return;
                    self->m_pickingImages = false;
                    if (result.canceled) {
                        self->notify(Change::Composer);
                        return;
                    }
                    if (!result.ok || result.images.empty()) {
                        self->setError(
                                result.error.empty()
                                        ? "图片选择失败"
                                        : result.error,
                                Change::Composer);
                        return;
                    }

                    std::vector<std::string> imagePaths;
                    imagePaths.reserve(result.images.size());
                    for (const LFImageInfo& selected : result.images) {
                        if (selected.path.empty()) continue;
                        imagePaths.push_back(selected.path);
                    }
                    if (imagePaths.empty()) {
                        LFImagePicker::release(result.selectionID);
                        self->notify(Change::Composer);
                        return;
                    }
                    const std::string selectionID = result.selectionID;
                    self->appendComposerImages(
                            selectionID,
                            std::move(imagePaths),
                            [selectionID]() {
                                LFImagePicker::release(selectionID);
                            });
                });
            });
}

void AgentClientStore::pasteImages() {
    if (m_promptSubmitting) return;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    clipboard_plugin::ClipboardPlugin::readImages(
            [weak](const clipboard_plugin::ClipboardImageReadResult& result) {
                postToMain([weak, result]() mutable {
                    auto self = weak.lock();
                    if (!self) return;
                    if (!result.ok) {
                        self->setError(
                                result.error.empty()
                                        ? "无法读取剪贴板图片"
                                        : result.error,
                                Change::Composer);
                        return;
                    }
                    if (!result.hasImage) return;

                    std::vector<std::string> imagePaths;
                    imagePaths.reserve(result.images.size());
                    for (const clipboard_plugin::ClipboardImageInfo& image :
                         result.images) {
                        if (!image.path.empty()) {
                            imagePaths.push_back(image.path);
                        }
                    }
                    if (imagePaths.empty()) {
                        clipboard_plugin::ClipboardPlugin::release(
                                result.selectionID);
                        self->setError(
                                "无法读取剪贴板中的图片",
                                Change::Composer);
                        return;
                    }

                    const std::string selectionID = result.selectionID;
                    self->appendComposerImages(
                            selectionID,
                            std::move(imagePaths),
                            [selectionID]() {
                                clipboard_plugin::ClipboardPlugin::release(
                                        selectionID);
                            });
                });
            });
}

void AgentClientStore::appendComposerImages(
        const std::string& selectionID,
        std::vector<std::string> imagePaths,
        std::function<void()> release) {
    if (selectionID.empty() || imagePaths.empty()) {
        if (release) release();
        notify(Change::Composer);
        return;
    }

    std::vector<std::string> imageIDs;
    imageIDs.reserve(imagePaths.size());
    for (std::string& imagePath : imagePaths) {
        if (imagePath.empty()) continue;
        ComposerImage image;
        image.id = "ci_" +
                std::to_string(++m_composerImageCounter);
        image.sourcePath = std::move(imagePath);
        image.phase = ComposerImage::Phase::Preparing;
        m_composerImages.push_back(std::move(image));
        imageIDs.push_back(m_composerImages.back().id);
    }
    if (imageIDs.empty()) {
        if (release) release();
        notify(Change::Composer);
        return;
    }

    m_imageSelectionStates[selectionID] =
            ImageSelectionState{
                static_cast<int>(imageIDs.size()),
                std::move(release),
            };
    notify(Change::Composer);
    for (const std::string& imageID : imageIDs) {
        processComposerImage(imageID, selectionID);
    }
}

void AgentClientStore::processComposerImage(
        const std::string& imageID,
        const std::string& selectionID) {
    ComposerImage* image = findComposerImage(imageID);
    if (!image) {
        finishComposerSelection(imageID, selectionID);
        return;
    }

    LFImageThumbnailOptions options;
    options.maxWidth = 256;
    options.maxHeight = 256;
    options.format = LFImageThumbnailFormat::Png;
    options.applyOrientation = true;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    LFImageThumbnail::generate(
            image->sourcePath,
            options,
            [weak, imageID, selectionID](
                    const LFImageThumbnailResult& result) mutable {
                postToMain(
                        [weak,
                         imageID,
                         selectionID,
                         result]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            ComposerImage* target =
                                    self->findComposerImage(imageID);
                            if (!target) {
                                self->finishComposerSelection(
                                        imageID,
                                        selectionID);
                                return;
                            }
                            if (result.ok) {
                                target->previewPath = result.path;
                            }
                            self->notify(Change::Composer);
                            self->prepareComposerImageContent(
                                    imageID,
                                    selectionID);
                        });
            });
}

void AgentClientStore::prepareComposerImageContent(
        const std::string& imageID,
        const std::string& selectionID) {
    ComposerImage* image = findComposerImage(imageID);
    if (!image) {
        finishComposerSelection(imageID, selectionID);
        return;
    }

    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->prepareImage(
            image->sourcePath,
            imagePlatformForSelection(),
            m_modelConfigID,
            [weak,
             imageID,
             selectionID,
             sessionID,
             generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         imageID,
                         selectionID,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                self->finishComposerSelection(
                                        imageID,
                                        selectionID);
                                return;
                            }
                            ComposerImage* target =
                                    self->findComposerImage(imageID);
                            if (!target) {
                                self->finishComposerSelection(
                                        imageID,
                                        selectionID);
                                return;
                            }
                            if (!response.ok) {
                                target->phase = ComposerImage::Phase::Failed;
                                target->error = response.message;
                                self->notify(Change::Composer | Change::Status);
                                self->finishComposerSelection(
                                        imageID,
                                        selectionID);
                                return;
                            }

                            const LFJSONValue* content = nullptr;
                            if (response.data.isObject()) {
                                LFJSONObject::Ptr data =
                                        response.data.asObject();
                                auto iterator = data->raw().find("content");
                                if (iterator != data->raw().end()) {
                                    content = &iterator->second;
                                }
                            }
                            if (!content || !content->isObject()) {
                                target->phase = ComposerImage::Phase::Failed;
                                target->error = "图片服务未返回有效 content";
                                self->notify(Change::Composer | Change::Status);
                                self->finishComposerSelection(
                                        imageID,
                                        selectionID);
                                return;
                            }

                            target->contentJson = compactJson(*content, 0);
                            if (!target->previewPath.empty() &&
                                !self->m_imagePreviewRoot.empty()) {
                                const std::string hash =
                                        sha256Hex(target->contentJson);
                                const std::filesystem::path finalPath =
                                        std::filesystem::u8path(
                                                self->m_imagePreviewRoot) /
                                        (hash + ".png");
                                std::error_code error;
                                if (!std::filesystem::is_regular_file(
                                            finalPath,
                                            error)) {
                                    error.clear();
                                    std::filesystem::rename(
                                            std::filesystem::u8path(
                                                    target->previewPath),
                                            finalPath,
                                            error);
                                    if (error) {
                                        error.clear();
                                        std::filesystem::copy_file(
                                                std::filesystem::u8path(
                                                        target->previewPath),
                                                finalPath,
                                                std::filesystem::copy_options::overwrite_existing,
                                                error);
                                        LFImageThumbnail::release(
                                                target->previewPath);
                                    }
                                } else {
                                    LFImageThumbnail::release(
                                            target->previewPath);
                                }
                                if (!error) {
                                    target->previewPath =
                                            finalPath.u8string();
                                }
                            }
                            target->phase = ComposerImage::Phase::Ready;
                            target->error.clear();
                            self->m_error.clear();
                            self->notify(Change::Composer | Change::Status);
                            self->finishComposerSelection(
                                    imageID,
                                    selectionID);
                        });
            });
}

void AgentClientStore::finishComposerSelection(
        const std::string& imageID,
        const std::string& selectionID) {
    (void)imageID;
    auto iterator = m_imageSelectionStates.find(selectionID);
    if (iterator == m_imageSelectionStates.end()) return;
    if (--iterator->second.remaining <= 0) {
        std::function<void()> release =
                std::move(iterator->second.release);
        m_imageSelectionStates.erase(iterator);
        if (release) release();
    }
}

void AgentClientStore::removeComposerImage(const std::string& imageID) {
    auto iterator = std::find_if(
            m_composerImages.begin(),
            m_composerImages.end(),
            [&imageID](const ComposerImage& image) {
                return image.id == imageID;
            });
    if (iterator == m_composerImages.end()) return;
    if (!iterator->previewPath.empty()) {
        if (!m_imagePreviewRoot.empty() &&
            iterator->previewPath.rfind(m_imagePreviewRoot, 0) == 0) {
            std::error_code error;
            std::filesystem::remove(
                    std::filesystem::u8path(iterator->previewPath),
                    error);
        } else {
            LFImageThumbnail::release(iterator->previewPath);
        }
    }
    m_composerImages.erase(iterator);
    notify(Change::Composer);
}

void AgentClientStore::clearComposerImages(bool keepPreviews) {
    if (!keepPreviews) {
        for (const ComposerImage& image : m_composerImages) {
            if (image.previewPath.empty()) continue;
            if (!m_imagePreviewRoot.empty() &&
                image.previewPath.rfind(m_imagePreviewRoot, 0) == 0) {
                std::error_code error;
                std::filesystem::remove(
                        std::filesystem::u8path(image.previewPath),
                        error);
            } else {
                LFImageThumbnail::release(image.previewPath);
            }
        }
    }
    m_composerImages.clear();
}

void AgentClientStore::clearEventStream() {
    if (m_eventTask) {
        m_eventTask->cancel();
        m_eventTask.reset();
    }
    m_eventConnected = false;
    m_reconnectScheduled = false;
}

void AgentClientStore::connectEvents(std::uint64_t generation) {
    if (m_currentSessionID.empty() || generation != m_sessionGeneration) return;
    clearEventStream();

    const std::string sessionID = m_currentSessionID;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    SessionEventHandlers handlers;
    handlers.onConnected = [weak, generation]() {
        postToMain([weak, generation]() {
            auto self = weak.lock();
            if (!self || generation != self->m_sessionGeneration) return;
            self->m_eventConnected = true;
            self->m_reconnectScheduled = false;
            self->m_error.clear();
            self->notify(Change::Status);
        });
    };
    handlers.onEvent = [weak, generation](AgentEvent event) mutable {
        postToMain([weak, generation, event = std::move(event)]() mutable {
            auto self = weak.lock();
            if (!self || generation != self->m_sessionGeneration) return;
            self->handleEvent(std::move(event), generation);
        });
    };
    handlers.onError = [weak, generation](std::string message) mutable {
        postToMain([weak, generation, message = std::move(message)]() mutable {
            auto self = weak.lock();
            if (!self || generation != self->m_sessionGeneration) return;
            self->m_eventConnected = false;
            self->m_error = std::move(message);
            self->notify(Change::Status);
            self->scheduleReconnect(generation);
        });
    };
    handlers.onClosed = [weak, generation]() {
        postToMain([weak, generation]() {
            auto self = weak.lock();
            if (!self || generation != self->m_sessionGeneration) return;
            self->m_eventConnected = false;
            self->notify(Change::Status);
            self->scheduleReconnect(generation);
        });
    };

    m_eventTask = m_api->subscribeSessionEvents(
            sessionID,
            m_lastSeq,
            std::move(handlers));
}

void AgentClientStore::scheduleReconnect(std::uint64_t generation) {
    if (m_reconnectScheduled || m_currentSessionID.empty()) return;
    m_reconnectScheduled = true;
    const double reconnectAt = LFEngine::getInstance().getElapsedTime() + 1.5;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask(
            [weak, generation, reconnectAt]() mutable {
                auto self = weak.lock();
                if (!self) return false;
                if (!self->m_reconnectScheduled ||
                    generation != self->m_sessionGeneration) {
                    return false;
                }
                if (LFEngine::getInstance().getElapsedTime() < reconnectAt) {
                    return true;
                }
                self->m_reconnectScheduled = false;
                self->connectEvents(generation);
                return false;
            });
}

void AgentClientStore::handleEvent(
        AgentEvent event,
        std::uint64_t generation) {
    if (generation != m_sessionGeneration) return;
    if (event.seq) {
        if (*event.seq <= m_lastSeq) return;
        m_lastSeq = *event.seq;
    }

    ChangeFlags changes = 0;
    const std::string& type = event.type;
    if (type == "session.created") {
        const LFJSONValue* session = jsonField(event.object, "session");
        if (session && session->isObject()) {
            Session parsed = parseSession(*session);
            Session* existing = findSession(parsed.id);
            if (existing) {
                *existing = std::move(parsed);
            } else if (!parsed.id.empty()) {
                m_sessions.push_back(std::move(parsed));
            }
            sortSessions(m_sessions);
            changes |= Change::Sidebar;
        }
    } else if (type == "session.updated") {
        updateSessionFromEvent(event);
        sortSessions(m_sessions);
        changes |= Change::Sidebar |
                Change::Composer |
                Change::Status;
    } else if (type == "session.todos") {
        Session* session = mutableCurrentSession();
        if (session) {
            session->todos.clear();
            const LFJSONValue* todos = jsonField(event.object, "todos");
            if (todos && todos->isArray()) {
                for (const LFJSONValue& value : todos->asArray()) {
                    if (!value.isObject()) continue;
                    LFJSONObject::Ptr object = value.asObject();
                    session->todos.push_back({
                            jsonString(object, "content"),
                            jsonString(object, "status")
                    });
                }
            }
            changes |= Change::Task;
        }
    } else if (type == "session.failed") {
        m_error = jsonString(event.object, "message");
        m_running = false;
        changes |= Change::Status | Change::Composer;
    } else if (type == "task.updated") {
        m_task = parseTaskEvent(event);
        changes |= Change::Task;
    } else if (type == "input.promoted") {
        refreshMessagesAndTask();
        changes |= Change::Conversation;
    } else if (type == "message.started") {
        const std::string messageID = jsonString(event.object, "messageID");
        if (!messageID.empty() && !findMessage(messageID)) {
            Message message;
            message.id = messageID;
            message.role = "assistant";
            message.createdAt = event.timestamp > 0
                    ? event.timestamp
                    : nowMillis();
            message.model = jsonString(event.object, "model");
            m_messages.push_back(std::move(message));
        }
        invalidateMessage(messageID);
        m_running = true;
        changes |= Change::Conversation | Change::Composer | Change::Status;
    } else if (type == "part.text" || type == "part.reasoning") {
        const std::string messageID = jsonString(event.object, "messageID");
        Message* message = findMessage(messageID);
        if (message) {
            const long long index = jsonNumber(event.object, "index");
            Part* part = ensurePart(
                    *message,
                    index,
                    type == "part.text" ? "text" : "reasoning");
            part->text = jsonString(event.object, "text");
            invalidateMessage(messageID);
            changes |= Change::Conversation;
        }
    } else if (type == "text.delta" || type == "reasoning.delta") {
        const std::string messageID = jsonString(event.object, "messageID");
        Message* message = findMessage(messageID);
        if (message) {
            const long long index = jsonNumber(event.object, "index");
            Part* part = ensurePart(
                    *message,
                    index,
                    type == "text.delta" ? "text" : "reasoning");
            part->text += jsonString(event.object, "text");
            invalidateMessage(messageID);
            changes |= Change::Conversation;
        }
    } else if (type == "tool.called") {
        const std::string messageID = jsonString(event.object, "messageID");
        Message* message = findMessage(messageID);
        if (message) {
            const long long index = jsonNumber(event.object, "index");
            Part* part = ensurePart(*message, index, "tool");
            part->callID = jsonString(event.object, "callID");
            part->name = jsonString(event.object, "name");
            const LFJSONValue* input = jsonField(event.object, "input");
            if (input) part->inputJson = compactJson(*input, 4000);
            part->toolState.status = "pending";
            invalidateMessage(messageID);
            changes |= Change::Conversation;
        }
    } else if (type == "tool.settled") {
        const std::string callID = jsonString(event.object, "callID");
        for (Message& message : m_messages) {
            for (Part& part : message.parts) {
                if (part.type == "tool" && part.callID == callID) {
                    part.toolState = parseToolStateEvent(event.object);
                    invalidateMessage(message.id);
                    changes |= Change::Conversation;
                }
            }
        }
    } else if (type == "message.ended") {
        Message* message = findMessage(jsonString(event.object, "messageID"));
        if (message) {
            message->finish = jsonString(event.object, "finish");
            message->error = jsonString(event.object, "error");
            message->completedAt = event.timestamp > 0
                    ? event.timestamp
                    : nowMillis();
            const LFJSONValue* usage = jsonField(event.object, "usage");
            if (usage && usage->isObject()) {
                message->usage = parseUsage(*usage, message->usage);
                message->hasUsage = true;
            }
            invalidateMessage(message->id);
            changes |= Change::Conversation | Change::Status;
        }
    } else if (type == "run.started") {
        m_running = true;
        m_error.clear();
        changes |= Change::Composer | Change::Status;
    } else if (type == "run.idle") {
        m_running = false;
        refreshMessagesAndTask();
        changes |= Change::Composer | Change::Status;
    } else if (type == "run.interrupted") {
        m_running = false;
        changes |= Change::Composer | Change::Status;
    } else if (type == "permission.asked" ||
               type == "permission.replied") {
        refreshPermissions();
    } else if (type == "question.asked" ||
               type == "question.replied" ||
               type == "question.cancelled") {
        refreshQuestions();
    } else if (type == "compaction.started") {
        m_compactionNote = "正在压缩上下文";
        const long long beforeTokens = jsonNumber(
                event.object,
                "beforeTokens");
        if (beforeTokens > 0) {
            m_compactionNote += " · 压缩前 " +
                    std::to_string(beforeTokens) +
                    " tokens";
        }
        changes |= Change::Status;
    } else if (type == "compaction.ended") {
        m_compactionNote = "上下文压缩已完成";
        const long long beforeTokens = jsonNumber(
                event.object,
                "beforeTokens");
        const long long afterTokens = jsonNumber(
                event.object,
                "afterTokens");
        if (beforeTokens > 0 && afterTokens > 0) {
            m_compactionNote += " · " +
                    std::to_string(beforeTokens) +
                    " 降至 " +
                    std::to_string(afterTokens) +
                    " tokens";
        }
        changes |= Change::Status;
    } else if (type == "compaction.failed") {
        const std::string message = jsonString(
                event.object,
                "message");
        m_compactionNote = message.empty()
                ? "上下文压缩失败"
                : "上下文压缩失败：" + message;
        changes |= Change::Status;
    }

    if (changes) notify(changes);
}

void AgentClientStore::updateSessionFromEvent(const AgentEvent& event) {
    Session* session = mutableCurrentSession();
    if (!session) return;
    if (event.timestamp > 0) {
        session->updatedAt = event.timestamp;
    }

    const std::string title = jsonString(event.object, "title");
    if (!title.empty()) session->title = title;
    const LFJSONValue* usage = jsonField(event.object, "usage");
    if (usage && usage->isObject()) session->usage = parseUsage(*usage);
    const std::string model = jsonString(event.object, "model");
    if (!model.empty()) session->model = model;
    const std::string modelConfigID =
            jsonString(event.object, "modelConfigID");
    if (!modelConfigID.empty()) {
        session->modelConfigID = modelConfigID;
        m_modelConfigID = modelConfigID;
    }
    const std::string promptProfileID =
            jsonString(event.object, "promptProfileID");
    if (!promptProfileID.empty()) {
        session->promptProfileID = promptProfileID;
        m_promptProfileID = promptProfileID;
    }

    const LFJSONValue* reasoning = jsonField(event.object, "reasoningEffort");
    if (reasoning) {
        if (reasoning->isNull()) {
            session->reasoningEffort.reset();
        } else if (reasoning->isString()) {
            session->reasoningEffort = reasoning->asString();
        }
    }
    if (!session->reasoningEffort) {
        m_reasoningEffort.clear();
    } else {
        m_reasoningEffort = *session->reasoningEffort;
    }

    const LFJSONValue* pinned = jsonField(event.object, "pinnedAt");
    if (pinned) {
        if (pinned->isNull()) {
            session->pinnedAt.reset();
        } else if (pinned->isNumber()) {
            session->pinnedAt = static_cast<long long>(
                    std::llround(pinned->asDouble()));
        }
    }
}

Message* AgentClientStore::findMessage(const std::string& messageID) {
    auto it = std::find_if(
            m_messages.begin(),
            m_messages.end(),
            [&messageID](const Message& message) {
                return message.id == messageID;
            });
    return it == m_messages.end() ? nullptr : &*it;
}

Part* AgentClientStore::ensurePart(
        Message& message,
        long long index,
        const std::string& type) {
    if (index < 0) index = 0;
    const size_t position = static_cast<size_t>(index);
    while (message.parts.size() <= position) {
        message.parts.emplace_back();
    }
    Part& part = message.parts[position];
    if (part.type.empty()) part.type = type;
    return &part;
}

void AgentClientStore::refreshPermissions() {
    if (m_currentSessionID.empty()) return;
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getPermissions(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) {
                                self->m_permissions =
                                        parsePermissions(response.data);
                            }
                            self->notify(Change::Permissions);
                        });
            });
}

void AgentClientStore::refreshQuestions() {
    if (m_currentSessionID.empty()) return;
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getQuestions(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) {
                                self->m_questions = parseQuestions(response.data);
                            }
                            self->notify(Change::Permissions);
                        });
            });
}

void AgentClientStore::refreshMessagesAndTask() {
    if (m_currentSessionID.empty()) return;
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();

    m_api->getMessages(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) {
                                self->m_messages = parseMessages(response.data);
                                self->invalidateConversation();
                                self->notify(Change::Conversation);
                            }
                        });
            });
    m_api->getTask(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || generation != self->m_sessionGeneration ||
                                sessionID != self->m_currentSessionID) {
                                return;
                            }
                            if (response.ok) self->m_task = parseTask(response.data);
                            self->notify(Change::Task);
                        });
            });
}

void AgentClientStore::createSessionAndSubmit(
        const std::string& text,
        ActionResult callback) {
    const Workspace* workspace = activeWorkspace();
    if (!workspace) {
        setError("请先选择工作区");
        if (callback) callback(false);
        return;
    }

    if (m_promptSubmitting) return;
    m_promptSubmitting = true;
    const std::uint64_t generation = m_sessionGeneration;
    notify(Change::Composer);
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->createSession(
            workspace->directory,
            "新会话",
            m_modelConfigID,
            m_promptProfileID,
            m_reasoningEffort,
            [weak,
             generation,
             text,
             callback](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         generation,
                         text = std::move(text),
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (generation != self->m_sessionGeneration) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                self->m_promptSubmitting = false;
                                self->setError(
                                        response.message,
                                        Change::Composer);
                                if (callback) callback(false);
                                return;
                            }

                            Session session = parseSession(response.data);
                            if (session.id.empty()) {
                                self->m_promptSubmitting = false;
                                self->setError(
                                        "创建会话时未返回会话 ID",
                                        Change::Composer);
                                if (callback) callback(false);
                                return;
                            }
                            self->m_sessions.insert(
                                    self->m_sessions.begin(),
                                    session);
                            self->m_currentSessionID = session.id;
                            self->m_promptSubmitting = false;
                            self->syncComposerFromCurrentSession();
                            self->notify(
                                    Change::Sidebar |
                                    Change::Conversation |
                                    Change::Composer |
                                    Change::Status);
                            self->loadSessionConversation();
                            self->submitPrompt(
                                    text,
                                    std::move(callback));
                        });
            });
}

void AgentClientStore::submitPrompt(
        const std::string& text,
        ActionResult callback) {
    const std::string trimmed = [&text]() {
        const size_t begin = text.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) return std::string();
        const size_t end = text.find_last_not_of(" \t\r\n");
        return text.substr(begin, end - begin + 1);
    }();
    std::vector<std::string> contentJson;
    contentJson.reserve(m_composerImages.size());
    for (const ComposerImage& image : m_composerImages) {
        if (image.phase != ComposerImage::Phase::Ready ||
            image.contentJson.empty()) {
            setError(
                    image.phase == ComposerImage::Phase::Failed
                            ? "请移除或重新选择失败的图片"
                            : "请等待图片处理完成",
                    Change::Composer);
            if (callback) callback(false);
            return;
        }
        contentJson.push_back(image.contentJson);
    }
    if (trimmed.empty() && contentJson.empty()) {
        if (callback) callback(false);
        return;
    }
    if (m_promptSubmitting) return;
    if (!configurationComplete()) {
        setError("请选择有效的模型配置和提示配置", Change::Composer);
        if (callback) callback(false);
        return;
    }

    if (m_currentSessionID.empty()) {
        createSessionAndSubmit(trimmed, std::move(callback));
        return;
    }

    m_promptSubmitting = true;
    notify(Change::Composer);
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->sendPrompt(
            sessionID,
            trimmed,
            contentJson,
            "steer",
            [weak, sessionID, generation, callback](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (sessionID != self->m_currentSessionID ||
                                generation != self->m_sessionGeneration) {
                                if (callback) callback(false);
                                return;
                            }
                            self->m_promptSubmitting = false;
                            if (!response.ok) {
                                self->setError(
                                        response.message,
                                        Change::Composer);
                                if (callback) callback(false);
                                return;
                            }
                            self->m_error.clear();
                            self->clearComposerImages(true);
                            self->notify(Change::Composer | Change::Status);
                            if (callback) callback(true);
                        });
            });
}

void AgentClientStore::interrupt() {
    if (m_currentSessionID.empty()) return;
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->interrupt(
            sessionID,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak, sessionID, generation, response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || sessionID != self->m_currentSessionID ||
                                generation != self->m_sessionGeneration) {
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                            } else {
                                self->m_running = false;
                                self->m_error.clear();
                                self->notify(
                                        Change::Composer |
                                        Change::Status);
                            }
                        });
            });
}

void AgentClientStore::replyPermission(
        const std::string& requestID,
        const std::string& reply,
        const std::string& feedback) {
    if (m_currentSessionID.empty()) return;
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->replyPermission(
            sessionID,
            requestID,
            reply,
            feedback,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak, sessionID, generation, response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || sessionID != self->m_currentSessionID ||
                                generation != self->m_sessionGeneration) {
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                            } else {
                                self->refreshPermissions();
                            }
                        });
            });
}

void AgentClientStore::replyQuestion(
        const std::string& requestID,
        const std::vector<QuestionAnswer>& answers,
        ActionResult callback) {
    if (m_currentSessionID.empty()) {
        if (callback) callback(false);
        return;
    }
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->replyQuestion(
            sessionID,
            requestID,
            answers,
            [weak,
             sessionID,
             generation,
             callback = std::move(callback)](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         generation,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || sessionID != self->m_currentSessionID ||
                                generation != self->m_sessionGeneration) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                                if (callback) callback(false);
                            } else {
                                self->refreshQuestions();
                                if (callback) callback(true);
                            }
                        });
            });
}

void AgentClientStore::requestSessionConfiguration(
        const std::string& modelConfigID,
        const std::string& promptProfileID,
        const std::string& reasoningEffort,
        bool clearReasoning) {
    if (m_currentSessionID.empty()) return;
    if (configurationLocked()) {
        setError("会话运行期间不能修改运行配置", Change::Composer);
        notify(Change::Composer);
        return;
    }
    m_configurationSubmitting = true;
    notify(Change::Composer);
    const std::string sessionID = m_currentSessionID;
    const std::uint64_t generation = m_sessionGeneration;
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->updateSessionConfiguration(
            sessionID,
            modelConfigID,
            promptProfileID,
            reasoningEffort,
            clearReasoning,
            [weak, sessionID, generation](ApiResponse response) mutable {
                postToMain(
                        [weak, sessionID, generation, response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self || sessionID != self->m_currentSessionID ||
                                generation != self->m_sessionGeneration) {
                                return;
                            }
                            self->m_configurationSubmitting = false;
                            if (!response.ok) {
                                self->setError(
                                        response.message,
                                        Change::Composer);
                                self->syncComposerFromCurrentSession();
                                self->notify(Change::Composer);
                                return;
                            }
                            Session session = parseSession(response.data);
                            Session* existing = self->findSession(sessionID);
                            if (existing && !session.id.empty()) {
                                *existing = std::move(session);
                            }
                            self->m_error.clear();
                            self->syncComposerFromCurrentSession();
                            self->notify(
                                    Change::Sidebar |
                                    Change::Composer |
                                    Change::Status);
                        });
            });
}

void AgentClientStore::setModelConfigID(const std::string& configID) {
    if (configID == m_modelConfigID) return;
    if (configurationLocked()) {
        setError("会话运行期间不能修改模型配置", Change::Composer);
        return;
    }
    m_modelConfigID = configID;
    clearComposerImages(false);
    if (configID.empty()) {
        m_reasoningEffort.clear();
        notify(Change::Composer);
        return;
    }
    const ModelConfigSummary* selected = selectedModelConfig();
    if (!selected ||
        (!m_reasoningEffort.empty() &&
         std::find(
                 selected->supportedReasoningEfforts.begin(),
                 selected->supportedReasoningEfforts.end(),
                 m_reasoningEffort) ==
                 selected->supportedReasoningEfforts.end())) {
        m_reasoningEffort.clear();
    }
    notify(Change::Composer);
    if (!m_currentSessionID.empty()) {
        requestSessionConfiguration(configID, {}, {}, false);
    }
}

void AgentClientStore::setPromptProfileID(const std::string& profileID) {
    if (profileID == m_promptProfileID) return;
    if (configurationLocked()) {
        setError("会话运行期间不能修改提示配置", Change::Composer);
        return;
    }
    m_promptProfileID = profileID;
    notify(Change::Composer);
    if (!m_currentSessionID.empty() && !profileID.empty()) {
        requestSessionConfiguration({}, profileID, {}, false);
    }
}

void AgentClientStore::setReasoningEffort(const std::string& effort) {
    if (effort == m_reasoningEffort) return;
    if (configurationLocked()) {
        setError("会话运行期间不能修改思考强度", Change::Composer);
        return;
    }
    const ModelConfigSummary* selected = selectedModelConfig();
    if (!effort.empty() && selected &&
        std::find(
                selected->supportedReasoningEfforts.begin(),
                selected->supportedReasoningEfforts.end(),
                effort) ==
                selected->supportedReasoningEfforts.end()) {
        setError("所选思考强度不受当前模型配置支持", Change::Composer);
        return;
    }
    m_reasoningEffort = effort;
    notify(Change::Composer);
    if (!m_currentSessionID.empty()) {
        requestSessionConfiguration(
                {},
                {},
                effort,
                effort.empty());
    }
}

void AgentClientStore::setImagePlatformPreference(const std::string& platform) {
    const bool available = std::any_of(
            m_imagePlatforms.platforms.begin(),
            m_imagePlatforms.platforms.end(),
            [&platform](const ImagePlatformInfo& item) {
                return item.platform == platform;
            });
    if (!available || platform == m_imagePlatformPreference) return;
    m_imagePlatformPreference = platform;
    if (!m_clientSettingsRoot.empty()) {
        const std::filesystem::path root =
                std::filesystem::u8path(m_clientSettingsRoot);
        std::error_code error;
        std::filesystem::create_directories(root, error);
        if (!error) {
            std::ofstream output(
                    root / "image-platform.txt",
                    std::ios::binary | std::ios::trunc);
            if (output.is_open()) output << m_imagePlatformPreference;
        }
    }
}

void AgentClientStore::refreshModelConfigs(
        ConfigurationListCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getModelConfigs(
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false, "客户端已关闭");
                                return;
                            }
                            if (!response.ok) {
                                if (callback) {
                                    callback(false, response.message);
                                }
                                return;
                            }
                            self->m_modelConfigs =
                                    parseModelConfigs(response.data);
                            const bool selectedExists = std::any_of(
                                    self->m_modelConfigs.configs.begin(),
                                    self->m_modelConfigs.configs.end(),
                                    [&self](const ModelConfigSummary& config) {
                                        return config.id ==
                                                self->m_modelConfigID;
                                    });
                            if (self->m_modelConfigID.empty() ||
                                (!selectedExists &&
                                 self->m_currentSessionID.empty())) {
                                self->m_modelConfigID =
                                        self->m_modelConfigs.configs.empty()
                                                ? std::string()
                                                : self->m_modelConfigs
                                                          .configs.front()
                                                          .id;
                            }
                            self->notify(
                                    Change::Composer |
                                    Change::Status);
                            if (callback) callback(true, {});
                        });
            });
}

void AgentClientStore::loadModelConfig(
        const std::string& configID,
        ModelConfigCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getModelConfig(
            configID,
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (!response.ok) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            response.message);
                                }
                                return;
                            }
                            if (callback) {
                                callback(
                                        true,
                                        parseModelConfigDetail(response.data),
                                        {});
                            }
                        });
            });
}

void AgentClientStore::saveModelConfig(
        const std::string& configID,
        const ModelConfigDraft& draft,
        ModelConfigCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    auto finish =
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (!response.ok) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            response.message);
                                }
                                return;
                            }
                            const ModelConfigDetail config =
                                    parseModelConfigDetail(response.data);
                            if (config.id.empty()) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            "服务端返回的模型配置无效");
                                }
                                return;
                            }

                            auto existing = std::find_if(
                                    self->m_modelConfigs.configs.begin(),
                                    self->m_modelConfigs.configs.end(),
                                    [&config](
                                            const ModelConfigSummary& item) {
                                        return item.id == config.id;
                                    });
                            if (existing ==
                                self->m_modelConfigs.configs.end()) {
                                self->m_modelConfigs.configs.push_back(
                                        modelConfigSummary(config));
                            } else {
                                *existing = modelConfigSummary(config);
                            }
                            if (self->m_modelConfigID.empty() &&
                                self->m_currentSessionID.empty()) {
                                self->m_modelConfigID = config.id;
                            }
                            self->notify(
                                    Change::Composer |
                                    Change::Status);
                            if (callback) {
                                callback(true, config, {});
                            }
                        });
            };
    if (configID.empty()) {
        m_api->createModelConfig(draft, std::move(finish));
    } else {
        m_api->updateModelConfig(configID, draft, std::move(finish));
    }
}

void AgentClientStore::deleteModelConfig(
        const std::string& configID,
        ActionResult callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->deleteModelConfig(
            configID,
            [weak, configID, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         configID,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                if (callback) callback(false);
                                return;
                            }
                            auto& configs = self->m_modelConfigs.configs;
                            configs.erase(
                                    std::remove_if(
                                            configs.begin(),
                                            configs.end(),
                                            [&configID](
                                                    const ModelConfigSummary&
                                                            config) {
                                                return config.id == configID;
                                            }),
                                    configs.end());
                            if (self->m_currentSessionID.empty()) {
                                self->m_modelConfigID =
                                        configs.empty()
                                                ? std::string()
                                                : configs.front().id;
                            }
                            self->notify(
                                    Change::Composer |
                                    Change::Status);
                            if (callback) callback(true);
                        });
            });
}

void AgentClientStore::testModelConfig(
        const std::string& configID,
        const ModelConfigDraft& draft,
        ModelConnectionTestCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    auto finish =
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (!response.ok) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            response.message);
                                }
                                return;
                            }
                            if (callback) {
                                callback(
                                        true,
                                        parseModelConnectionTestResult(
                                                response.data),
                                        {});
                            }
                        });
            };
    if (configID.empty()) {
        m_api->testModelConfigDraft(draft, std::move(finish));
    } else {
        m_api->testModelConfig(configID, std::move(finish));
    }
}

void AgentClientStore::refreshPromptProfiles(
        ConfigurationListCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getPromptProfiles(
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (!response.ok) {
                                if (callback) {
                                    callback(false, response.message);
                                }
                                return;
                            }
                            self->m_promptProfiles =
                                    parsePromptProfiles(response.data);
                            const bool selectedExists = std::any_of(
                                    self->m_promptProfiles.begin(),
                                    self->m_promptProfiles.end(),
                                    [&self](
                                            const PromptProfileSummary&
                                                    profile) {
                                        return profile.id ==
                                                self->m_promptProfileID;
                                    });
                            if (self->m_promptProfileID.empty() ||
                                (!selectedExists &&
                                 self->m_currentSessionID.empty())) {
                                self->m_promptProfileID =
                                        self->m_promptProfiles.empty()
                                                ? "coding"
                                                : self->m_promptProfiles
                                                          .front()
                                                          .id;
                            }
                            self->notify(Change::Composer);
                            if (callback) callback(true, {});
                        });
            });
}

void AgentClientStore::loadPromptProfile(
        const std::string& profileID,
        PromptProfileCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->getPromptProfile(
            profileID,
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (!response.ok) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            response.message);
                                }
                                return;
                            }
                            if (callback) {
                                callback(
                                        true,
                                        parsePromptProfileDetail(
                                                response.data),
                                        {});
                            }
                        });
            });
}

void AgentClientStore::savePromptProfile(
        const std::string& profileID,
        const PromptProfileDraft& draft,
        PromptProfileCallback callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    auto finish =
            [weak, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) return;
                            if (!response.ok) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            response.message);
                                }
                                return;
                            }
                            const PromptProfileDetail profile =
                                    parsePromptProfileDetail(response.data);
                            if (profile.id.empty()) {
                                if (callback) {
                                    callback(
                                            false,
                                            {},
                                            "服务端返回的提示配置无效");
                                }
                                return;
                            }
                            auto existing = std::find_if(
                                    self->m_promptProfiles.begin(),
                                    self->m_promptProfiles.end(),
                                    [&profile](
                                            const PromptProfileSummary&
                                                    item) {
                                        return item.id == profile.id;
                                    });
                            if (existing == self->m_promptProfiles.end()) {
                                self->m_promptProfiles.push_back(
                                        promptProfileSummary(profile));
                            } else {
                                *existing = promptProfileSummary(profile);
                            }
                            sortPromptProfiles(self->m_promptProfiles);
                            if (self->m_promptProfileID.empty()) {
                                self->m_promptProfileID = profile.id;
                            }
                            self->notify(Change::Composer);
                            if (callback) {
                                callback(true, profile, {});
                            }
                        });
            };
    if (profileID.empty()) {
        m_api->createPromptProfile(draft, std::move(finish));
    } else {
        m_api->updatePromptProfile(profileID, draft, std::move(finish));
    }
}

void AgentClientStore::deletePromptProfile(
        const std::string& profileID,
        ActionResult callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->deletePromptProfile(
            profileID,
            [weak, profileID, callback = std::move(callback)](
                    ApiResponse response) mutable {
                postToMain(
                        [weak,
                         profileID,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                if (callback) callback(false);
                                return;
                            }
                            auto& profiles = self->m_promptProfiles;
                            profiles.erase(
                                    std::remove_if(
                                            profiles.begin(),
                                            profiles.end(),
                                            [&profileID](
                                                    const PromptProfileSummary&
                                                            profile) {
                                                return profile.id ==
                                                        profileID;
                                            }),
                                    profiles.end());
                            if (self->m_currentSessionID.empty()) {
                                self->m_promptProfileID =
                                        profiles.empty()
                                                ? "coding"
                                                : profiles.front().id;
                            }
                            self->notify(Change::Composer);
                            if (callback) callback(true);
                        });
            });
}

void AgentClientStore::addWorkspace(
        const std::string& directory,
        ActionResult callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->addWorkspace(
            directory,
            [weak, callback](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                                if (callback) callback(false);
                                return;
                            }
                            Workspace workspace = parseWorkspace(response.data);
                            const std::string workspaceID = workspace.id;
                            auto existing = std::find_if(
                                    self->m_workspaces.begin(),
                                    self->m_workspaces.end(),
                                    [&workspace](const Workspace& candidate) {
                                        return candidate.id == workspace.id;
                                    });
                            if (existing == self->m_workspaces.end()) {
                                self->m_workspaces.push_back(std::move(workspace));
                                self->selectWorkspace(workspaceID);
                            } else {
                                self->notify(Change::Sidebar);
                            }
                            self->m_error.clear();
                            if (callback) callback(true);
                        });
            });
}

void AgentClientStore::renameSession(
        const std::string& sessionID,
        const std::string& title,
        ActionResult callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->renameSession(
            sessionID,
            title,
            [weak, sessionID, callback](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                                if (callback) callback(false);
                                return;
                            }
                            Session updated = parseSession(response.data);
                            Session* existing = self->findSession(sessionID);
                            if (existing && !updated.id.empty()) {
                                *existing = std::move(updated);
                            }
                            sortSessions(self->m_sessions);
                            self->m_error.clear();
                            self->notify(Change::Sidebar | Change::Status);
                            if (callback) callback(true);
                        });
            });
}

void AgentClientStore::pinSession(
        const std::string& sessionID,
        bool pinned,
        ActionResult callback) {
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->pinSession(
            sessionID,
            pinned,
            [weak, sessionID, callback](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                                if (callback) callback(false);
                                return;
                            }
                            Session updated = parseSession(response.data);
                            Session* existing = self->findSession(sessionID);
                            if (existing && !updated.id.empty()) {
                                *existing = std::move(updated);
                            }
                            sortSessions(self->m_sessions);
                            self->m_error.clear();
                            self->notify(Change::Sidebar);
                            if (callback) callback(true);
                        });
            });
}

void AgentClientStore::deleteSession(
        const std::string& sessionID,
        ActionResult callback) {
    if (sessionID == m_currentSessionID && m_running) {
        setError("请先停止正在运行的会话", Change::Status);
        if (callback) callback(false);
        return;
    }
    std::weak_ptr<AgentClientStore> weak = weak_from_this();
    m_api->deleteSession(
            sessionID,
            [weak, sessionID, callback](ApiResponse response) mutable {
                postToMain(
                        [weak,
                         sessionID,
                         callback = std::move(callback),
                         response = std::move(response)]() mutable {
                            auto self = weak.lock();
                            if (!self) {
                                if (callback) callback(false);
                                return;
                            }
                            if (!response.ok) {
                                self->setError(response.message);
                                if (callback) callback(false);
                                return;
                            }
                            self->m_error.clear();
                            self->m_sessions.erase(
                                    std::remove_if(
                                            self->m_sessions.begin(),
                                            self->m_sessions.end(),
                                            [&sessionID](const Session& session) {
                                                return session.id == sessionID;
                                            }),
                                    self->m_sessions.end());
                            if (self->m_currentSessionID == sessionID) {
                                self->startNewSession();
                            } else {
                                self->notify(Change::Sidebar);
                            }
                            if (callback) callback(true);
                        });
            });
}

} // namespace agent_client
