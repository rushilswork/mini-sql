#pragma once
#include "Token.h"
#include <string>
#include <vector>

class Lexer {
public:
    explicit Lexer(const std::string& input);
    std::vector<Token> tokenize();

private:
    std::string src_;
    size_t      pos_  = 0;
    int         line_ = 1;

    char peek() const;
    char advance();
    bool match(char c);
    void skipWhitespace();
    Token readString();
    Token readNumber();
    Token readIdent();
    static TokenType keyword(const std::string& s);
};
