#include "lexer.h"
#include <algorithm>
#include <cctype>

namespace {
constexpr size_t MAX_STR_CONST = 1024;

inline bool is_cool_whitespace(char c) {
    return c == ' ' || c == '\n' || c == '\f' ||
           c == '\r' || c == '\t' || c == '\v';
}

inline std::string to_lower_ascii(const std::string& s) {
    std::string res = s;
    for (char& ch : res) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return res;
}
} // namespace

Lexer::Lexer(const std::string& filename,
             const std::string& source,
             StringPool& string_pool,
             ErrorReporter& error_reporter)
    : filename_(filename),
      source_(source),
      pool_(string_pool),
      reporter_(error_reporter) {}

std::vector<SourceBlock> Lexer::find_safe_blocks(size_t target_block_size) const {
    std::vector<SourceBlock> blocks;
    const size_t n = source_.size();
    if (n == 0) {
        return blocks;
    }

    enum class ScanState {
        NORMAL,
        LINE_COMMENT,
        BLOCK_COMMENT,
        STRING
    };

    ScanState state = ScanState::NORMAL;
    int comment_depth = 0;

    size_t i = 0;
    uint32_t line = 1;
    uint32_t col = 1;

    size_t block_start = 0;
    uint32_t block_start_line = 1;
    uint32_t block_start_col = 1;
    size_t block_idx = 0;

    while (i < n) {
        char c = source_[i];

        if (state == ScanState::NORMAL) {
            if (c == '(' && i + 1 < n && source_[i + 1] == '*') {
                state = ScanState::BLOCK_COMMENT;
                comment_depth = 1;
                i += 2;
                col += 2;
            } else if (c == '-' && i + 1 < n && source_[i + 1] == '-') {
                state = ScanState::LINE_COMMENT;
                i += 2;
                col += 2;
            } else if (c == '"') {
                state = ScanState::STRING;
                i += 1;
                col += 1;
            } else {
                // Solo cortamos en espacios en blanco a nivel raíz (depth == 0)
                if (is_cool_whitespace(c) && (i - block_start) >= target_block_size) {
                    blocks.push_back({block_idx++, block_start, i, block_start_line, block_start_col});
                    block_start = i;
                    block_start_line = line;
                    block_start_col = col;
                }

                if (c == '\n') {
                    line++;
                    col = 1;
                } else {
                    col++;
                }
                i++;
            }
        } else if (state == ScanState::LINE_COMMENT) {
            if (c == '\n') {
                state = ScanState::NORMAL;
                line++;
                col = 1;
            } else {
                col++;
            }
            i++;
        } else if (state == ScanState::BLOCK_COMMENT) {
            if (c == '(' && i + 1 < n && source_[i + 1] == '*') {
                comment_depth++;
                i += 2;
                col += 2;
            } else if (c == '*' && i + 1 < n && source_[i + 1] == ')') {
                comment_depth--;
                i += 2;
                col += 2;
                if (comment_depth == 0) {
                    state = ScanState::NORMAL;
                }
            } else if (c == '\n') {
                line++;
                col = 1;
                i++;
            } else {
                col++;
                i++;
            }
        } else if (state == ScanState::STRING) {
            if (c == '\\' && i + 1 < n) {
                if (source_[i + 1] == '\n') {
                    line++;
                    col = 1;
                } else {
                    col += 2;
                }
                i += 2;
            } else if (c == '"') {
                state = ScanState::NORMAL;
                col++;
                i++;
            } else if (c == '\n') {
                // En COOL un salto de línea sin escapar cierra con error la cadena
                state = ScanState::NORMAL;
                line++;
                col = 1;
                i++;
            } else {
                col++;
                i++;
            }
        }
    }

    if (block_start < n) {
        blocks.push_back({block_idx++, block_start, n, block_start_line, block_start_col});
    }

    return blocks;
}

