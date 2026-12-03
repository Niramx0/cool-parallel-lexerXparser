#pragma once

#include "ast.h"
#include "error_reporter.h"
#include "string_pool.h"
#include "thread_pool.h"
#include "token.h"
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

struct ClassTokenSlice {
    size_t class_index;
    size_t start_idx; // Índice inclusivo en el vector de tokens
    size_t end_idx;   // Índice exclusivo en el vector de tokens
};

class Parser {
public:
    Parser(const std::string& filename,
           const std::vector<Token>& tokens,
           StringPool& string_pool,
           ErrorReporter& error_reporter);

    // Segmenta el flujo de tokens en rangos independientes por clase
    std::vector<ClassTokenSlice> segment_classes() const;

    // Parsea una sola clase a partir de su rango de tokens (thread-safe)
    ClassPtr parse_class_slice(const ClassTokenSlice& slice) const;

    // Ejecución secuencial completa (línea base para benchmarking)
    std::unique_ptr<ProgramNode> parse_sequential() const;

    // Ejecución paralela distribuyendo cada clase en el ThreadPool
    std::unique_ptr<ProgramNode> parse_parallel(ThreadPool& pool) const;

private:
    std::string filename_;
    const std::vector<Token>& tokens_;
    StringPool& pool_;
    ErrorReporter& reporter_;
};