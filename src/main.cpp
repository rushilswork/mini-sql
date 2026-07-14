#include "executor/Executor.h"
#include "parser/Lexer.h"
#include "parser/Parser.h"
#include <iostream>
#include <string>
#include <iomanip>

static void printResult(const ExecResult& r) {
    if (!r.ok) {
        std::cerr << "Error: " << r.message << "\n";
        return;
    }
    if (!r.columns.empty()) {
        // Print header
        for (size_t i = 0; i < r.columns.size(); ++i) {
            if (i) std::cout << " | ";
            std::cout << std::left << std::setw(16) << r.columns[i];
        }
        std::cout << "\n" << std::string(r.columns.size() * 19, '-') << "\n";
        for (const auto& row : r.rows) {
            for (size_t i = 0; i < row.size(); ++i) {
                if (i) std::cout << " | ";
                std::cout << std::left << std::setw(16) << row[i];
            }
            std::cout << "\n";
        }
    }
    std::cout << r.message << "\n";
}

int main(int argc, char* argv[]) {
    std::string db_dir = (argc > 1) ? argv[1] : "./mydb";
    Executor executor(db_dir);
    executor.recover();

    std::cout << "mini-sql — database directory: " << db_dir << "\n";
    std::cout << "Type SQL statements or .help / .tables / .quit\n\n";

    std::string line, buf;
    while (true) {
        std::cout << (buf.empty() ? "sql> " : "   > ");
        if (!std::getline(std::cin, line)) break;

        if (line == ".quit" || line == ".exit") break;
        if (line == ".help") {
            std::cout << "  CREATE TABLE t (col type [PRIMARY KEY], ...)\n"
                      << "  INSERT INTO t VALUES (v1, v2, ...)\n"
                      << "  SELECT [* | col,...] FROM t [WHERE col op val]\n"
                      << "  UPDATE t SET col = val [WHERE col op val]\n"
                      << "  DELETE FROM t [WHERE col op val]\n"
                      << "  BEGIN | COMMIT | ROLLBACK\n"
                      << "  DROP TABLE t\n"
                      << "  .tables  .help  .quit\n";
            continue;
        }
        if (line == ".tables") {
            for (const auto& name : executor.getTableNames())
                std::cout << "  " << name << "\n";
            continue;
        }

        buf += line + " ";
        // Execute on semicolon or if line ends a complete statement
        if (line.find(';') == std::string::npos &&
            line.back() != ')' && !line.empty()) {
            continue;  // wait for more input
        }

        try {
            Lexer lexer(buf);
            auto tokens = lexer.tokenize();
            Parser parser(std::move(tokens));
            auto stmts = parser.parseAll();
            for (const auto& s : stmts) {
                auto res = executor.execute(s);
                printResult(res);
            }
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << "\n";
        }
        buf.clear();
    }
    return 0;
}
