#include "bminor/semantic.hpp"

#include <utility>

namespace bminor {

    SemanticAnalyzer::SemanticAnalyzer(DiagnosticEngine& diagnostics, ScopeManager& scopes)
        : diagnostics_(diagnostics), scopes_(scopes) {}

    void SemanticAnalyzer::analyze(const AstNode& program) {
        for (const AstNodePtr& child : program.children) {
            if (child) {
                scan_declaration(*child);
            }
        }

        functions_without_definition_.clear();
        if (scopes_.global_scope() != nullptr) {
            for (const auto& entry : scopes_.global_scope()->symbols()) {
                const SymbolPtr& symbol = entry.second;
                if (symbol && symbol->kind == SymbolKind::Function && !symbol->has_body) {
                    functions_without_definition_.push_back(symbol);
                }
            }
        }
    }

    void SemanticAnalyzer::scan_declaration(const AstNode& node) {
        switch (node.kind) {
            case AstKind::VariableDeclaration:
                scan_variable_declaration(node);
                break;
            case AstKind::FunctionPrototype:
                scan_function(node, false);
                break;
            case AstKind::FunctionDeclaration:
                scan_function(node, true);
                break;
            default:
                break;
        }
    }

    void SemanticAnalyzer::scan_variable_declaration(const AstNode& node) {
        if (node.children.empty() || !node.children.front()) {
            return;
        }
        TypePtr type = type_from_ast(*node.children.front());
        const SymbolPtr symbol = scopes_.bind(node.value, SymbolKind::Variable,
                                              std::move(type), node.location);
        if (symbol && node.children.size() > 1 && node.children[1]) {
            symbol->is_initialized = true;
        }
    }

    void SemanticAnalyzer::scan_function(const AstNode& node, bool has_body) {
        if (node.children.empty() || !node.children.front()) {
            return;
        }

        TypePtr function_type = make_function_type(declared_type(node), build_parameters(node));
        const std::size_t length = node.value.empty() ? 1 : node.value.size();

        SymbolPtr symbol = scopes_.lookup_current(node.value);
        if (!symbol) {
            symbol = scopes_.bind(node.value, SymbolKind::Function, function_type,
                                  node.location, has_body);
        } else if (symbol->kind != SymbolKind::Function) {
            diagnostics_.report(DiagnosticCode::DuplicateDeclaration, node.location, length,
                                "'" + node.value + "' is already declared as a "
                                    + symbol_kind_name(symbol->kind));
            return;
        } else if (!symbol->type || !function_type ||
                   !types_equal(*symbol->type, *function_type)) {
            diagnostics_.report(DiagnosticCode::IncompatibleFunctionRedefinition, node.location,
                                length,
                                "redefinition of '" + node.value + "' does not match '"
                                    + (symbol->type ? signature_to_string(*symbol->type)
                                                    : std::string("unknown"))
                                    + "'");
            return;
        } else if (symbol->has_body && has_body) {
            diagnostics_.report(DiagnosticCode::DuplicateDeclaration, node.location, length,
                                "redefinition of function '" + node.value + "'");
            return;
        } else if (has_body) {
            symbol->has_body = true;
        }

        if (!symbol) {
            return;
        }
        symbol->inner_scope = create_function_scope(node, node.value);
    }

    TypePtr SemanticAnalyzer::declared_type(const AstNode& node) const {
        if (node.children.empty() || !node.children.front()) {
            return make_unknown_type();
        }
        return type_from_ast(*node.children.front());
    }

    std::vector<TypeParameter> SemanticAnalyzer::build_parameters(const AstNode& node) const {
        std::vector<TypeParameter> parameters;
        for (const AstNodePtr& child : node.children) {
            if (!child || child->kind != AstKind::Parameter) {
                continue;
            }
            TypeParameter parameter;
            parameter.name = child->value;
            parameter.type = declared_type(*child);
            parameter.location = child->location;
            parameters.push_back(std::move(parameter));
        }
        return parameters;
    }

    Scope* SemanticAnalyzer::create_function_scope(const AstNode& node, const std::string& name) {
        scopes_.enter_scope(ScopeKind::Function, node.location, name);
        Scope* scope = scopes_.current();

        for (const AstNodePtr& child : node.children) {
            if (!child || child->kind != AstKind::Parameter) {
                continue;
            }
            const SymbolPtr parameter = scopes_.bind(child->value, SymbolKind::Parameter,
                                                     declared_type(*child), child->location);
            if (parameter) {
                parameter->is_initialized = true;
            }
        }

        scopes_.leave_scope();
        return scope;
    }

    ScopeManager& SemanticAnalyzer::scopes() {
        return scopes_;
    }

    const std::vector<SymbolPtr>& SemanticAnalyzer::functions_without_definition() const {
        return functions_without_definition_;
    }

}