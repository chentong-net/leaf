#include "KodaServerBackground.h"

#include "HttpClientPlugin.h"
#include "ToolsPlugin.h"
#include "app.h"
#include "koda_server.h"

#include "httplib.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace agent_client {

namespace {

constexpr int kDefaultPort = 8080;
constexpr int kPortSearchLimit = 256;
constexpr int kStartupTimeoutMs = 15000;

const char* kDefaultConfig = R"(# Koda Server 配置

[server]
host = "127.0.0.1"
port = 8080
cors_origin = "*"
log_level = "info"
)";

struct ServerConfig {
    int port = kDefaultPort;
};

struct BackgroundState {
    std::mutex mutex;
    KodaServerBackgroundStatus status;
};

struct WorkerState {
    std::atomic<bool> finished{false};
    std::atomic<int> exitCode{0};
};

BackgroundState& backgroundState() {
    static BackgroundState state;
    return state;
}

void configure_server_tools(koda_server::KodaServer& server) {
    tools_plugin::support_tools(
            [&server](std::unique_ptr<koda::Tool> tool) {
                server.config_tool(std::move(tool));
            });
}

std::string trim(std::string_view value) {
    const size_t begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string_view::npos) return {};
    const size_t end = value.find_last_not_of(" \t\r\n");
    return std::string(value.substr(begin, end - begin + 1));
}

std::string unquote(std::string value) {
    if (value.size() >= 2 &&
        ((value.front() == '"' && value.back() == '"') ||
         (value.front() == '\'' && value.back() == '\''))) {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

bool writeFileAtomically(
        const std::filesystem::path& path,
        const std::string& content) {
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream output(
                temporary,
                std::ios::binary | std::ios::trunc);
        if (!output.is_open()) return false;
        output << content;
        output.flush();
        if (!output.good()) return false;
    }
    ::chmod(temporary.c_str(), S_IRUSR | S_IWUSR);
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary);
        return false;
    }
    return true;
}

std::filesystem::path applicationSupportDirectory() {
    const char* home = std::getenv("HOME");
    if (!home || !*home) return {};
    return std::filesystem::path(home) /
            "Library" /
            "Application Support" /
            "Leaf" /
            "koda_server";
}

bool loadConfig(
        const std::filesystem::path& path,
        ServerConfig& config,
        std::string& error) {
    std::ifstream input(path);
    if (!input.is_open()) {
        error = "无法读取 Koda Server 配置：" + path.string();
        return false;
    }

    bool inServer = false;
    bool hasHost = false;
    bool hasPort = false;
    std::string line;
    while (std::getline(input, line)) {
        const std::string value = trim(line);
        if (value.empty() || value.front() == '#') continue;
        if (value.front() == '[' && value.back() == ']') {
            inServer = trim(std::string_view(value).substr(1, value.size() - 2)) ==
                    "server";
            continue;
        }
        if (!inServer) continue;

        const size_t separator = value.find('=');
        if (separator == std::string::npos) continue;
        const std::string key = trim(std::string_view(value).substr(0, separator));
        std::string field = trim(std::string_view(value).substr(separator + 1));
        const size_t comment = field.find('#');
        if (comment != std::string::npos) field = trim(field.substr(0, comment));

        if (key == "host") {
            hasHost = true;
            if (unquote(field) != "127.0.0.1") {
                error = "Koda Server 仅允许监听 127.0.0.1";
                return false;
            }
        } else if (key == "port") {
            try {
                size_t consumed = 0;
                const int port = std::stoi(field, &consumed);
                if (consumed != field.size() || port <= 0 || port > 65535) {
                    throw std::invalid_argument("invalid port");
                }
                config.port = port;
                hasPort = true;
            } catch (...) {
                error = "koda_server_config.toml 中的端口无效";
                return false;
            }
        }
    }

    if (!hasHost || !hasPort) {
        error = "koda_server_config.toml 缺少 [server].host 或 [server].port";
        return false;
    }
    return true;
}

bool updateConfigPort(
        const std::filesystem::path& path,
        int port,
        std::string& error) {
    std::ifstream input(path);
    if (!input.is_open()) {
        error = "无法更新 Koda Server 配置：" + path.string();
        return false;
    }

    std::vector<std::string> lines;
    std::string line;
    bool inServer = false;
    bool updated = false;
    std::optional<size_t> serverHeader;
    while (std::getline(input, line)) {
        const std::string value = trim(line);
        if (!value.empty() &&
            value.front() == '[' &&
            value.back() == ']') {
            inServer = trim(std::string_view(value).substr(1, value.size() - 2)) ==
                    "server";
            if (inServer) serverHeader = lines.size();
        }
        if (inServer && !updated) {
            const size_t separator = value.find('=');
            if (separator != std::string::npos &&
                trim(std::string_view(value).substr(0, separator)) == "port") {
                line = "port = " + std::to_string(port);
                updated = true;
            }
        }
        lines.push_back(line);
    }

    if (!updated) {
        if (!serverHeader) {
            error = "koda_server_config.toml 缺少 [server]";
            return false;
        }
        lines.insert(
                lines.begin() +
                        static_cast<std::ptrdiff_t>(*serverHeader + 1),
                "port = " + std::to_string(port));
    }

    std::ostringstream output;
    for (const std::string& entry : lines) output << entry << '\n';
    if (!writeFileAtomically(path, output.str())) {
        error = "无法原子更新 Koda Server 配置：" + path.string();
        return false;
    }
    return true;
}

