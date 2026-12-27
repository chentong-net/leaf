#include "KodaClientMobile.h"

#include "AgentTheme.h"
#include "KodaClientRuntime.h"
#include "KodaServerBackground.h"
#include "LFMainDispatcher.h"
#include "LFPathProvider.h"
#include "view/base/LFPage.h"
#include "view/layout/LFLinear.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

namespace koda_client {

KodaClientMobile::Ptr KodaClientMobile::create() {
    return std::shared_ptr<KodaClientMobile>(new KodaClientMobile());
}

LFNode::Ptr KodaClientMobile::createStatusPage(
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

void KodaClientMobile::showFailure(
        const std::string& title,
        const std::string& detail) {
    m_root = createStatusPage(title, detail, theme::kDanger);
    if (!notifyReady(m_root)) {
        LFEngine::getInstance().setRoot(m_root);
    }
}

bool KodaClientMobile::notifyReady(LFNode::Ptr root) {
    if (!m_onReady) return false;
    auto callback = std::move(m_onReady);
    m_onReady = nullptr;
    callback(std::move(root));
    return true;
}

LFNode::Ptr KodaClientMobile::start() {
    return start([](LFNode::Ptr root) {
        LFEngine::getInstance().setRoot(root);
    });
}

LFNode::Ptr KodaClientMobile::start(ReadyCallback onReady) {
    if (m_root) return m_root;
    m_onReady = std::move(onReady);

    m_root = createStatusPage(
            "Koda",
            "正在准备应用目录…",
            theme::kTextFaint);

    std::weak_ptr<KodaClientMobile> weak = weak_from_this();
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
#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
                setenv("HOME", appData.c_str(), 1);
#endif
                setenv("KODA_HOME_DIR", kodaClient.c_str(), 1);
                setenv("KODA_WORKSPACE_LOCKED", "1", 1);

                try {
                    std::thread([weak] {
                        std::string error;
                        (void)startServerInBackground(error);
                        LFMainDispatcher::post([weak] {
                            auto app = weak.lock();
                            if (!app) return;
                            auto store = detail::createConnectedStore();
                            auto root = detail::createClientRoot(
                                    std::move(store),
                                    detail::KodaClientViewport::Mobile);
                            if (root) {
                                app->m_root = root;
                                app->notifyReady(root);
                            }
                        });
                    }).detach();
                } catch (const std::exception& exception) {
                    self->showFailure(
                            "Koda 无法启动",
                            exception.what());
                }
            });
    return m_root;
}

} // namespace koda_client
