// fv-native: the module's logic as a native program, for tests.
//   fv-native [--capabilities FILE] < requests.jsonl > responses.jsonl
// A line that is {"transcript": ...} only is completed into a request.
#include "module/understand.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
int main(int argc, char **argv) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::string(argv[i]) == "--capabilities") {
            std::ifstream f(argv[i + 1]); std::stringstream s; s << f.rdbuf();
            std::cout << fvoice::Init(s.str()) << "\n";
        }
    std::string line;
    while (std::getline(std::cin, line)) std::cout << fvoice::Understand(line) << "\n";
}