bool portAvailable(int port) {
    const int socketFD = ::socket(AF_INET, SOCK_STREAM, 0);
    if (socketFD < 0) return false;

    int reuse = 1;
    (void)::setsockopt(
            socketFD,
            SOL_SOCKET,
            SO_REUSEADDR,
            &reuse,
            sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const bool available =
            ::bind(
                    socketFD,
                    reinterpret_cast<const sockaddr*>(&address),
                    sizeof(address)) == 0;
    ::close(socketFD);
    return available;
}

bool serverResponding(int port) {
    httplib::Client client("127.0.0.1", port);
    client.set_connection_timeout(0, 250000);
    client.set_read_timeout(0, 500000);
    const auto response = client.Get("/api/agents");
    if (!response || response->status != 200) return false;
    return response->body.find("\"code\":0") != std::string::npos ||
            response->body.find("\"code\": 0") != std::string::npos;
}

void setStatusError(
        KodaServerBackgroundStatus& status,
        std::string error) {
    std::lock_guard<std::mutex> lock(backgroundState().mutex);
    status.started = false;
    status.error = std::move(error);
}

} // namespace

bool startServerInBackground(std::string& error) {
    auto& state = backgroundState();
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.status.requested) {
            error = state.status.error;
            return state.status.started;
        }
        state.status.requested = true;
    }

    const std::filesystem::path supportDirectory =
            applicationSupportDirectory();
    if (supportDirectory.empty()) {
        error = "无法定位 Koda Server 配置目录";
        setStatusError(state.status, error);
        return false;
    }

    std::error_code filesystemError;
    std::filesystem::create_directories(supportDirectory, filesystemError);
    if (filesystemError) {
        error = "无法创建 Koda Server 配置目录：" + supportDirectory.string();
        setStatusError(state.status, error);
        return false;
    }

    const std::filesystem::path configPath =
            supportDirectory / "koda_server_config.toml";
    if (!std::filesystem::exists(configPath) &&
        !writeFileAtomically(configPath, kDefaultConfig)) {
        error = "无法创建 Koda Server 配置：" + configPath.string();
        setStatusError(state.status, error);
        return false;
    }

    ServerConfig config;
    if (!loadConfig(configPath, config, error)) {
        setStatusError(state.status, error);
        return false;
    }

    int selectedPort = 0;
    for (int offset = 0; offset < kPortSearchLimit; ++offset) {
        const int candidate = config.port + offset;
        if (candidate > 65535) break;
        if (!portAvailable(candidate)) continue;
        selectedPort = candidate;
        break;
    }
    for (int candidate = 1024;
         selectedPort == 0 &&
         candidate < config.port &&
         candidate < 1024 + kPortSearchLimit;
         ++candidate) {
        if (!portAvailable(candidate)) continue;
        selectedPort = candidate;
    }
    if (selectedPort == 0) {
        error = "没有找到可用的 Koda Server 端口";
        setStatusError(state.status, error);
        return false;
    }
    if (selectedPort != config.port &&
        !updateConfigPort(configPath, selectedPort, error)) {
        setStatusError(state.status, error);
        return false;
    }

    const std::string baseUrl =
            "http://127.0.0.1:" + std::to_string(selectedPort);
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.status.baseUrl = baseUrl;
    }

    std::filesystem::current_path(supportDirectory, filesystemError);
    if (filesystemError) {
        error = "无法切换 Koda Server 工作目录：" +
                supportDirectory.string();
        setStatusError(state.status, error);
        return false;
    }

    auto worker = std::make_shared<WorkerState>();
    try {
        std::thread([worker] {
            koda::CoreOptions options;
            options.http_client_factory =
                    http_client_plugin::support_http_client();
            worker->exitCode.store(
                    koda_server::start(
                            configure_server_tools,
                            std::move(options)),
                    std::memory_order_release);
            worker->finished.store(true, std::memory_order_release);
        }).detach();
    } catch (const std::exception& exception) {
        error = "无法启动 Koda Server 线程：" + std::string(exception.what());
        setStatusError(state.status, error);
        return false;
    }

    const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(kStartupTimeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (serverResponding(selectedPort)) {
            std::lock_guard<std::mutex> lock(state.mutex);
            state.status.started = true;
            state.status.error.clear();
            return true;
        }
        if (worker->finished.load(std::memory_order_acquire)) {
            error = "Koda Server 启动失败（退出码 " +
                    std::to_string(worker->exitCode.load(std::memory_order_acquire)) +
                    "）";
            setStatusError(state.status, error);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    error = "等待 Koda Server 就绪超时";
    setStatusError(state.status, error);
    return false;
}

KodaServerBackgroundStatus kodaServerBackgroundStatus() {
    std::lock_guard<std::mutex> lock(backgroundState().mutex);
    return backgroundState().status;
}

} // namespace agent_client