TokenType Lexer::classify_word(const std::string& word, bool& is_bool, bool& bool_val) {
    is_bool = false;
    bool_val = false;

    std::string lower = to_lower_ascii(word);

    // En COOL 'true' y 'false' exigen primera letra en minúscula
    if (lower == "true") {
        if (word[0] == 't') {
            is_bool = true;
            bool_val = true;
            return TokenType::BOOL_CONST;
        }
        return TokenType::TYPEID;
    }
    if (lower == "false") {
        if (word[0] == 'f') {
            is_bool = true;
            bool_val = false;
            return TokenType::BOOL_CONST;
        }
        return TokenType::TYPEID;
    }

    // Palabras reservadas (insensibles a mayúsculas/minúsculas)
    if (lower == "class")    return TokenType::CLASS;
    if (lower == "else")     return TokenType::ELSE;
    if (lower == "fi")       return TokenType::FI;
    if (lower == "if")       return TokenType::IF;
    if (lower == "in")       return TokenType::IN;
    if (lower == "inherits") return TokenType::INHERITS;
    if (lower == "isvoid")   return TokenType::ISVOID;
    if (lower == "let")      return TokenType::LET;
    if (lower == "loop")     return TokenType::LOOP;
    if (lower == "pool")     return TokenType::POOL;
    if (lower == "then")     return TokenType::THEN;
    if (lower == "while")    return TokenType::WHILE;
    if (lower == "case")     return TokenType::CASE;
    if (lower == "esac")     return TokenType::ESAC;
    if (lower == "new")      return TokenType::NEW;
    if (lower == "of")       return TokenType::OF;
    if (lower == "not")      return TokenType::NOT;

    if (std::isupper(static_cast<unsigned char>(word[0]))) {
        return TokenType::TYPEID;
    }
    return TokenType::OBJECTID;
}

