#pragma once

#include "error_reporter.h"
#include "string_pool.h"
#include "token.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct SourceBlock {
    size_t block_index;
    size_t start_offset;
    size_t end_offset;
    uint32_t start_line;
    uint32_t start_col;
};

struct TokenBlock {
    size_t block_index;
    std::vector<Token> tokens;
};

class Lexer {
public:
    Lexer(const std::string& filename,
          const std::string& source,
          StringPool& string_pool,
          ErrorReporter& error_reporter);

    // Divide el código fuente en bloques seguros (fuera de strings y comentarios anidados)
    std::vector<SourceBlock> find_safe_blocks(size_t target_block_size = 4096) const;

    // Tokeniza un bloque individual de forma thread-safe
    TokenBlock tokenize_block(const SourceBlock& block) const;

    // Ejecución secuencial completa (útil como línea base para benchmarking)
    std::vector<Token> tokenize_sequential() const;

private:
    std::string filename_;
    const std::string& source_;
    StringPool& pool_;
    ErrorReporter& reporter_;

    static TokenType classify_word(const std::string& word, bool& is_bool, bool& bool_val);
};