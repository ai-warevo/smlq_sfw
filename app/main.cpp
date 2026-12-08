/** @file main.cpp return app::run(std::span<char*>{argv, argc}) — the whole executable */

#include "app/app.hpp"

#include <span>

int main(int argc, char* argv[]) {
    return aw::smlq_sfw::app::run(std::span<char*>{argv, static_cast<std::size_t>(argc)});
}
