/** @file app_main.cpp the e2e app: the production bootstrap with the scripted channel */

#include "app/app_channel.hpp"

#include "process_channel.hpp"

#include <span>
#include <utility>

int main(int argc, char* argv[]) {
    return aw::smlq_sfw::app::run(std::span<char*>{argv, static_cast<std::size_t>(argc)}, e2e::make_process_channel);
}
