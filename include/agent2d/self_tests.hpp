#pragma once

#include <string>
#include <vector>

namespace agent2d {

struct SelfTestReport {
    std::vector<std::string> passed;
    std::vector<std::string> failed;
};

[[nodiscard]] SelfTestReport run_self_tests();

} // namespace agent2d
