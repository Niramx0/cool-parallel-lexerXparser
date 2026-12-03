#pragma once

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

struct CompilerError {
    std::string filename;
    uint32_t line;
    uint32_t column;
    std::string phase;   // "Lexical" o "Syntax"
    std::string message;
};

class ErrorReporter {
public:
    ErrorReporter() = default;

    void report(const std::string& filename,
                uint32_t line,
                uint32_t column,
                const std::string& phase,
                const std::string& message) {
        std::lock_guard<std::mutex> lock(mutex_);
        errors_.push_back({filename, line, column, phase, message});
    }

    bool has_errors() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return !errors_.empty();
    }

    size_t count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return errors_.size();
    }

    // Ordena por archivo, línea y columna para garantizar salida determinista
    void print_all(std::ostream& out = std::cerr) {
        std::lock_guard<std::mutex> lock(mutex_);
        std::sort(errors_.begin(), errors_.end(),
                  [](const CompilerError& a, const CompilerError& b) {
                      if (a.filename != b.filename) return a.filename < b.filename;
                      if (a.line != b.line) return a.line < b.line;
                      return a.column < b.column;
                  });

        for (const auto& err : errors_) {
            out << "\"" << err.filename << "\", line " << err.line
                << ":" << err.column << ": [" << err.phase << " error] "
                << err.message << "\n";
        }
    }

private:
    mutable std::mutex mutex_;
    std::vector<CompilerError> errors_;
};