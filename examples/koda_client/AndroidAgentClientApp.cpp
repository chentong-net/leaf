#include "AndroidAgentClientApp.h"

#include "AgentClient.h"
#include "AgentTheme.h"
#include "KodaServerBackground.h"
#include "LFMainDispatcher.h"
#include "LFPathProvider.h"
#include "view/base/LFPage.h"
#include "view/layout/LFLinear.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

namespace agent_client {

AndroidAgentClientApp::Ptr AndroidAgentClientApp::create() {
    auto app = std::make_shared<AndroidAgentClientApp>();
    app->m_app = AgentClientApp::create(true);
    return app;
}

LFNode::Ptr AndroidAgentClientApp::createStatusPage(
        const std::string& title,
        const std::string& detail,
        uint32_t detailColor) {
    auto page = LFPage::create();
    page->setBackgroundColor(theme::kBackground);

    auto column = LFLinear::createVertical();
    column->matchParentWidth();
    column->matchParentHeight();
    column->setSpacing(10.0f);
    column->setPadding(LFLayoutEdge::Horizontal, 32.0f);
    column->setGravity(LFAlignment::Center, LFAlignment::Center);
    page->addChild(column);

    auto heading = std::make_shared<LFText>();
    heading->setText(title);
    heading->setFontSize(22.0f);
    heading->setFontWeight(LFFontWeight::SemiBold);
    heading->setTextColor(theme::kText);
    heading->setTextHAlign(LFTextHAlign::Center);
    column->addChild(heading);

    auto message = std::make_shared<LFText>();
    message->setText(detail);
    message->setFontSize(13.0f);
    message->setLineHeight(1.45f);
    message->setTextColor(detailColor);
    message->setTextHAlign(LFTextHAlign::Center);
    message->matchParentWidth();
    column->addChild(message);

    return page;
}

void AndroidAgentClientApp::showFailure(
        const std::string& title,
        const std::string& detail) {
    LFEngine::getInstance().setRoot(
            createStatusPage(
                    title,
                    detail,
                    theme::kDanger));
}

LFNode::Ptr AndroidAgentClientApp::start() {
    if (m_started && m_loadingPage) {
        return m_loadingPage;
    }
    m_started = true;
    m_loadingPage = createStatusPage(
            "Koda",
            "正在准备应用目录…",
            theme::kTextFaint);

    std::weak_ptr<AndroidAgentClientApp> weak = weak_from_this();
    LFPathProvider::getApplicationSupportPath(
            [weak](const LFPathProviderResult& result) {
                auto self = weak.lock();
                if (!self) return;
                if (!result.ok || result.path.empty()) {
                    self->showFailure(
                            "Koda 无法启动",
                            result.error.empty()
                                    ? "无法获取应用目录"
                                    : result.error);
                    return;
                }

                const std::filesystem::path appData(result.path);
                const std::filesystem::path kodaClient =
                        appData / "koda_client";
                setenv("HOME", appData.c_str(), 1);
                setenv("KODA_HOME_DIR", kodaClient.c_str(), 1);
                setenv("KODA_WORKSPACE_LOCKED", "1", 1);

                try {
                    std::thread([weak] {
                        std::string error;
                        (void)startServerInBackground(error);
                        LFMainDispatcher::post([weak] {
                            auto app = weak.lock();
                            if (!app) return;
                            auto root = app->m_app->start();
                            if (root) {
                                LFEngine::getInstance().setRoot(root);
                            }
                        });
                    }).detach();
                } catch (const std::exception& exception) {
                    self->showFailure(
                            "Koda 无法启动",
                            exception.what());
                }
            });
    return m_loadingPage;
}

} // namespace agent_client
