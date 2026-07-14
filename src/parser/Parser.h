#pragma once
#include "Token.h"
#include "Ast.h"
#include <vector>
#include <stdexcept>

class ParseError : public std::runtime_error {
public:
    explicit ParseError(const std::string& msg) : std::runtime_error(msg) {}
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    std::vector<Stmt> parseAll();

private:
    std::vector<Token> tokens_;
    size_t             pos_ = 0;

    Token& peek();
    Token& advance();
    bool   check(TokenType t) const;
    bool   match(TokenType t);
    Token& expect(TokenType t, const std::string& msg);

    Stmt parseStatement();
    CreateTableStmt parseCreate();
    DropTableStmt   parseDrop();
    InsertStmt      parseInsert();
    SelectStmt      parseSelect();
    UpdateStmt      parseUpdate();
    DeleteStmt      parseDelete();
    std::optional<Condition> parseWhere();
    ColDef parseColDef();
};
