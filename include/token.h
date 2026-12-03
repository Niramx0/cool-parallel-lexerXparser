#pragma once

#include <cstdint>
#include <string>

// Cada lexema único vive en una sola dirección de memoria dentro de StringPool,
// permitiendo comparar símbolos en O(1) con == (igual que Entry* en stringtab.h).
using Symbol = const std::string*;

enum class TokenType {
    // Palabras reservadas (insensibles a mayúsculas/minúsculas en COOL)
    CLASS,
    ELSE,
    FI,
    IF,
    IN,
    INHERITS,
    ISVOID,
    LET,
    LOOP,
    POOL,
    THEN,
    WHILE,
    CASE,
    ESAC,
    NEW,
    OF,
    NOT,

    // Identificadores y literales
    TYPEID,      // Empieza con mayúscula
    OBJECTID,    // Empieza con minúscula
    INT_CONST,
    STR_CONST,
    BOOL_CONST,  // true / false (primera letra minúscula obligatoria)

    // Operadores
    ASSIGN,      // <-
    DARROW,      // =>
    LE,          // <=
    PLUS,        // +
    MINUS,       // -
    MULT,        // *
    DIV,         // /
    NEG,         // ~
    LT,          // <
    EQ,          // =

    // Delimitadores y puntuación
    LPAREN,      // (
    RPAREN,      // )
    LBRACE,      // {
    RBRACE,      // }
    SEMI,        // ;
    COLON,       // :
    COMMA,       // ,
    DOT,         // .
    AT,          // @

    // Control y diagnóstico
    ERROR,
    END_OF_FILE
};

struct Token {
    TokenType type;
    Symbol lexeme;     // Cadena internada (o descripción del error si type == ERROR)
    bool bool_val;     // Valor booleano cuando type == BOOL_CONST
    uint32_t line;
    uint32_t column;

    Token(TokenType t, Symbol lex, uint32_t ln, uint32_t col, bool bval = false)
        : type(t), lexeme(lex), bool_val(bval), line(ln), column(col) {}
};

inline const char* token_type_name(TokenType type) {
    switch (type) {
        case TokenType::CLASS:       return "CLASS";
        case TokenType::ELSE:        return "ELSE";
        case TokenType::FI:          return "FI";
        case TokenType::IF:          return "IF";
        case TokenType::IN:          return "IN";
        case TokenType::INHERITS:    return "INHERITS";
        case TokenType::ISVOID:      return "ISVOID";
        case TokenType::LET:         return "LET";
        case TokenType::LOOP:        return "LOOP";
        case TokenType::POOL:        return "POOL";
        case TokenType::THEN:        return "THEN";
        case TokenType::WHILE:       return "WHILE";
        case TokenType::CASE:        return "CASE";
        case TokenType::ESAC:        return "ESAC";
        case TokenType::NEW:         return "NEW";
        case TokenType::OF:          return "OF";
        case TokenType::NOT:         return "NOT";
        case TokenType::TYPEID:      return "TYPEID";
        case TokenType::OBJECTID:    return "OBJECTID";
        case TokenType::INT_CONST:   return "INT_CONST";
        case TokenType::STR_CONST:   return "STR_CONST";
        case TokenType::BOOL_CONST:  return "BOOL_CONST";
        case TokenType::ASSIGN:      return "ASSIGN";
        case TokenType::DARROW:      return "DARROW";
        case TokenType::LE:          return "LE";
        case TokenType::PLUS:        return "PLUS";
        case TokenType::MINUS:       return "MINUS";
        case TokenType::MULT:        return "MULT";
        case TokenType::DIV:         return "DIV";
        case TokenType::NEG:         return "NEG";
        case TokenType::LT:          return "LT";
        case TokenType::EQ:          return "EQ";
        case TokenType::LPAREN:      return "LPAREN";
        case TokenType::RPAREN:      return "RPAREN";
        case TokenType::LBRACE:      return "LBRACE";
        case TokenType::RBRACE:      return "RBRACE";
        case TokenType::SEMI:        return "SEMI";
        case TokenType::COLON:       return "COLON";
        case TokenType::COMMA:       return "COMMA";
        case TokenType::DOT:         return "DOT";
        case TokenType::AT:          return "AT";
        case TokenType::ERROR:       return "ERROR";
        case TokenType::END_OF_FILE: return "EOF";
        default:                     return "UNKNOWN";
    }
}