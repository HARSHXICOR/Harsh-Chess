#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace chess_coach::engine {

class ProcessTransport {
public:
    virtual ~ProcessTransport() = default;
    virtual bool start(std::string* error = nullptr) = 0;
    virtual bool write_line(const std::string& line, std::string* error = nullptr) = 0;
    // nullopt with an empty error means the timeout elapsed without a complete line.
    virtual std::optional<std::string> read_line(std::chrono::milliseconds timeout,
                                                 std::string* error = nullptr) = 0;
    virtual bool running() const = 0;
    virtual void close() = 0;
};

std::unique_ptr<ProcessTransport> make_process_transport(std::string executable_path);

} // namespace chess_coach::engine