TokenBlock Lexer::tokenize_block(const SourceBlock& block) const {
    TokenBlock result;
    result.block_index = block.block_index;

    size_t i = block.start_offset;
    const size_t end = block.end_offset;
    uint32_t line = block.start_line;
    uint32_t col = block.start_col;

    while (i < end) {
        char c = source_[i];

        // 1. Espacios en blanco
        if (is_cool_whitespace(c)) {
            if (c == '\n') {
                line++;
                col = 1;
            } else {
                col++;
            }
            i++;
            continue;
        }

        // 2. Comentario de una línea: --
        if (c == '-' && i + 1 < end && source_[i + 1] == '-') {
            i += 2;
            col += 2;
            while (i < end && source_[i] != '\n') {
                i++;
                col++;
            }
            continue;
        }

        // 3. Comentario de bloque anidado: (* ... *)
        if (c == '(' && i + 1 < end && source_[i + 1] == '*') {
            uint32_t comment_line = line;
            uint32_t comment_col = col;
            int depth = 1;
            i += 2;
            col += 2;

            while (i < end && depth > 0) {
                if (source_[i] == '(' && i + 1 < end && source_[i + 1] == '*') {
                    depth++;
                    i += 2;
                    col += 2;
                } else if (source_[i] == '*' && i + 1 < end && source_[i + 1] == ')') {
                    depth--;
                    i += 2;
                    col += 2;
                } else if (source_[i] == '\n') {
                    line++;
                    col = 1;
                    i++;
                } else {
                    col++;
                    i++;
                }
            }

            if (depth > 0) {
                reporter_.report(filename_, comment_line, comment_col, "Lexical", "EOF in comment");
            }
            continue;
        }

        // 4. Cierre de comentario sin apertura: *)
        if (c == '*' && i + 1 < end && source_[i + 1] == ')') {
            reporter_.report(filename_, line, col, "Lexical", "Unmatched *)");
            i += 2;
            col += 2;
            continue;
        }

        // 5. Literales de cadena: "..."
        if (c == '"') {
            uint32_t str_line = line;
            uint32_t str_col = col;
            i++;
            col++;

            std::string buffer;
            bool has_null = false;
            bool terminated = false;

            while (i < end) {
                char sc = source_[i];
                if (sc == '"') {
                    terminated = true;
                    i++;
                    col++;
                    break;
                }
                if (sc == '\0') {
                    has_null = true;
                    i++;
                    col++;
                    continue;
                }
                if (sc == '\n') {
                    reporter_.report(filename_, line, col, "Lexical", "Unterminated string constant");
                    line++;
                    col = 1;
                    i++;
                    terminated = true; // Evita doble reporte de EOF
                    buffer.clear();
                    has_null = false;
                    break;
                }
                if (sc == '\\') {
                    if (i + 1 >= end) {
                        i++;
                        col++;
                        break;
                    }
                    char next = source_[i + 1];
                    if (next == '\0') {
                        has_null = true;
                        i += 2;
                        col += 2;
                        continue;
                    }
                    switch (next) {
                        case 'b':  buffer.push_back('\b'); col += 2; break;
                        case 't':  buffer.push_back('\t'); col += 2; break;
                        case 'n':  buffer.push_back('\n'); col += 2; break;
                        case 'f':  buffer.push_back('\f'); col += 2; break;
                        case '\n':
                            buffer.push_back('\n');
                            line++;
                            col = 1;
                            break;
                        default:
                            buffer.push_back(next);
                            col += 2;
                            break;
                    }
                    i += 2;
                } else {
                    buffer.push_back(sc);
                    i++;
                    col++;
                }
            }

            if (!terminated) {
                reporter_.report(filename_, str_line, str_col, "Lexical", "EOF in string constant");
            } else if (has_null) {
                reporter_.report(filename_, str_line, str_col, "Lexical", "String contains null character");
            } else if (buffer.size() > MAX_STR_CONST) {
                reporter_.report(filename_, str_line, str_col, "Lexical", "String constant too long");
            } else if (!buffer.empty() || source_[i - 1] == '"') {
                result.tokens.emplace_back(TokenType::STR_CONST, pool_.intern(buffer), str_line, str_col);
            }
            continue;
        }

        // 6. Literales enteros: [0-9]+
        if (std::isdigit(static_cast<unsigned char>(c))) {
            uint32_t tok_col = col;
            size_t start = i;
            while (i < end && std::isdigit(static_cast<unsigned char>(source_[i]))) {
                i++;
                col++;
            }
            Symbol sym = pool_.intern(source_.substr(start, i - start));
            result.tokens.emplace_back(TokenType::INT_CONST, sym, line, tok_col);
            continue;
        }

        // 7. Identificadores y palabras reservadas: [a-zA-Z][a-zA-Z0-9_]*
        if (std::isalpha(static_cast<unsigned char>(c))) {
            uint32_t tok_col = col;
            size_t start = i;
            while (i < end && (std::isalnum(static_cast<unsigned char>(source_[i])) || source_[i] == '_')) {
                i++;
                col++;
            }
            std::string word = source_.substr(start, i - start);
            bool is_bool = false;
            bool bool_val = false;
            TokenType type = classify_word(word, is_bool, bool_val);
            Symbol sym = pool_.intern(word);
            result.tokens.emplace_back(type, sym, line, tok_col, bool_val);
            continue;
        }

        // 8. Operadores compuestos de dos caracteres: <-, =>, <=
        if (c == '<' && i + 1 < end && source_[i + 1] == '-') {
            result.tokens.emplace_back(TokenType::ASSIGN, pool_.intern("<-"), line, col);
            i += 2;
            col += 2;
            continue;
        }
        if (c == '=' && i + 1 < end && source_[i + 1] == '>') {
            result.tokens.emplace_back(TokenType::DARROW, pool_.intern("=>"), line, col);
            i += 2;
            col += 2;
            continue;
        }
        if (c == '<' && i + 1 < end && source_[i + 1] == '=') {
            result.tokens.emplace_back(TokenType::LE, pool_.intern("<="), line, col);
            i += 2;
            col += 2;
            continue;
        }

        // 9. Operadores y delimitadores de un carácter
        TokenType single_type = TokenType::ERROR;
        switch (c) {
            case '+': single_type = TokenType::PLUS;   break;
            case '-': single_type = TokenType::MINUS;  break;
            case '*': single_type = TokenType::MULT;   break;
            case '/': single_type = TokenType::DIV;    break;
            case '~': single_type = TokenType::NEG;    break;
            case '<': single_type = TokenType::LT;     break;
            case '=': single_type = TokenType::EQ;     break;
            case '(': single_type = TokenType::LPAREN; break;
            case ')': single_type = TokenType::RPAREN; break;
            case '{': single_type = TokenType::LBRACE; break;
            case '}': single_type = TokenType::RBRACE; break;
            case ';': single_type = TokenType::SEMI;   break;
            case ':': single_type = TokenType::COLON;  break;
            case ',': single_type = TokenType::COMMA;  break;
            case '.': single_type = TokenType::DOT;    break;
            case '@': single_type = TokenType::AT;     break;
            default:  single_type = TokenType::ERROR;  break;
        }

        if (single_type != TokenType::ERROR) {
            result.tokens.emplace_back(single_type, pool_.intern(std::string(1, c)), line, col);
        } else {
            std::string msg = "Invalid character '";
            msg.push_back(c);
            msg += "'";
            reporter_.report(filename_, line, col, "Lexical", msg);
        }
        i++;
        col++;
    }

    return result;
}

std::vector<Token> Lexer::tokenize_sequential() const {
    SourceBlock full_block{0, 0, source_.size(), 1, 1};
    TokenBlock tb = tokenize_block(full_block);
    uint32_t last_line = tb.tokens.empty() ? 1 : tb.tokens.back().line;
    tb.tokens.emplace_back(TokenType::END_OF_FILE, pool_.intern("<EOF>"), last_line, 1);
    return tb.tokens;
}