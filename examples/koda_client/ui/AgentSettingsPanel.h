#ifndef KODA_CLIENT_SETTINGS_PANEL_H
#define KODA_CLIENT_SETTINGS_PANEL_H

#include "KodaClientStore.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class LFButton;
class LFLinear;
class LFOverlay;
class LFScrollView;
class LFText;

namespace koda_client {

class AgentSettingsPanel final
        : public std::enable_shared_from_this<AgentSettingsPanel> {
public:
    static std::shared_ptr<AgentSettingsPanel> create(
            std::shared_ptr<KodaClientStore> store,
            bool mobile,
            std::function<void()> onDismiss = nullptr);

    void show();

private:
    enum class MobilePage {
        Overview,
        ModelEdit
    };

    struct ModelForm {
        std::string name;
        std::string baseUrl;
        std::string model;
        std::string contextWindow = "128000";
        std::string maxOutputTokens = "8192";
        std::string temperature;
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
        std::string webTimeoutMs = "30000";
        std::string webMaxResponseBytes = "8388608";
        std::vector<std::string> supportedReasoningEfforts;
    };

    AgentSettingsPanel(
            std::shared_ptr<KodaClientStore> store,
            bool mobile,
            std::function<void()> onDismiss);

    void reload();
    void selectModelConfig(const std::string& configID);
    void beginCreate();
    void rebuild();
    void rebuildMobileOverview();
    void updateFeedback(const std::string& message, bool error);
    void save();
    void testConnection();
    void addWorkspace(
            const std::string& directory,
            const std::shared_ptr<LFText>& status);
    ModelConfigDraft draftFromForm() const;
    void applyModelConfig(const ModelConfigDetail& config);
    bool validate(ModelConfigDraft& draft) const;

    std::shared_ptr<KodaClientStore> m_store;
    bool m_mobile = false;
    std::shared_ptr<LFOverlay> m_overlay;
    std::function<void()> m_onDismiss;
    std::shared_ptr<LFButton> m_saveButton;
    std::shared_ptr<LFText> m_feedback;
    std::shared_ptr<LFText> m_testFeedback;
    std::string m_feedbackText;
    bool m_feedbackError = false;
    std::string m_selectedID;
    ModelForm m_form;
    bool m_loading = false;
    bool m_saving = false;
    bool m_deleting = false;
    bool m_testing = false;
    bool m_hasApiKey = false;
    bool m_hasExtraHeaders = false;
    bool m_hasWebSearchApiKey = false;
    bool m_hasWebFetchApiKey = false;
    MobilePage m_mobilePage = MobilePage::Overview;
};

class AgentPromptProfilesPanel final
        : public std::enable_shared_from_this<AgentPromptProfilesPanel> {
public:
    static std::shared_ptr<AgentPromptProfilesPanel> create(
            std::shared_ptr<KodaClientStore> store,
            bool mobile,
            std::function<void()> onDismiss = nullptr);

    void show();

private:
    enum class Mode {
        List,
        Edit,
        View
    };

    struct ProfileForm {
        std::string name;
        std::string description;
        std::string systemPrompt;
        std::string compactionSystemPrompt;
        std::vector<std::string> compactionHeadings;
    };

    AgentPromptProfilesPanel(
            std::shared_ptr<KodaClientStore> store,
            bool mobile,
            std::function<void()> onDismiss);

    void reload();
    void openProfile(const std::string& profileID, bool readOnly);
    void beginCreate();
    void rebuild();
    void save();
    void removeProfile(const std::string& profileID);
    void updateFeedback(const std::string& message, bool error);
    PromptProfileDraft draftFromForm() const;
    bool validate() const;

    std::shared_ptr<KodaClientStore> m_store;
    bool m_mobile = false;
    std::shared_ptr<LFOverlay> m_overlay;
    std::function<void()> m_onDismiss;
    std::shared_ptr<LFText> m_feedback;
    std::string m_feedbackText;
    bool m_feedbackError = false;
    Mode m_mode = Mode::List;
    std::string m_selectedID;
    ProfileForm m_form;
    bool m_loading = false;
    bool m_saving = false;
    bool m_deleting = false;
};

} // namespace koda_client

#endif // KODA_CLIENT_SETTINGS_PANEL_H
