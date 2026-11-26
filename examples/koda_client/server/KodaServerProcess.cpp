#include "KodaServerProcess.h"

#include "httplib.h"

#include <mach-o/dyld.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace agent_client {

namespace {

constexpr int kDefaultPort = 8080;
constexpr int kPortSearchLimit = 256;
constexpr int kStartupTimeoutMs = 15000;
constexpr int kShutdownTimeoutMs = 4000;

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

std::filesystem::path executableDirectory() {
    uint32_t size = 0;
    if (_NSGetExecutablePath(nullptr, &size) != -1) return {};
    std::vector<char> path(size + 1);
    if (_NSGetExecutablePath(path.data(), &size) != 0) return {};
    std::error_code error;
    const std::filesystem::path resolved =
            std::filesystem::weakly_canonical(path.data(), error);
    if (error) return std::filesystem::path(path.data()).parent_path();
    return resolved.parent_path();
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
        if (!value.empty() &&
            value.front() == '[' &&
            value.back() == ']') {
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
        if (value.front() == '[' && value.back() == ']') {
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

std::string exitDescription(int status) {
    if (WIFEXITED(status)) {
        return "退出码 " + std::to_string(WEXITSTATUS(status));
    }
    if (WIFSIGNALED(status)) {
        return "被信号 " + std::to_string(WTERMSIG(status)) + " 终止";
    }
    return "未知退出状态";
}

} // namespace

std::unique_ptr<KodaServerProcess> KodaServerProcess::create() {
    return std::unique_ptr<KodaServerProcess>(new KodaServerProcess());
}

KodaServerProcess::KodaServerProcess() = default;

KodaServerProcess::~KodaServerProcess() {
    stop();
}

bool KodaServerProcess::start(std::string& error) {
    if (running()) return true;

    const std::filesystem::path supportDirectory =
            applicationSupportDirectory();
    if (supportDirectory.empty()) {
        error = "无法定位 Koda Server 配置目录";
        return false;
    }

    const std::filesystem::path executable =
            executableDirectory() / "koda_server";
    if (!std::filesystem::is_regular_file(executable)) {
        error = "未找到 Koda Server 可执行文件：" + executable.string();
        return false;
    }

    std::error_code filesystemError;
    std::filesystem::create_directories(supportDirectory, filesystemError);
    if (filesystemError) {
        error = "无法创建 Koda Server 配置目录：" + supportDirectory.string();
        return false;
    }

    m_configPath = supportDirectory / "koda_server_config.toml";
    m_logPath = supportDirectory / "koda_server.log";
    if (!std::filesystem::exists(m_configPath)) {
        if (!writeFileAtomically(m_configPath, kDefaultConfig)) {
            error = "无法创建 Koda Server 配置：" + m_configPath.string();
            return false;
        }
    }

    ServerConfig config;
    if (!loadConfig(m_configPath, config, error)) return false;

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
        return false;
    }
    if (selectedPort != config.port &&
        !updateConfigPort(m_configPath, selectedPort, error)) {
        return false;
    }
    m_baseUrl =
            "http://127.0.0.1:" + std::to_string(selectedPort);

    const pid_t pid = ::fork();
    if (pid < 0) {
        error = "无法启动 Koda Server：" + std::string(std::strerror(errno));
        return false;
    }
    if (pid == 0) {
        (void)::setpgid(0, 0);
        if (::chdir(supportDirectory.c_str()) != 0) _exit(126);

        const int input = ::open("/dev/null", O_RDONLY);
        const int output = ::open(
                m_logPath.c_str(),
                O_WRONLY | O_CREAT | O_APPEND,
                S_IRUSR | S_IWUSR);
        if (input < 0 || output < 0) _exit(126);
        (void)::dup2(input, STDIN_FILENO);
        (void)::dup2(output, STDOUT_FILENO);
        (void)::dup2(output, STDERR_FILENO);
        ::close(input);
        ::close(output);

        ::execl(
                executable.c_str(),
                executable.c_str(),
                static_cast<char*>(nullptr));
        _exit(127);
    }

    (void)::setpgid(pid, pid);
    m_pid = pid;

    const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(kStartupTimeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (serverResponding(selectedPort)) return true;

        int status = 0;
        const pid_t result = ::waitpid(m_pid, &status, WNOHANG);
        if (result == m_pid) {
            m_pid = -1;
            error = "Koda Server 启动失败（" +
                    exitDescription(status) +
                    "），日志：" +
                    m_logPath.string();
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    stop();
    error = "等待 Koda Server 就绪超时，日志：" + m_logPath.string();
    return false;
}

void KodaServerProcess::stop() {
    if (m_pid <= 0) return;

    (void)::kill(-m_pid, SIGTERM);
    (void)::kill(m_pid, SIGTERM);
    const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(kShutdownTimeoutMs);
    int status = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        const pid_t result = ::waitpid(m_pid, &status, WNOHANG);
        if (result == m_pid) {
            m_pid = -1;
            return;
        }
        if (result < 0 && errno == ECHILD) {
            m_pid = -1;
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    (void)::kill(-m_pid, SIGKILL);
    (void)::kill(m_pid, SIGKILL);
    while (::waitpid(m_pid, &status, 0) < 0 && errno == EINTR) {
    }
    m_pid = -1;
}

} // namespace agent_client
