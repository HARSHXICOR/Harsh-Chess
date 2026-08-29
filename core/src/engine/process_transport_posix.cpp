#include "chess_coach/engine/process_transport.h"

#include <cerrno>
#include <cstring>
#include <utility>

#if defined(__unix__) || defined(__APPLE__) || defined(__ANDROID__)
#include <csignal>
#include <poll.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace chess_coach::engine {
namespace {

#if defined(__unix__) || defined(__APPLE__) || defined(__ANDROID__)
class PosixProcessTransport final : public ProcessTransport {
public:
    explicit PosixProcessTransport(std::string path) : path_(std::move(path)) {}
    ~PosixProcessTransport() override { close(); }

    bool start(std::string* error) override {
        if (running_) return true;
        if (::access(path_.c_str(), X_OK) != 0) {
            if (error) *error = "engine executable is not accessible: " + path_;
            return false;
        }
        int input_pipe[2];
        int output_pipe[2];
        if (::pipe(input_pipe) != 0) {
            if (error) *error = std::string("unable to create engine pipes: ") + std::strerror(errno);
            return false;
        }
        if (::pipe(output_pipe) != 0) {
            ::close(input_pipe[0]);
            ::close(input_pipe[1]);
            if (error) *error = std::string("unable to create engine pipes: ") + std::strerror(errno);
            return false;
        }
        pid_ = ::fork();
        if (pid_ < 0) {
            ::close(input_pipe[0]); ::close(input_pipe[1]);
            ::close(output_pipe[0]); ::close(output_pipe[1]);
            if (error) *error = std::string("unable to start engine: ") + std::strerror(errno);
            return false;
        }
        if (pid_ == 0) {
            ::dup2(input_pipe[0], STDIN_FILENO);
            ::dup2(output_pipe[1], STDOUT_FILENO);
            ::dup2(output_pipe[1], STDERR_FILENO);
            ::close(input_pipe[0]); ::close(input_pipe[1]);
            ::close(output_pipe[0]); ::close(output_pipe[1]);
            ::execl(path_.c_str(), path_.c_str(), static_cast<char*>(nullptr));
            ::_exit(127);
        }
        ::close(input_pipe[0]);
        ::close(output_pipe[1]);
        input_fd_ = input_pipe[1];
        output_fd_ = output_pipe[0];
        running_ = true;
        sigset_t blocked_signals;
        sigemptyset(&blocked_signals);
        sigaddset(&blocked_signals, SIGPIPE);
        ::pthread_sigmask(SIG_BLOCK, &blocked_signals, nullptr);
        return true;
    }

    bool write_line(const std::string& line, std::string* error) override {
        if (!running_) {
            if (error) *error = "engine process is not running";
            return false;
        }
        const std::string bytes = line + '\n';
        std::size_t written = 0;
        while (written < bytes.size()) {
            const ssize_t count = ::write(input_fd_, bytes.data() + written, bytes.size() - written);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) {
                if (error) *error = std::string("unable to write to engine: ") + std::strerror(errno);
                return false;
            }
            written += static_cast<std::size_t>(count);
        }
        return true;
    }

    std::optional<std::string> read_line(std::chrono::milliseconds timeout, std::string* error) override {
        if (auto line = buffered_line()) return line;
        if (!running_) {
            if (error) *error = "engine process is not running";
            return std::nullopt;
        }
        pollfd descriptor{output_fd_, POLLIN, 0};
        int ready;
        do { ready = ::poll(&descriptor, 1, static_cast<int>(timeout.count())); }
        while (ready < 0 && errno == EINTR);
        if (ready == 0) return std::nullopt;
        if (ready < 0) {
            if (error) *error = std::string("unable to poll engine: ") + std::strerror(errno);
            return std::nullopt;
        }
        char bytes[4096];
        const ssize_t count = ::read(output_fd_, bytes, sizeof(bytes));
        if (count <= 0) {
            running_ = false;
            if (error) *error = count == 0 ? "engine process closed its output" :
                std::string("unable to read engine output: ") + std::strerror(errno);
            return std::nullopt;
        }
        buffer_.append(bytes, static_cast<std::size_t>(count));
        return buffered_line();
    }

    bool running() const override { return running_; }

    void close() override {
        if (input_fd_ >= 0) { ::close(input_fd_); input_fd_ = -1; }
        if (output_fd_ >= 0) { ::close(output_fd_); output_fd_ = -1; }
        if (pid_ > 0) {
            int status = 0;
            if (::waitpid(pid_, &status, WNOHANG) == 0) {
                ::kill(pid_, SIGTERM);
                while (::waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
            }
            pid_ = -1;
        }
        running_ = false;
        buffer_.clear();
    }

private:
    std::optional<std::string> buffered_line() {
        const std::size_t newline = buffer_.find('\n');
        if (newline == std::string::npos) return std::nullopt;
        std::string line = buffer_.substr(0, newline);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        buffer_.erase(0, newline + 1);
        return line;
    }

    std::string path_;
    pid_t pid_{-1};
    int input_fd_{-1};
    int output_fd_{-1};
    bool running_{false};
    std::string buffer_;
};
#else
class UnsupportedProcessTransport final : public ProcessTransport {
public:
    bool start(std::string* error) override { if (error) *error = "process transport is unsupported on this platform"; return false; }
    bool write_line(const std::string&, std::string* error) override { if (error) *error = "process transport is unsupported"; return false; }
    std::optional<std::string> read_line(std::chrono::milliseconds, std::string* error) override { if (error) *error = "process transport is unsupported"; return std::nullopt; }
    bool running() const override { return false; }
    void close() override {}
};
#endif

} // namespace

std::unique_ptr<ProcessTransport> make_process_transport(std::string executable_path) {
#if defined(__unix__) || defined(__APPLE__) || defined(__ANDROID__)
    return std::make_unique<PosixProcessTransport>(std::move(executable_path));
#else
    (void)executable_path;
    return std::make_unique<UnsupportedProcessTransport>();
#endif
}

} // namespace chess_coach::engine
