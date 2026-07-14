#include "parser/Parser.h"
#include <stdexcept>
#include <unordered_map>

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

Token& Parser::peek() { return tokens_[pos_]; }
Token& Parser::advance() { return tokens_[pos_++]; }
bool   Parser::check(TokenType t) const { return tokens_[pos_].type == t; }
bool   Parser::match(TokenType t) {
    if (check(t)) { ++pos_; return true; }
    return false;
}
Token& Parser::expect(TokenType t, const std::string& msg) {
    if (!check(t)) throw ParseError(msg + ", got '" + peek().value + "'");
    return advance();
}

std::vector<Stmt> Parser::parseAll() {
    std::vector<Stmt> stmts;
    while (!check(TokenType::END_OF_FILE)) {
        stmts.push_back(parseStatement());
        match(TokenType::SEMICOLON);
    }
    return stmts;
}

Stmt Parser::parseStatement() {
    TokenType t = peek().type;
    if      (t == TokenType::CREATE)   return parseCreate();
    else if (t == TokenType::DROP)     return parseDrop();
    else if (t == TokenType::INSERT)   return parseInsert();
    else if (t == TokenType::SELECT)   return parseSelect();
    else if (t == TokenType::UPDATE)   return parseUpdate();
    else if (t == TokenType::DELETE)   return parseDelete();
    else if (t == TokenType::BEGIN)    { advance(); return BeginStmt{}; }
    else if (t == TokenType::COMMIT)   { advance(); return CommitStmt{}; }
    else if (t == TokenType::ROLLBACK) { advance(); return RollbackStmt{}; }
    else throw ParseError("Unknown statement starting with '" + peek().value + "'");
}

CreateTableStmt Parser::parseCreate() {
    advance();  // CREATE
    expect(TokenType::TABLE, "Expected TABLE");
    std::string name = expect(TokenType::IDENT, "Expected table name").value;
    expect(TokenType::LPAREN, "Expected '('");

    CreateTableStmt stmt;
    stmt.table = name;
    do {
        stmt.columns.push_back(parseColDef());
    } while (match(TokenType::COMMA));

    expect(TokenType::RPAREN, "Expected ')'");
    return stmt;
}

ColDef Parser::parseColDef() {
    ColDef col;
    col.name = expect(TokenType::IDENT, "Expected column name").value;
    TokenType tt = peek().type;
    if (tt == TokenType::INT)   { col.type = "INT";   advance(); }
    else if (tt == TokenType::FLOAT) { col.type = "FLOAT"; advance(); }
    else if (tt == TokenType::TEXT)  {
        col.type = "TEXT"; advance();
        // Optionally consume (n) for VARCHAR(n) — we ignore n
        if (match(TokenType::LPAREN)) {
            advance(); // n
            expect(TokenType::RPAREN, "Expected ')'");
        }
    } else throw ParseError("Expected column type");

    // Optional PRIMARY KEY
    if (check(TokenType::IDENT) && peek().value == "PRIMARY") {
        advance();
        if (check(TokenType::IDENT) && peek().value == "KEY") {
            advance();
            col.primary_key = true;
        }
    }
    return col;
}

DropTableStmt Parser::parseDrop() {
    advance();  // DROP
    expect(TokenType::TABLE, "Expected TABLE");
    return { expect(TokenType::IDENT, "Expected table name").value };
}

InsertStmt Parser::parseInsert() {
    advance();  // INSERT
    expect(TokenType::INTO, "Expected INTO");
    std::string tbl = expect(TokenType::IDENT, "Expected table name").value;
    expect(TokenType::VALUES, "Expected VALUES");
    expect(TokenType::LPAREN, "Expected '('");

    InsertStmt stmt;
    stmt.table = tbl;
    do {
        // Accept int, float, string literals, or NULL
        TokenType vt = peek().type;
        if (vt == TokenType::INT_LIT || vt == TokenType::FLOAT_LIT ||
            vt == TokenType::STR_LIT || vt == TokenType::NULL_KW) {
            stmt.values.push_back(advance().value);
        } else {
            throw ParseError("Expected value literal, got '" + peek().value + "'");
        }
    } while (match(TokenType::COMMA));

    expect(TokenType::RPAREN, "Expected ')'");
    return stmt;
}

SelectStmt Parser::parseSelect() {
    advance();  // SELECT
    SelectStmt stmt;

    if (match(TokenType::STAR)) {
        // SELECT *
    } else {
        do {
            stmt.cols.push_back(expect(TokenType::IDENT, "Expected column name").value);
        } while (match(TokenType::COMMA));
    }

    expect(TokenType::FROM, "Expected FROM");
    stmt.table = expect(TokenType::IDENT, "Expected table name").value;
    stmt.where = parseWhere();
    return stmt;
}

UpdateStmt Parser::parseUpdate() {
    advance();  // UPDATE
    std::string tbl = expect(TokenType::IDENT, "Expected table name").value;
    expect(TokenType::SET, "Expected SET");
    std::string col = expect(TokenType::IDENT, "Expected column name").value;
    expect(TokenType::EQ, "Expected '='");
    std::string val = advance().value;  // literal
    UpdateStmt stmt{tbl, col, val, parseWhere()};
    return stmt;
}

DeleteStmt Parser::parseDelete() {
    advance();  // DELETE
    expect(TokenType::FROM, "Expected FROM");
    std::string tbl = expect(TokenType::IDENT, "Expected table name").value;
    return {tbl, parseWhere()};
}

std::optional<Condition> Parser::parseWhere() {
    if (!match(TokenType::WHERE)) return std::nullopt;
    Condition cond;
    cond.col = expect(TokenType::IDENT, "Expected column name").value;
    static const std::unordered_map<TokenType, OpType> OPS = {
        {TokenType::EQ,  OpType::EQ},  {TokenType::NEQ, OpType::NEQ},
        {TokenType::LT,  OpType::LT},  {TokenType::GT,  OpType::GT},
        {TokenType::LEQ, OpType::LEQ}, {TokenType::GEQ, OpType::GEQ},
    };
    auto it = OPS.find(peek().type);
    if (it == OPS.end()) throw ParseError("Expected comparison operator");
    cond.op = it->second;
    advance();
    cond.val = advance().value;
    return cond;
}
