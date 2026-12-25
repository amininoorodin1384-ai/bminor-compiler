#pragma once

#include "bminor/ast.hpp"
#include "bminor/diagnostic.hpp"
#include "bminor/symbol.hpp"
#include "bminor/type.hpp"

#include <unordered_map>
#include <vector>

namespace bminor {

    class SemanticAnalyzer {
    public:
        SemanticAnalyzer(DiagnosticEngine& diagnostics, ScopeManager& scopes);

        void analyze(const AstNode& program);

        ScopeManager& scopes();

        const std::vector<SymbolPtr>& functions_without_definition() const;

        SymbolPtr symbol_at(const AstNode* node) const;
        Scope* scope_at(const AstNode* node) const;

    private:
        void scan_declaration(const AstNode& node);
        void scan_variable_declaration(const AstNode& node);
        void scan_function(const AstNode& node, bool has_body);

        void resolve_program(const AstNode& program);
        void resolve_global_initializer(const AstNode& node);
        void resolve_function_body(const AstNode& node);
        void resolve_block(const AstNode& block, bool opens_scope);
        void resolve_statement(const AstNode& node);
        void resolve_local_declaration(const AstNode& node);
        void resolve_expression(const AstNode& node);
        void resolve_name(const AstNode& node);

        TypePtr declared_type(const AstNode& node) const;
        std::vector<TypeParameter> build_parameters(const AstNode& node) const;
        Scope* create_function_scope(const AstNode& node, const std::string& name);

        void remember(const AstNode* node, const SymbolPtr& symbol);

        DiagnosticEngine& diagnostics_;
        ScopeManager& scopes_;
        std::vector<SymbolPtr> functions_without_definition_;
        std::unordered_map<const AstNode*, SymbolPtr> node_symbols_;
        std::unordered_map<const AstNode*, Scope*> node_scopes_;
    };

}