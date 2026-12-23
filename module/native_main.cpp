// fv-native: the module's logic as a native program, for tests.
//   fv-native [--capabilities FILE] [--work] < requests.jsonl > responses.jsonl
// --work puts the work of each request (module/work.h) and a tab before its answer.
// A line that is {"transcript": ...} only is completed into a request.
#include "module/understand.h"
#include <QString>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
int main(int argc, char **argv) {
    bool work = false;
    for (int i = 1; i < argc; ++i) {
        work = work || std::string(argv[i]) == "--work";
        if (std::string(argv[i]) == "--capabilities" && i + 1 < argc) {
            std::ifstream f(argv[i + 1]); std::stringstream s; s << f.rdbuf();
            std::cout << fvoice::Init(s.str()) << "\n";
        }
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto answer = fvoice::Understand(line);
        if (work) std::cout << qtliteWork << "\t";
        std::cout << answer << "\n";
    }
}
