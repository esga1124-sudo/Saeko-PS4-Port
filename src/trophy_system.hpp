#pragma once

#include <string>

namespace saeko {

class TrophySystem {
public:
    static bool init();
    static void shutdown();
    static bool unlock(const std::string& internal_name);
};

}  // namespace saeko
