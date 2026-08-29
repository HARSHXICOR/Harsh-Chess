#include <iostream>
#include <string>

int main() {
    std::string line;
    bool waiting_for_stop = false;
    while (std::getline(std::cin, line)) {
        if (line == "uci") {
            std::cout << "id name Fake Stockfish\nid author Chess Coach Tests\nuciok\n" << std::flush;
        } else if (line == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (line.starts_with("go ")) {
            if (line == "go depth 99") {
                waiting_for_stop = true;
            } else {
                std::cout << "info depth 14 seldepth 20 multipv 1 score cp 31 nodes 1000 time 10 pv e2e4 e7e5\n"
                          << "bestmove e2e4 ponder e7e5\n" << std::flush;
            }
        } else if (line == "stop" && waiting_for_stop) {
            waiting_for_stop = false;
            std::cout << "bestmove e2e4\n" << std::flush;
        } else if (line == "quit") {
            return 0;
        }
    }
}
