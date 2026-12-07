#ifndef AGENT_CLIENT_HASH_UTILS_H
#define AGENT_CLIENT_HASH_UTILS_H

#include <string>
#include <string_view>

namespace agent_client {

std::string sha256Hex(std::string_view value);

} // namespace agent_client

#endif // AGENT_CLIENT_HASH_UTILS_H
