#ifndef AGENT_CLIENT_PAGE_H
#define AGENT_CLIENT_PAGE_H

#include "AgentClientStore.h"
#include "LFEngine.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace agent_client {

class AgentPromptProfilesPanel;
class AgentSettingsPanel;

class AgentClientPage final
        : public std::enable_shared_from_this<AgentClientPage> {
public:
    static std::shared_ptr<AgentClientPage> create(
            std::shared_ptr<AgentClientStore> store,
            bool mobile = false);

    void mount(const LFPage::Ptr& page);

private:
    AgentClientPage(
            std::shared_ptr<AgentClientStore> store,
            bool mobile);

    struct PartViewState {
        std::string key;
        std::string type;
        LFNode::Ptr view;
        std::weak_ptr<LFText> reasoningBody;
    };

    struct MessageViewState {
        LFNode::Ptr root;
        bool assistant = false;
        std::vector<PartViewState> parts;
        std::shared_ptr<LFText> errorView;
        std::shared_ptr<LFText> generatingView;
    };

    void build();
    void handleStoreChanged(ChangeFlags changes);
    void scheduleSidebarRefresh();
    void scheduleThreadRefresh();
    void scheduleThreadScrollToBottom();
    void refreshAll();
    void refreshSidebar();
    void refreshHeader();
    void refreshThread();
    void clearMessageViews();
    void refreshInteractions();
    void refreshComposer();
    void refreshComposerImages();
    void refreshStatus();
    void updateInputHeight();
    void updateSendEnabled();
    void submitCurrentInput();
    void showSettings();
    void showPromptProfiles();
    void showMobileNavigation();
    void showSessionActions();
    void showSessionRename();

    LFNode::Ptr createWorkspaceRow(const Workspace& workspace);
    LFNode::Ptr createSessionRow(const Session& session);
    MessageViewState createMessageViewState(const Message& message);
    void updateMessageViewState(
            MessageViewState& state,
            const Message& message);
    PartViewState createAssistantPartState(
            const Part& part,
            const std::string& key);
    LFNode::Ptr createAssistantPart(
            const Part& part,
            const std::string& key,
            std::weak_ptr<LFText>* reasoningBody = nullptr);
    LFNode::Ptr createToolCard(
            const Part& part,
            const std::string& key);
    LFNode::Ptr createReasoningCard(
            const Part& part,
            const std::string& key,
            std::weak_ptr<LFText>* reasoningBody = nullptr);
    LFNode::Ptr createPermissionCard(const PermissionRequest& request);
    LFNode::Ptr createQuestionCard(const QuestionRequest& request);
    LFNode::Ptr createTaskCard();

    std::shared_ptr<AgentClientStore> m_store;
    bool m_mobile = false;
    std::weak_ptr<LFPage> m_page;
    std::shared_ptr<LFLinear> m_rootRow;
    std::shared_ptr<LFLinear> m_sidebarHost;
    std::shared_ptr<LFLinear> m_mainColumn;
    std::shared_ptr<LFLinear> m_headerHost;
    std::shared_ptr<LFBox> m_topFiller;
    std::shared_ptr<LFScrollView> m_threadScroll;
    std::shared_ptr<LFLinear> m_threadContent;
    std::shared_ptr<LFLinear> m_emptyLanding;
    std::shared_ptr<LFLinear> m_taskHost;
    std::shared_ptr<LFScrollView> m_interactionScroll;
    std::shared_ptr<LFLinear> m_interactionHost;
    std::shared_ptr<LFLinear> m_composerHost;
    std::shared_ptr<LFLinear> m_attachmentHost;
    std::shared_ptr<LFBox> m_bottomFiller;
    std::shared_ptr<LFLinear> m_statusHost;

    std::shared_ptr<LFScrollView> m_sidebarScroll;
    std::shared_ptr<LFLinear> m_sidebarContent;
    std::shared_ptr<LFTextArea> m_input;
    std::shared_ptr<LFButton> m_sendButton;
    std::shared_ptr<LFButton> m_stopButton;
    std::shared_ptr<LFButton> m_addImageButton;
    std::unordered_map<std::string, MessageViewState> m_messageViews;
    std::vector<std::string> m_renderedMessageIDs;
    std::string m_messageViewSessionID;
    double m_lastThreadRefreshTime = 0.0;
    std::shared_ptr<LFDropdown> m_modelDropdown;
    std::shared_ptr<LFDropdown> m_profileDropdown;
    std::shared_ptr<LFDropdown> m_reasoningDropdown;
    std::shared_ptr<AgentSettingsPanel> m_settingsPanel;
    std::shared_ptr<AgentPromptProfilesPanel> m_promptProfilesPanel;
    std::shared_ptr<LFOverlay> m_mobileNavigationOverlay;
    std::shared_ptr<LFOverlay> m_sessionOverlay;
    std::vector<std::string> m_modelOptionIDs;
    std::vector<std::string> m_profileOptionIDs;
    std::vector<std::string> m_reasoningOptions;
    std::string m_focusedSessionID;
    std::string m_scrollSessionID;
    std::string m_taskExpansionSessionID;
    std::unordered_set<std::string> m_expandedDetailKeys;

    bool m_updatingDropdowns = false;
    bool m_initialFocusApplied = false;
    bool m_taskExpanded = true;
    bool m_threadPinnedToBottom = true;
    bool m_sidebarRefreshQueued = false;
    bool m_threadRefreshQueued = false;
};

} // namespace agent_client

#endif // AGENT_CLIENT_PAGE_H
