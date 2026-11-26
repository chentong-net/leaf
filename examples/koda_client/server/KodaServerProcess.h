#ifndef AGENT_CLIENT_KODA_SERVER_PROCESS_H
#define AGENT_CLIENT_KODA_SERVER_PROCESS_H

#include <filesystem>
#include <memory>
#include <string>

namespace agent_client {

class KodaServerProcess final {
public:
    static std::unique_ptr<KodaServerProcess> create();

    ~KodaServerProcess();

    KodaServerProcess(const KodaServerProcess&) = delete;
    KodaServerProcess& operator=(const KodaServerProcess&) = delete;

    bool start(std::string& error);
    void stop();

    bool running() const { return m_pid > 0; }
    const std::string& baseUrl() const { return m_baseUrl; }
    const std::filesystem::path& configPath() const { return m_configPath; }
    const std::filesystem::path& logPath() const { return m_logPath; }

private:
    KodaServerProcess();

    int m_pid = -1;
    std::string m_baseUrl;
    std::filesystem::path m_configPath;
    std::filesystem::path m_logPath;
};

} // namespace agent_client

#endif // AGENT_CLIENT_KODA_SERVER_PROCESS_H
