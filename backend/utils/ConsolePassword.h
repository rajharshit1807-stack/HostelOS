#ifndef CONSOLE_PASSWORD_H
#define CONSOLE_PASSWORD_H

#include <iostream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

// Reads a password line from stdin while suppressing terminal echo when stdin is interactive.
// Preserves exact password characters including leading and trailing whitespace.
// Falls back cleanly to std::getline when stdin is piped/redirected.
namespace ConsolePassword {

inline bool readPassword(std::string& outPassword) {
    outPassword.clear();
#ifdef _WIN32
    HANDLE hStdin = GetStdHandle(STD_INPUT_HANDLE);
    DWORD originalMode = 0;
    const bool isConsole = (hStdin != INVALID_HANDLE_VALUE &&
                            hStdin != nullptr &&
                            GetConsoleMode(hStdin, &originalMode) != 0);

    struct EchoGuard {
        HANDLE handle;
        DWORD mode;
        bool active;
        ~EchoGuard() {
            if (active) {
                SetConsoleMode(handle, mode);
            }
        }
    } guard{hStdin, originalMode, false};

    if (isConsole) {
        if (SetConsoleMode(hStdin, originalMode & ~static_cast<DWORD>(ENABLE_ECHO_INPUT)) != 0) {
            guard.active = true;
        }
    }
    const bool ok = static_cast<bool>(std::getline(std::cin, outPassword));
    if (guard.active) {
        std::cout << "\n";
    }
    return ok;
#else
    const int fd = STDIN_FILENO;
    termios original{};
    const bool isTty = (isatty(fd) == 1 && tcgetattr(fd, &original) == 0);

    struct EchoGuard {
        int fd;
        termios saved;
        bool active;
        ~EchoGuard() {
            if (active) {
                tcsetattr(fd, TCSANOW, &saved);
            }
        }
    } guard{fd, original, false};

    if (isTty) {
        termios noEcho = original;
        noEcho.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        if (tcsetattr(fd, TCSANOW, &noEcho) == 0) {
            guard.active = true;
        }
    }
    const bool ok = static_cast<bool>(std::getline(std::cin, outPassword));
    if (guard.active) {
        std::cout << "\n";
    }
    return ok;
#endif
}

} // namespace ConsolePassword

#endif
