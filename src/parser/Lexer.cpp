#include "parser/Lexer.h"
#include <cctype>
#include <stdexcept>
#include <unordered_map>
#include <algorithm>

static const std::unordered_map<std::string, TokenType> KEYWORDS = {
    {"CREATE",   TokenType::CREATE},   {"TABLE",    TokenType::TABLE},
    {"DROP",     TokenType::DROP},     {"INSERT",   TokenType::INSERT},
    {"INTO",     TokenType::INTO},     {"VALUES",   TokenType::VALUES},
    {"SELECT",   TokenType::SELECT},   {"FROM",     TokenType::FROM},
    {"WHERE",    TokenType::WHERE},    {"UPDATE",   TokenType::UPDATE},
    {"SET",      TokenType::SET},      {"DELETE",   TokenType::DELETE},
    {"BEGIN",    TokenType::BEGIN},    {"COMMIT",   TokenType::COMMIT},
    {"ROLLBACK", TokenType::ROLLBACK}, {"AND",      TokenType::AND},
    {"OR",       TokenType::OR},       {"NOT",      TokenType::NOT},
    {"IS",       TokenType::IS},       {"NULL",     TokenType::NULL_KW},
    {"INT",      TokenType::INT},      {"INTEGER",  TokenType::INT},
    {"FLOAT",    TokenType::FLOAT},    {"REAL",     TokenType::FLOAT},
    {"TEXT",     TokenType::TEXT},     {"VARCHAR",  TokenType::TEXT},
};

Lexer::Lexer(const std::string& input) : src_(input) {}

char Lexer::peek() const {
    return pos_ < src_.size() ? src_[pos_] : '\0';
}
char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') ++line_;
    return c;
}
bool Lexer::match(char c) {
    if (peek() == c) { advance(); return true; }
    return false;
}
void Lexer::skipWhitespace() {
    while (pos_ < src_.size()) {
        char c = peek();
        if (c == '-' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '-') {
            while (pos_ < src_.size() && src_[pos_] != '\n') ++pos_;
        } else if (std::isspace(c)) {
            advance();
        } else break;
    }
}

Token Lexer::readString() {
    std::string s;
    while (pos_ < src_.size() && src_[pos_] != '\'') {
        if (src_[pos_] == '\\' && pos_ + 1 < src_.size()) { ++pos_; }
        s += advance();
    }
    if (pos_ < src_.size()) advance();  // consume closing '
    return {TokenType::STR_LIT, s, line_};
}

Token Lexer::readNumber() {
    std::string s;
    bool is_float = false;
    while (pos_ < src_.size() && (std::isdigit(src_[pos_]) || src_[pos_] == '.')) {
        if (src_[pos_] == '.') is_float = true;
        s += advance();
    }
    return {is_float ? TokenType::FLOAT_LIT : TokenType::INT_LIT, s, line_};
}

Token Lexer::readIdent() {
    std::string s;
    while (pos_ < src_.size() && (std::isalnum(src_[pos_]) || src_[pos_] == '_'))
        s += advance();
    std::string up = s;
    for (auto& c : up) c = static_cast<char>(toupper(c));
    auto it = KEYWORDS.find(up);
    if (it != KEYWORDS.end()) return {it->second, s, line_};
    return {TokenType::IDENT, s, line_};
}

TokenType Lexer::keyword(const std::string& s) {
    auto it = KEYWORDS.find(s);
    return it == KEYWORDS.end() ? TokenType::IDENT : it->second;
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (true) {
        skipWhitespace();
        if (pos_ >= src_.size()) { tokens.push_back({TokenType::END_OF_FILE, "", line_}); break; }
        char c = advance();
        switch (c) {
            case '(':  tokens.push_back({TokenType::LPAREN,    "(", line_}); break;
            case ')':  tokens.push_back({TokenType::RPAREN,    ")", line_}); break;
            case ',':  tokens.push_back({TokenType::COMMA,     ",", line_}); break;
            case ';':  tokens.push_back({TokenType::SEMICOLON, ";", line_}); break;
            case '*':  tokens.push_back({TokenType::STAR,      "*", line_}); break;
            case '.':  tokens.push_back({TokenType::DOT,       ".", line_}); break;
            case '=':  tokens.push_back({TokenType::EQ,        "=", line_}); break;
            case '<':  tokens.push_back(match('=') ? Token{TokenType::LEQ, "<=", line_}
                                                   : Token{TokenType::LT,  "<",  line_}); break;
            case '>':  tokens.push_back(match('=') ? Token{TokenType::GEQ, ">=", line_}
                                                   : Token{TokenType::GT,  ">",  line_}); break;
            case '!':  if (match('=')) tokens.push_back({TokenType::NEQ, "!=", line_});
                       else { tokens.push_back({TokenType::UNKNOWN, "!", line_}); } break;
            case '\'': tokens.push_back(readString()); break;
            default:
                if (std::isdigit(c) || (c == '-' && std::isdigit(peek()))) {
                    --pos_;
                    tokens.push_back(readNumber());
                } else if (std::isalpha(c) || c == '_') {
                    --pos_;
                    tokens.push_back(readIdent());
                } else {
                    tokens.push_back({TokenType::UNKNOWN, std::string(1, c), line_});
                }
        }
    }
    return tokens;
}
