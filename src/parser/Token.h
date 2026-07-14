#pragma once
#include <string>

enum class TokenType {
    // Literals
    INT_LIT, FLOAT_LIT, STR_LIT, IDENT,
    // Keywords
    CREATE, TABLE, DROP, INSERT, INTO, VALUES,
    SELECT, FROM, WHERE, UPDATE, SET, DELETE,
    BEGIN, COMMIT, ROLLBACK,
    INT, FLOAT, TEXT,
    AND, OR, NOT, IS, NULL_KW,
    // Symbols
    LPAREN, RPAREN, COMMA, SEMICOLON, STAR,
    EQ, NEQ, LT, GT, LEQ, GEQ,
    DOT,
    // Meta
    END_OF_FILE, UNKNOWN
};

struct Token {
    TokenType   type;
    std::string value;
    int         line = 1;
};
