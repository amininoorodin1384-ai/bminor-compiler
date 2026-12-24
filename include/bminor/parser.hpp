#pragma once

#include "bminor/ast.hpp"
#include "bminor/diagnostic.hpp"
#include "bminor/token.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace bminor {

    class Parser {
    public:
        Parser(std::vector<Token> tokens, DiagnosticEngine& diagnostics);
        AstNodePtr parse_expression();
        AstNodePtr parse_program();

    private:
        const Token& current() const;
        const Token& previous() const;
        bool at_end() const;
        bool check(TokenType type) const;
        bool check_lexeme(const std::string& lexeme) const;
        bool match_lexeme(const std::string& lexeme);
        const Token& advance();
        const Token& peek(std::size_t distance) const;
        void report(DiagnosticCode code, const std::string& message);
        void report_at(DiagnosticCode code, const SourceLocation& location,
                       std::size_t length, const std::string& message);
        bool expect_lexeme(const std::string& lexeme, const std::string& message,
                           DiagnosticCode code = DiagnosticCode::MissingClosingDelimiter);
        bool skip_invalid_tokens();
        bool looks_like_variable_declaration() const;
        void synchronize_statement();
        void synchronize_declaration();

        AstNodePtr parse_declaration();
        AstNodePtr parse_variable_declaration();
        AstNodePtr parse_function_declaration(const Token& name);
        AstNodePtr parse_block();
        AstNodePtr parse_statement();
        AstNodePtr parse_if_statement();
        AstNodePtr parse_for_statement();
        AstNodePtr parse_print_statement();
        AstNodePtr parse_return_statement();
        AstNodePtr parse_type(bool allow_array_size);
        AstNodePtr parse_atomic_type();
        AstNodePtr parse_initializer();
        AstNodePtr parse_assignment();
        AstNodePtr parse_logical_or();
        AstNodePtr parse_logical_and();
        AstNodePtr parse_comparison();
        AstNodePtr parse_additive();
        AstNodePtr parse_multiplicative();
        AstNodePtr parse_exponent();
        AstNodePtr parse_unary();
        AstNodePtr parse_postfix();
        AstNodePtr parse_primary();

        std::vector<Token> tokens_;
        std::size_t index_ = 0;
        DiagnosticEngine& diagnostics_;
        bool suppressing_reports_ = false;
    };

}
