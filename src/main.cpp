#include <soc.hpp>
#include <thread>
#include <iostream>
#include <termios.h>
#include <unistd.h>
#include <csignal>
#include <filesystem>
#include <poll.h>

using namespace std;

static termios oldTerm{};
static atomic_bool termSaved{false};

atomic_bool quitRequested{false};

void restoreTerm() {
    if (termSaved.load()) {
        tcsetattr(STDIN_FILENO, TCSANOW, &oldTerm);
    }
}

void signalHandler(int signum) {
    restoreTerm();
    _exit(128 + signum);
}

struct RawTerminal {
    RawTerminal() {
        if (tcgetattr(STDIN_FILENO, &oldTerm) == 0) {
            termSaved.store(true);
            atexit(restoreTerm);

            struct sigaction sa{};
            sa.sa_handler = signalHandler;
            sigaction(SIGINT, &sa, nullptr);
            sigaction(SIGTERM, &sa, nullptr);

            termios raw = oldTerm;
            raw.c_lflag &= ~(ICANON | ECHO);
            tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        }
    }

    ~RawTerminal() {
        restoreTerm();
    }
};

void inputLoop(stop_token stoken, atomic_bool &quitRequested) {
    pollfd pfd{STDIN_FILENO, POLLIN, 0};

    while (!stoken.stop_requested()) {
        int ret = poll(&pfd, 1, 100);
        if (ret > 0 && (pfd.revents & POLLIN)) {
            char c = 0;
            if (read(STDIN_FILENO, &c, 1) > 0 && (c == 'q' || c == 'Q')) {
                quitRequested.store(true);
                break;
            }
        }
    }
}

void parseArguments(int argc, char *argv[], ifstream& stream) {
    for (int i = 1; i < argc; i++) {
        if (filesystem::is_regular_file(argv[i])) {
            stream = ifstream{argv[i]};
            break;
        }
    }
}

int main(int argc, char *argv[]) {
    RawTerminal rt{};
    jthread t{inputLoop, ref(quitRequested)};
    ifstream stream;
    parseArguments(argc, argv, stream);
    SoC soc{stream};
    soc.execute();
    soc.dumpMemory(0x1FFD, 0x2010);
    return 0;
}