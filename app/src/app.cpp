#include "app/app.hpp"
#include "domain1/domain1.hpp"
#include <fmt/core.h>
#include <span>

namespace aw::smlq_sfw::app {
int run(int /*argc*/, std::span<char*> /*argv*/) {
    fmt::print("{}\n", smlq_sfw::domain1::greet("world"));
    return 0;
}
} // namespace aw::smlq_sfw::app
