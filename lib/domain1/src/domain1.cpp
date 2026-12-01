#include "domain1/domain1.hpp"

#include <fmt/format.h>

namespace aw::smlq_sfw::domain1 {

std::string greet(std::string target) {
    return fmt::format("Hello from domain1, {}!", target);
}

} // namespace aw::smlq_sfw::domain1
