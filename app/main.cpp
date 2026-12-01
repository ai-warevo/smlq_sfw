#include "app/app.hpp"

#include <span>

int main(int argc, char* argv[]) {
    return aw::smlq_sfw::app::run(argc, std::span<char*>{argv, static_cast<std::size_t>(argc)});
}
