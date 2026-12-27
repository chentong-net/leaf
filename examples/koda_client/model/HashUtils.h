#ifndef KODA_CLIENT_HASH_UTILS_H
#define KODA_CLIENT_HASH_UTILS_H

#include <string>
#include <string_view>

namespace koda_client {

std::string sha256Hex(std::string_view value);

} // namespace koda_client

#endif // KODA_CLIENT_HASH_UTILS_H
