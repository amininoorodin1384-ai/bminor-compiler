#pragma once

#include "bminor/ast.hpp"
#include "bminor/diagnostic.hpp"
#include "bminor/symbol.hpp"
#include "bminor/type.hpp"

#include <vector>

namespace bminor {

    class SemanticAnalyzer {
    public:
        SemanticAnalyzer(DiagnosticEngine& diagnostics, ScopeManager& scopes);

        void analyze(const AstNode& program);

        ScopeManager& scopes();

        const std::vector<SymbolPtr>& functions_without_definition() const;

    private:
        void scan_declaration(const AstNode& node);
        void scan_variable_declaration(const AstNode& node);
        void scan_function(const AstNode& node, bool has_body);

        TypePtr declared_type(const AstNode& node) const;
        std::vector<TypeParameter> build_parameters(const AstNode& node) const;
        Scope* create_function_scope(const AstNode& node, const std::string& name);

        DiagnosticEngine& diagnostics_;
        ScopeManager& scopes_;
        std::vector<SymbolPtr> functions_without_definition_;
    };

}