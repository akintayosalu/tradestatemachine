// The engine as a program: run one input log, write the output logs.
//
//   ./build/debug/app input.log > reports.log
//   ./build/debug/app input.log md.log > reports.log    # also write market data
//
// Formats: docs/io_format.md. Execution reports go to stdout and nothing else
// does (diagnostics go to stderr), so the output can be compared byte for byte.
// The optional second argument names a file for the L3 market-data stream.
// On a Bug the reports end with the BUG line, then the program aborts
// (design.md section 6): fail-stop, after everything written so far is out.
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <engine/engine.hpp>

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) {
        std::cerr << "usage: " << argv[0] << " <input.log> [market-data.log]\n";
        return 2;
    }

    std::ifstream file(argv[1], std::ios::binary);
    if (!file) {
        std::cerr << "error: can't open " << argv[1] << "\n";
        return 1;
    }
    // Open the market-data file before running, so a bad path fails fast.
    std::ofstream marketDataFile;
    if (argc == 3) {
        marketDataFile.open(argv[2], std::ios::binary | std::ios::trunc);
        if (!marketDataFile) {
            std::cerr << "error: can't write " << argv[2] << "\n";
            return 1;
        }
    }
    std::ostringstream contents;
    contents << file.rdbuf();

    RunResult result = runLog(contents.str());

    // Write everything out before a possible abort (abort skips destructors,
    // so nothing would be flushed later).
    std::cout << result.output;
    std::cout.flush();
    if (marketDataFile.is_open()) {
        marketDataFile << result.marketData;
        marketDataFile.flush();
    }

    if (result.bug) {
        std::cerr << "engine stopped on a Bug (see the BUG line); aborting\n";
        std::abort();
    }
    return 0;
}
