#include "KodaClientRuntime.h"

#include "KodaServerBackground.h"
#include "view/base/LFPage.h"
#include "ui/KodaClientPage.h"

#include <string>
#include <utility>

namespace koda_client::detail {

namespace {

class KodaClientRootPage final : public LFPage {
public:
    explicit KodaClientRootPage(
            std::shared_ptr<KodaClientPage> controller)
            : m_controller(std::move(controller)) {
    }

private:
    std::shared_ptr<KodaClientPage> m_controller;
};

std::string fallbackBaseUrl() {
    return "http://127.0.0.1:8080";
}

} // namespace

std::shared_ptr<KodaClientStore> createConnectedStore() {
    const KodaServerBackgroundStatus server =
            kodaServerBackgroundStatus();
    const std::string baseUrl = server.baseUrl.empty()
            ? fallbackBaseUrl()
            : server.baseUrl;
    auto store = KodaClientStore::create(baseUrl);
    if (server.requested && !server.started) {
        store->reportStartupError(server.error);
    }
    if (!server.requested || server.started) {
        store->connect();
    }
    return store;
}

LFNode::Ptr createClientRoot(
        std::shared_ptr<KodaClientStore> store,
        KodaClientViewport viewport) {
    if (!store) return nullptr;
    auto controller = KodaClientPage::create(
            std::move(store),
            viewport == KodaClientViewport::Mobile);
    auto page = std::make_shared<KodaClientRootPage>(controller);
    page->setBackgroundColor(0xFFFFFFFF);
    controller->mount(page);
    return page;
}

} // namespace koda_client::detail
