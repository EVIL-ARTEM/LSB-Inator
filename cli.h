#pragma once
#include <string>
#include <vector>

namespace cli {
using Args = std::vector<std::string>;
Args arguments(int argc, char** argv);
std::string input(const std::string& prompt, bool secret = false, bool optional = false);
void help();
int run(const Args& args);
}
