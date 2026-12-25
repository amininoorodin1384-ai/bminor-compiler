#pragma once

#include "bminor/ast.hpp"
#include "bminor/diagnostic.hpp"
#include "bminor/symbol.hpp"
#include "bminor/type.hpp"

#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bminor {

    class SemanticAnalyzer {
    public:
        SemanticAnalyzer(DiagnosticEngine& diagnostics, ScopeManager& scopes);

        void analyze(AstNode& program);

        ScopeManager& scopes();

        const std::vector<SymbolPtr>& functions_without_definition() const;

        SymbolPtr symbol_at(const AstNode* node) const;
        Scope* scope_at(const AstNode* node) const;
        TypePtr type_of(const AstNode* node) const;

    private:
        void scan_declaration(const AstNode& node);
        void scan_variable_declaration(const AstNode& node);
        void scan_function(const AstNode& node, bool has_body);

        void analyze_program(AstNode& program);
        void analyze_global_declaration(AstNode& node);
        void analyze_function_body(AstNode& node);
        void analyze_block(AstNode& block, bool opens_scope);
        void analyze_statement(AstNode& node);
        void analyze_local_declaration(AstNode& node);
        void analyze_expression(AstNode& node, bool write_target = false);
        void analyze_return_statement(AstNode& node);
        void resolve_name(AstNode& node, bool write_target);
        void mark_written(const AstNode* node);
        void report_unused_variables();

        void check_declaration_initializer(AstNode& node, const TypePtr& declared);
        void check_array_literal(AstNode& literal, const TypePtr& declared);
        TypePtr check_assignment(AstNode& node);
        TypePtr check_binary(AstNode& node);
        TypePtr check_unary(AstNode& node);
        TypePtr check_postfix(AstNode& node);
        TypePtr check_index(AstNode& node);
        TypePtr check_call(AstNode& node);
        TypePtr check_array_initializer(AstNode& node);

        bool check_operand(const AstNode& node, const TypePtr& type, TypeKind expected,
                           const std::string& op);
        bool is_assignable(const TypePtr& from, const TypePtr& to) const;
        bool is_equatable(const TypePtr& type) const;

        TypePtr annotate(AstNode& node, TypePtr type);
        TypePtr type_of_child(const AstNode& node, std::size_t index) const;
        std::size_t span_length(const AstNode& node) const;
        void report_at(const AstNode& node, DiagnosticCode code, const std::string& message);

        TypePtr declared_type(const AstNode& node) const;
        std::vector<TypeParameter> build_parameters(const AstNode& node) const;
        Scope* create_function_scope(const AstNode& node, const std::string& name);
        void remember(const AstNode* node, const SymbolPtr& symbol);

        DiagnosticEngine& diagnostics_;
        ScopeManager& scopes_;
        std::vector<SymbolPtr> functions_without_definition_;
        std::unordered_map<const AstNode*, SymbolPtr> node_symbols_;
        std::unordered_map<const AstNode*, Scope*> node_scopes_;
        std::unordered_map<const AstNode*, TypePtr> node_types_;
        TypePtr current_return_type_;
        std::unordered_set<const Symbol*> reported_uninitialized_;
        TypePtr integer_type_;
        TypePtr boolean_type_;
    };

}