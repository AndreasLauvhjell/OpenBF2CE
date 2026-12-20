// [TEMP] [CHOSEN, not recovered] Independent, content-free replay blocks.
#pragma once
#if !defined(_WIN32)
#include <cerrno>
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace retail_seam {
struct FixtureBlock { const char* name; void (*run)(); };

// --block N runs just that block in this process, without a sandbox launcher or
// engine startup. Callers must restrict these blocks to content-free replay.
template<class Count>
inline int runFixtureBlocks(int argc, char** argv, const char* label,
                            std::initializer_list<FixtureBlock> blocks,
                            Count& checks, Count& failures)
{
    const auto run = [&](unsigned index) {
        checks = failures = 0;
        std::fesetround(FE_TONEAREST);
        (blocks.begin() + index)->run();
        std::printf("%s block %u: %u checks, %u failures\n", label, index,
                    static_cast<unsigned>(checks), static_cast<unsigned>(failures));
        std::fflush(nullptr);
        return failures ? 1 : 0;
    };
    if (argc == 2 && std::strcmp(argv[1], "--list") == 0) {
        unsigned index = 0;
        for (const auto& block : blocks) std::printf("%u %s\n", index++, block.name);
        return 0;
    }
    if (argc != 1) {
        char* end = nullptr;
        const unsigned long index = argc == 3 ? std::strtoul(argv[2], &end, 10) : 0;
        if (argc != 3 || std::strcmp(argv[1], "--block") || !end || end == argv[2] ||
            *end || index >= blocks.size()) {
            std::fprintf(stderr, "usage: %s [--list | --block N]\n", argv[0]);
            return 2;
        }
        return run(static_cast<unsigned>(index));
    }
    unsigned failed = 0, index = 0;
    for (const auto& block : blocks) {
        int output[2];
        if (pipe(output)) { std::perror("fixture pipe"); return 2; }
        std::fflush(nullptr);
        const pid_t child = fork();
        if (!child) {
            close(output[0]);
            if (dup2(output[1], STDOUT_FILENO) < 0 || dup2(output[1], STDERR_FILENO) < 0)
                _exit(2);
            close(output[1]);
            std::setvbuf(stdout, nullptr, _IONBF, 0);
            std::setvbuf(stderr, nullptr, _IONBF, 0);
            _exit(run(index));
        }
        close(output[1]);
        std::string captured;
        char buffer[4096];
        bool readFailed = false;
        for (;;) {
            const ssize_t count = read(output[0], buffer, sizeof buffer);
            if (count > 0) captured.append(buffer, static_cast<std::size_t>(count));
            else if (!count) break;
            else if (errno != EINTR) { std::perror("fixture read"); readFailed = true; break; }
        }
        close(output[0]);
        int status = 0;
        pid_t waited = -1;
        if (child > 0) do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
        const bool passed = !readFailed && child > 0 && waited == child && WIFEXITED(status) &&
                            WEXITSTATUS(status) == 0;
        if (!passed) {
            ++failed;
            std::fprintf(stderr, "%s block %u (%s): ", label, index, block.name);
            if (child < 0) std::fprintf(stderr, "fork failed: %s\n", std::strerror(errno));
            else if (waited != child) std::fprintf(stderr, "waitpid failed: %s\n", std::strerror(errno));
            else if (WIFSIGNALED(status)) std::fprintf(stderr, "signal %d (%s)\n", WTERMSIG(status), ::strsignal(WTERMSIG(status)));
            else if (WIFEXITED(status)) std::fprintf(stderr, "exit status %d\n", WEXITSTATUS(status));
            else std::fprintf(stderr, "wait status 0x%x\n", status);
            if (captured.empty()) std::fputs("captured output: <empty>\n", stderr);
            else std::fputs("captured output:\n", stderr);
        }
        if (!captured.empty()) std::fwrite(captured.data(), 1, captured.size(), passed ? stdout : stderr);
        ++index;
    }
    std::printf("%s: %u independent blocks, %u failures\n", label, index, failed);
    return failed ? 1 : 0;
}
}
#endif
