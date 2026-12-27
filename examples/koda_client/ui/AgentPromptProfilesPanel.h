#ifndef KODA_PROMPT_PROFILES_PANEL_H
#define KODA_PROMPT_PROFILES_PANEL_H

#include "KodaClientStore.h"
#include "LFEngine.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace koda_client {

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

#endif // KODA_PROMPT_PROFILES_PANEL_H
