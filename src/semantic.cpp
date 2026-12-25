#include "bminor/semantic.hpp"

#include <utility>

namespace bminor {

    SemanticAnalyzer::SemanticAnalyzer(DiagnosticEngine& diagnostics, ScopeManager& scopes)
        : diagnostics_(diagnostics), scopes_(scopes) {}

    void SemanticAnalyzer::analyze(const AstNode& program) {
        node_symbols_.clear();
        node_scopes_.clear();

        for (const AstNodePtr& child : program.children) {
            if (child) {
                scan_declaration(*child);
            }
        }

        resolve_program(program);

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

    void SemanticAnalyzer::resolve_program(const AstNode& program) {
        for (const AstNodePtr& child : program.children) {
            if (!child) {
                continue;
            }
            if (child->kind == AstKind::VariableDeclaration) {
                resolve_global_initializer(*child);
            } else if (child->kind == AstKind::FunctionDeclaration) {
                resolve_function_body(*child);
            }
        }
    }

    void SemanticAnalyzer::resolve_global_initializer(const AstNode& node) {
        if (node.children.size() < 2 || !node.children[1]) {
            return;
        }
        resolve_expression(*node.children[1]);
    }

    void SemanticAnalyzer::resolve_function_body(const AstNode& node) {
        const SymbolPtr symbol = scopes_.lookup_current(node.value);
        if (!symbol || symbol->kind != SymbolKind::Function || !symbol->has_body ||
            symbol->inner_scope == nullptr || node.children.empty()) {
            return;
        }
        const AstNode& body = *node.children.back();
        if (body.kind != AstKind::BlockStatement) {
            return;
        }

        remember(&node, symbol);
        scopes_.enter_existing_scope(symbol->inner_scope);
        resolve_block(body, false);
        scopes_.leave_scope();
    }

    void SemanticAnalyzer::resolve_block(const AstNode& block, bool opens_scope) {
        if (opens_scope) {
            scopes_.enter_scope(ScopeKind::Block, block.location, std::string{});
            remember(&block, nullptr);
        }

        for (const AstNodePtr& statement : block.children) {
            if (statement) {
                resolve_statement(*statement);
            }
        }

        if (opens_scope) {
            node_scopes_[&block] = scopes_.current();
            scopes_.leave_scope();
        }
    }

    void SemanticAnalyzer::resolve_statement(const AstNode& node) {
        node_scopes_[&node] = scopes_.current();

        switch (node.kind) {
            case AstKind::BlockStatement:
                resolve_block(node, true);
                break;
            case AstKind::VariableDeclaration:
                resolve_local_declaration(node);
                break;
            case AstKind::IfStatement:
                for (const AstNodePtr& child : node.children) {
                    if (child) {
                        resolve_statement(*child);
                    }
                }
                break;
            case AstKind::ForStatement:
                for (const AstNodePtr& child : node.children) {
                    if (!child || child->kind == AstKind::Empty) {
                        continue;
                    }
                    if (child->kind == AstKind::BlockStatement) {
                        resolve_statement(*child);
                    } else if (&child == &node.children.back()) {
                        resolve_statement(*child);
                    } else {
                        resolve_expression(*child);
                    }
                }
                break;
            case AstKind::PrintStatement:
            case AstKind::ReturnStatement:
            case AstKind::ExpressionStatement:
                for (const AstNodePtr& child : node.children) {
                    if (child) {
                        resolve_expression(*child);
                    }
                }
                break;
            default:
                break;
        }
    }

    void SemanticAnalyzer::resolve_local_declaration(const AstNode& node) {
        if (node.children.empty() || !node.children.front()) {
            return;
        }
        TypePtr type = type_from_ast(*node.children.front());
        const SymbolPtr symbol = scopes_.bind(node.value, SymbolKind::Variable,
                                              std::move(type), node.location);
        remember(&node, symbol);
        if (symbol && node.children.size() > 1 && node.children[1]) {
            symbol->is_initialized = true;
            resolve_expression(*node.children[1]);
        }
    }

    void SemanticAnalyzer::resolve_expression(const AstNode& node) {
        node_scopes_[&node] = scopes_.current();

        switch (node.kind) {
            case AstKind::NameExpression:
                resolve_name(node);
                break;
            case AstKind::AssignmentExpression:
            case AstKind::BinaryExpression:
            case AstKind::IndexExpression:
            case AstKind::CallExpression:
                for (const AstNodePtr& child : node.children) {
                    if (child) {
                        resolve_expression(*child);
                    }
                }
                break;
            case AstKind::UnaryExpression:
            case AstKind::PostfixExpression:
                for (const AstNodePtr& child : node.children) {
                    if (child) {
                        resolve_expression(*child);
                    }
                }
                break;
            default:
                break;
        }
    }

    void SemanticAnalyzer::resolve_name(const AstNode& node) {
        const SymbolPtr symbol = scopes_.lookup(node.value);
        if (!symbol) {
            diagnostics_.report(DiagnosticCode::UndefinedSymbol, node.location,
                                node.value.empty() ? 1 : node.value.size(),
                                "use of undeclared identifier '" + node.value + "'");
            return;
        }
        scopes_.add_reference(symbol, node.location);
        remember(&node, symbol);
    }

    void SemanticAnalyzer::remember(const AstNode* node, const SymbolPtr& symbol) {
        if (node == nullptr) {
            return;
        }
        if (symbol) {
            node_symbols_[node] = symbol;
        }
        node_scopes_[node] = scopes_.current();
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

    SymbolPtr SemanticAnalyzer::symbol_at(const AstNode* node) const {
        if (node == nullptr) {
            return nullptr;
        }
        const auto entry = node_symbols_.find(node);
        return entry == node_symbols_.end() ? nullptr : entry->second;
    }

    Scope* SemanticAnalyzer::scope_at(const AstNode* node) const {
        if (node == nullptr) {
            return nullptr;
        }
        const auto entry = node_scopes_.find(node);
        return entry == node_scopes_.end() ? nullptr : entry->second;
    }

}