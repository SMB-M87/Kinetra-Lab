#include "dotio/agent.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <string>
#include <string_view>

int main(int argc, char **argv) {
    try {
        const bool write = argc == 2 && std::string_view(argv[1]) == "--write";
        if (argc > 1 && !write) {
            std::cerr << "Usage: kinetra_dotio_agent_check [--write]\n";
            return 2;
        }
        const auto played = dotio::agent_check_lines();
        if (write) {
            for (const auto &line : played)
                std::cout << line << '\n';
            return 0;
        }
        const auto recorded = dotio::committed_check_lines();
        std::size_t differ = 0;
        for (std::size_t i = 0; i < std::max(played.size(), recorded.size()); ++i) {
            const std::string got = i < played.size() ? played[i] : "(none)";
            const std::string want = i < recorded.size() ? recorded[i] : "(none)";
            if (got == want)
                continue;
            ++differ;
            std::cout << "recorded: " << want << "\nplayed:   " << got << '\n';
        }
        if (differ > 0) {
            std::cout << differ << " of " << recorded.size()
                      << " episodes differ from the recorded table labs/dotio/agent/check.jsonl\n";
            return 1;
        }
        std::cout << "The committed weights play all " << played.size()
                  << " episodes equal to the recorded table\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
