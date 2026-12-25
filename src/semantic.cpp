#include "bminor/semantic.hpp"

#include <utility>

namespace bminor {

    SemanticAnalyzer::SemanticAnalyzer(DiagnosticEngine& diagnostics, ScopeManager& scopes)
        : diagnostics_(diagnostics),
          scopes_(scopes),
          integer_type_(make_atomic_type(TypeKind::Integer)),
          boolean_type_(make_atomic_type(TypeKind::Boolean)) {}

    void SemanticAnalyzer::analyze(AstNode& program) {
        node_symbols_.clear();
        node_scopes_.clear();
        node_types_.clear();
        reported_uninitialized_.clear();
        functions_without_definition_.clear();

        for (const AstNodePtr& child : program.children) {
            if (child) {
                scan_declaration(*child);
            }
        }

        analyze_program(program);

        if (scopes_.global_scope() != nullptr) {
            for (const auto& entry : scopes_.global_scope()->symbols()) {
                const SymbolPtr& symbol = entry.second;
                if (symbol && symbol->kind == SymbolKind::Function && !symbol->has_body) {
                    functions_without_definition_.push_back(symbol);
                }
            }
        }

        report_unused_variables();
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

    void SemanticAnalyzer::analyze_program(AstNode& program) {
        for (const AstNodePtr& child : program.children) {
            if (!child) {
                continue;
            }
            if (child->kind == AstKind::VariableDeclaration) {
                analyze_global_declaration(*child);
            } else if (child->kind == AstKind::FunctionDeclaration) {
                analyze_function_body(*child);
            }
        }
    }

    void SemanticAnalyzer::analyze_global_declaration(AstNode& node) {
        const SymbolPtr symbol = scopes_.global_scope()->lookup_local(node.value);
        if (symbol) {
            remember(&node, symbol);
        }
        if (node.children.empty() || !node.children.front()) {
            return;
        }
        const TypePtr declared = type_from_ast(*node.children.front());
        annotate(node, declared);
        check_declaration_initializer(node, declared);
    }

    void SemanticAnalyzer::analyze_function_body(AstNode& node) {
        const SymbolPtr symbol = scopes_.lookup_current(node.value);
        if (!symbol || symbol->kind != SymbolKind::Function || !symbol->has_body ||
            symbol->inner_scope == nullptr || node.children.empty()) {
            return;
        }
        AstNode& body = *node.children.back();
        if (body.kind != AstKind::BlockStatement) {
            return;
        }

        remember(&node, symbol);
        const TypePtr previous_return = current_return_type_;
        current_return_type_ = symbol->type ? symbol->type->return_type : nullptr;

        scopes_.enter_existing_scope(symbol->inner_scope);
        analyze_block(body, false);
        scopes_.leave_scope();

        current_return_type_ = previous_return;
    }

    void SemanticAnalyzer::analyze_block(AstNode& block, bool opens_scope) {
        if (opens_scope) {
            scopes_.enter_scope(ScopeKind::Block, block.location, std::string{});
        }
        remember(&block, nullptr);
        node_scopes_[&block] = scopes_.current();

        for (const AstNodePtr& statement : block.children) {
            if (statement) {
                analyze_statement(*statement);
            }
        }

        if (opens_scope) {
            scopes_.leave_scope();
        }
    }

    void SemanticAnalyzer::analyze_statement(AstNode& node) {
        node_scopes_[&node] = scopes_.current();

        switch (node.kind) {
            case AstKind::BlockStatement:
                analyze_block(node, true);
                break;
            case AstKind::VariableDeclaration:
                analyze_local_declaration(node);
                break;
            case AstKind::IfStatement:
                if (!node.children.empty() && node.children[0]) {
                    analyze_expression(*node.children[0]);
                    const TypePtr condition = type_of(node.children[0].get());
                    if (condition && !is_unknown(*condition) &&
                        condition->kind != TypeKind::Boolean) {
                        report_at(*node.children[0], DiagnosticCode::TypeMismatchInExpression,
                                  "condition of 'if' must be boolean but is "
                                      + type_to_string(*condition));
                    }
                }
                for (std::size_t index = 1; index < node.children.size(); ++index) {
                    if (node.children[index]) {
                        analyze_statement(*node.children[index]);
                    }
                }
                break;
            case AstKind::ForStatement:
                for (std::size_t index = 0; index < node.children.size(); ++index) {
                    AstNode* clause = node.children[index].get();
                    if (!clause || clause->kind == AstKind::Empty) {
                        continue;
                    }
                    if (index == 1) {
                        analyze_expression(*clause);
                        const TypePtr condition = type_of(clause);
                        if (condition && !is_unknown(*condition) &&
                            condition->kind != TypeKind::Boolean) {
                            report_at(*clause, DiagnosticCode::TypeMismatchInExpression,
                                      "condition of 'for' must be boolean but is "
                                          + type_to_string(*condition));
                        }
                    } else if (index == node.children.size() - 1) {
                        analyze_statement(*clause);
                    } else {
                        analyze_expression(*clause);
                    }
                }
                break;
            case AstKind::ReturnStatement:
                analyze_return_statement(node);
                break;
            case AstKind::PrintStatement:
            case AstKind::ExpressionStatement:
                for (const AstNodePtr& child : node.children) {
                    if (child) {
                        analyze_expression(*child);
                    }
                }
                break;
            default:
                break;
        }
    }

    void SemanticAnalyzer::analyze_local_declaration(AstNode& node) {
        if (node.children.empty() || !node.children.front()) {
            return;
        }
        const TypePtr declared = type_from_ast(*node.children.front());
        annotate(node, declared);
        const SymbolPtr symbol = scopes_.bind(node.value, SymbolKind::Variable,
                                              declared, node.location);
        remember(&node, symbol);
        if (symbol && node.children.size() > 1 && node.children[1]) {
            symbol->is_initialized = true;
        }
        check_declaration_initializer(node, declared);
    }

    void SemanticAnalyzer::check_declaration_initializer(AstNode& node, const TypePtr& declared) {
        if (node.children.size() < 2 || !node.children[1]) {
            return;
        }
        AstNode& initializer = *node.children[1];
        if (initializer.kind == AstKind::ArrayInitializer) {
            check_array_literal(initializer, declared);
            return;
        }

        analyze_expression(initializer);
        const TypePtr value = type_of(&initializer);
        if (!is_assignable(value, declared)) {
            report_at(initializer, DiagnosticCode::TypeMismatchInAssignment,
                      "cannot initialize '" + node.value + "' of type '"
                          + type_to_string(*declared) + "' with a value of type '"
                          + type_to_string(*value) + "'");
        }
    }

    void SemanticAnalyzer::check_array_literal(AstNode& literal, const TypePtr& declared) {
        for (const AstNodePtr& element : literal.children) {
            if (element && !type_of(element.get())) {
                analyze_expression(*element);
            }
        }
        annotate(literal, declared);

        if (!declared || declared->kind != TypeKind::Array) {
            report_at(literal, DiagnosticCode::TypeMismatchInAssignment,
                      "an array initializer requires an array variable");
            return;
        }

        if (declared->has_array_size && literal.children.size() != declared->array_size) {
            report_at(literal, DiagnosticCode::TypeMismatchInAssignment,
                      "array initializer has " + std::to_string(literal.children.size())
                          + " elements but '" + type_to_string(*declared) + "' expects "
                          + std::to_string(declared->array_size));
        }

        for (const AstNodePtr& element : literal.children) {
            if (!element) {
                continue;
            }
            const TypePtr value = type_of(element.get());
            if (!is_assignable(value, declared->element)) {
                report_at(*element, DiagnosticCode::TypeMismatchInAssignment,
                          "array element of type '" + type_to_string(*value)
                              + "' cannot initialize an element of type '"
                              + type_to_string(*declared->element) + "'");
            }
        }
    }

    void SemanticAnalyzer::report_unused_variables() {
        for (const SymbolPtr& symbol : scopes_.all_symbols()) {
            if (!symbol || symbol->kind != SymbolKind::Variable || symbol->is_used) {
                continue;
            }
            diagnostics_.report(DiagnosticCode::UnusedVariable, symbol->definition_loc,
                                symbol->name.empty() ? 1 : symbol->name.size(),
                                "variable '" + symbol->name + "' is declared but never read");
        }
    }

    void SemanticAnalyzer::mark_written(const AstNode* node) {
        if (node == nullptr || node->kind != AstKind::NameExpression) {
            return;
        }
        const SymbolPtr symbol = symbol_at(node);
        if (symbol && symbol->kind == SymbolKind::Variable) {
            symbol->is_initialized = true;
        }
    }

    void SemanticAnalyzer::analyze_expression(AstNode& node, bool write_target) {
        node_scopes_[&node] = scopes_.current();

        switch (node.kind) {
            case AstKind::IntegerLiteral:
                annotate(node, integer_type_);
                break;
            case AstKind::BooleanLiteral:
                annotate(node, boolean_type_);
                break;
            case AstKind::CharacterLiteral:
                annotate(node, make_atomic_type(TypeKind::Character));
                break;
            case AstKind::StringLiteral:
                annotate(node, make_atomic_type(TypeKind::String));
                break;
            case AstKind::NameExpression:
                resolve_name(node, write_target);
                break;
            case AstKind::AssignmentExpression:
                analyze_expression(*node.children[1]);
                analyze_expression(*node.children[0], true);
                annotate(node, check_assignment(node));
                break;
            case AstKind::BinaryExpression:
                analyze_expression(*node.children[0]);
                analyze_expression(*node.children[1]);
                annotate(node, check_binary(node));
                break;
            case AstKind::UnaryExpression:
                analyze_expression(*node.children[0]);
                annotate(node, check_unary(node));
                break;
            case AstKind::PostfixExpression:
                analyze_expression(*node.children[0]);
                mark_written(node.children[0].get());
                annotate(node, check_postfix(node));
                break;
            case AstKind::IndexExpression:
                analyze_expression(*node.children[0]);
                analyze_expression(*node.children[1]);
                annotate(node, check_index(node));
                break;
            case AstKind::CallExpression:
                for (const AstNodePtr& child : node.children) {
                    if (child) {
                        analyze_expression(*child);
                    }
                }
                annotate(node, check_call(node));
                break;
            case AstKind::ArrayInitializer:
                annotate(node, check_array_initializer(node));
                break;
            default:
                annotate(node, make_unknown_type());
                break;
        }
    }

    void SemanticAnalyzer::resolve_name(AstNode& node, bool write_target) {
        const SymbolPtr symbol = scopes_.lookup(node.value);
        if (!symbol) {
            report_at(node, DiagnosticCode::UndefinedSymbol,
                      "use of undeclared identifier '" + node.value + "'");
            annotate(node, make_unknown_type());
            return;
        }
        scopes_.add_reference(symbol, node.location);
        remember(&node, symbol);

        if (symbol->kind == SymbolKind::Variable) {
            if (write_target) {
                symbol->is_initialized = true;
            } else {
                symbol->is_used = true;
                if (!symbol->is_initialized &&
                    reported_uninitialized_.insert(symbol.get()).second) {
                    report_at(node, DiagnosticCode::UseBeforeInitialization,
                              "variable '" + node.value
                                  + "' is read before it is assigned a value");
                }
            }
        }

        annotate(node, symbol->type ? symbol->type : make_unknown_type());
    }

    void SemanticAnalyzer::analyze_return_statement(AstNode& node) {
        const bool has_value = !node.children.empty() && node.children[0];
        const bool returns_void = !current_return_type_ ||
                                  current_return_type_->kind == TypeKind::Void;

        if (!has_value) {
            if (!returns_void) {
                report_at(node, DiagnosticCode::ReturnTypeMismatch,
                          "a function returning '" + type_to_string(*current_return_type_)
                              + "' must return a value");
            }
            return;
        }

        analyze_expression(*node.children[0]);
        if (returns_void) {
            report_at(*node.children[0], DiagnosticCode::ReturnTypeMismatch,
                      "a void function cannot return a value");
            return;
        }

        const TypePtr value = type_of(node.children[0].get());
        if (!is_assignable(value, current_return_type_)) {
            report_at(*node.children[0], DiagnosticCode::ReturnTypeMismatch,
                      "returning '" + type_to_string(*value) + "' from a function declared '"
                          + type_to_string(*current_return_type_) + "'");
        }
    }

    TypePtr SemanticAnalyzer::check_assignment(AstNode& node) {
        if (node.children.size() < 2 || !node.children[0] || !node.children[1]) {
            return make_unknown_type();
        }

        AstNode& target = *node.children[0];
        AstNode& value_node = *node.children[1];
        const TypePtr left = type_of(&target);
        const TypePtr right = type_of(&value_node);

        if (target.kind != AstKind::NameExpression && target.kind != AstKind::IndexExpression) {
            report_at(target, DiagnosticCode::TypeMismatchInAssignment,
                      "the left side of an assignment must be a variable");
            return make_unknown_type();
        }

        if (target.kind == AstKind::NameExpression) {
            const SymbolPtr symbol = symbol_at(&target);
            if (!symbol) {
                return make_unknown_type();
            }
            if (symbol->kind == SymbolKind::Function) {
                report_at(target, DiagnosticCode::TypeMismatchInAssignment,
                          "cannot assign to the function '" + symbol->name + "'");
                return make_unknown_type();
            }
        }

        if (value_node.kind == AstKind::ArrayInitializer && left &&
            left->kind == TypeKind::Array) {
            check_array_literal(value_node, left);
            return left;
        }

        if (!is_assignable(right, left)) {
            report_at(value_node, DiagnosticCode::TypeMismatchInAssignment,
                      "cannot assign a value of type '" + type_to_string(*right) + "' to '"
                          + type_to_string(*left) + "'");
        }
        return left ? left : make_unknown_type();
    }

    TypePtr SemanticAnalyzer::check_binary(AstNode& node) {
        const TypePtr left = type_of_child(node, 0);
        const TypePtr right = type_of_child(node, 1);
        const AstNode& left_node = *node.children[0];
        const AstNode& right_node = *node.children[1];
        const std::string& op = node.value;

        if (!left || !right || is_unknown(*left) || is_unknown(*right)) {
            return make_unknown_type();
        }

        const bool arithmetic = op == "+" || op == "-" || op == "*" || op == "/" ||
                                op == "%" || op == "^";
        const bool logical = op == "&&" || op == "||";
        const bool ordering = op == "<" || op == ">" || op == "<=" || op == ">=" ||
                              op == "=<";
        const bool equality = op == "==" || op == "!=";

        if (arithmetic) {
            if (!check_operand(left_node, left, TypeKind::Integer, op) ||
                !check_operand(right_node, right, TypeKind::Integer, op)) {
                return integer_type_;
            }
            return integer_type_;
        }

        if (logical) {
            if (!check_operand(left_node, left, TypeKind::Boolean, op) ||
                !check_operand(right_node, right, TypeKind::Boolean, op)) {
                return boolean_type_;
            }
            return boolean_type_;
        }

        if (ordering) {
            if (!check_operand(left_node, left, TypeKind::Integer, op) ||
                !check_operand(right_node, right, TypeKind::Integer, op)) {
                return boolean_type_;
            }
            return boolean_type_;
        }

        if (equality) {
            if (!is_equatable(left)) {
                report_at(left_node, DiagnosticCode::TypeMismatchInExpression,
                          "operator '" + op + "' cannot be applied to a value of type '"
                              + type_to_string(*left) + "'");
            } else if (!is_equatable(right)) {
                report_at(right_node, DiagnosticCode::TypeMismatchInExpression,
                          "operator '" + op + "' cannot be applied to a value of type '"
                              + type_to_string(*right) + "'");
            } else if (!types_equal(*left, *right)) {
                report_at(right_node, DiagnosticCode::TypeMismatchInExpression,
                          "operator '" + op + "' requires operands of the same type but got '"
                              + type_to_string(*left) + "' and '" + type_to_string(*right)
                              + "'");
            }
            return boolean_type_;
        }

        return make_unknown_type();
    }

    TypePtr SemanticAnalyzer::check_unary(AstNode& node) {
        const TypePtr operand = type_of_child(node, 0);
        const AstNode& operand_node = *node.children[0];
        const std::string& op = node.value;

        if (!operand || is_unknown(*operand)) {
            return make_unknown_type();
        }

        if (op == "!") {
            check_operand(operand_node, operand, TypeKind::Boolean, op);
            return boolean_type_;
        }
        if (op == "-") {
            check_operand(operand_node, operand, TypeKind::Integer, op);
            return integer_type_;
        }
        return make_unknown_type();
    }

    TypePtr SemanticAnalyzer::check_postfix(AstNode& node) {
        const TypePtr operand = type_of_child(node, 0);
        const AstNode& operand_node = *node.children[0];

        if (!operand || is_unknown(*operand)) {
            return make_unknown_type();
        }
        if (operand->kind != TypeKind::Integer) {
            report_at(operand_node, DiagnosticCode::TypeMismatchInExpression,
                      "operator '" + node.value + "' requires an integer but got '"
                          + type_to_string(*operand) + "'");
        }
        return integer_type_;
    }

    TypePtr SemanticAnalyzer::check_index(AstNode& node) {
        const TypePtr target = type_of_child(node, 0);
        const TypePtr index = type_of_child(node, 1);
        const AstNode& target_node = *node.children[0];
        const AstNode& index_node = *node.children[1];

        if (!target || !index || is_unknown(*target) || is_unknown(*index)) {
            return make_unknown_type();
        }
        if (target->kind != TypeKind::Array) {
            report_at(target_node, DiagnosticCode::TypeMismatchInExpression,
                      "only an array can be indexed but this value has type '"
                          + type_to_string(*target) + "'");
            return make_unknown_type();
        }
        check_operand(index_node, index, TypeKind::Integer, "[]");
        return target->element ? target->element : make_unknown_type();
    }

    TypePtr SemanticAnalyzer::check_call(AstNode& node) {
        const TypePtr callee = type_of_child(node, 0);
        const AstNode& callee_node = *node.children[0];

        if (!callee || is_unknown(*callee)) {
            return make_unknown_type();
        }
        if (callee->kind != TypeKind::Function) {
            report_at(callee_node, DiagnosticCode::TypeMismatchInExpression,
                      "called value of type '" + type_to_string(*callee)
                          + "' is not a function");
            return make_unknown_type();
        }

        const std::size_t provided = node.children.size() - 1;
        const std::size_t expected = callee->parameters.size();
        const std::string name = callee_node.value.empty() ? "function" : callee_node.value;

        if (provided != expected) {
            report_at(callee_node, DiagnosticCode::WrongArgumentCount,
                      "'" + name + "' expects " + std::to_string(expected)
                          + " argument(s) but got " + std::to_string(provided));
        }

        const std::size_t checked = provided < expected ? provided : expected;
        for (std::size_t index = 0; index < checked; ++index) {
            const AstNode* argument = node.children[index + 1].get();
            if (!argument) {
                continue;
            }
            const TypePtr argument_type = type_of(argument);
            const TypePtr parameter_type = callee->parameters[index].type;
            if (!is_assignable(argument_type, parameter_type)) {
                report_at(*argument, DiagnosticCode::TypeMismatchInCall,
                          "argument " + std::to_string(index + 1) + " of '" + name
                              + "' expects '" + type_to_string(*parameter_type)
                              + "' but got '" + type_to_string(*argument_type) + "'");
            }
        }

        return callee->return_type ? callee->return_type : make_unknown_type();
    }

    TypePtr SemanticAnalyzer::check_array_initializer(AstNode& node) {
        for (const AstNodePtr& element : node.children) {
            if (element && !type_of(element.get())) {
                analyze_expression(*element);
            }
        }
        return make_unknown_type();
    }

    bool SemanticAnalyzer::check_operand(const AstNode& node, const TypePtr& type,
                                        TypeKind expected, const std::string& op) {
        if (!type || is_unknown(*type) || type->kind == expected) {
            return true;
        }
        report_at(node, DiagnosticCode::TypeMismatchInExpression,
                  "operator '" + op + "' requires '" + type_kind_name(expected)
                      + "' but got '" + type_to_string(*type) + "'");
        return false;
    }

    bool SemanticAnalyzer::is_assignable(const TypePtr& from, const TypePtr& to) const {
        if (!from || !to) {
            return true;
        }
        if (is_unknown(*from) || is_unknown(*to)) {
            return true;
        }
        if (from->kind == TypeKind::Array && to->kind == TypeKind::Array) {
            if (!is_assignable(from->element, to->element)) {
                return false;
            }
            if (from->has_array_size && to->has_array_size) {
                return from->array_size == to->array_size;
            }
            return true;
        }
        return types_equal(*from, *to);
    }

    bool SemanticAnalyzer::is_equatable(const TypePtr& type) const {
        if (!type) {
            return false;
        }
        return type->kind != TypeKind::Void && type->kind != TypeKind::Array &&
               type->kind != TypeKind::Function && type->kind != TypeKind::Unknown;
    }

    TypePtr SemanticAnalyzer::annotate(AstNode& node, TypePtr type) {
        if (!type) {
            type = make_unknown_type();
        }
        node_types_[&node] = type;
        node.type_annotation = type_to_string(*type);
        return type;
    }

    TypePtr SemanticAnalyzer::type_of_child(const AstNode& node, std::size_t index) const {
        if (index >= node.children.size() || !node.children[index]) {
            return nullptr;
        }
        return type_of(node.children[index].get());
    }

    std::size_t SemanticAnalyzer::span_length(const AstNode& node) const {
        if (!node.value.empty()) {
            return node.value.size();
        }
        return 1;
    }

    void SemanticAnalyzer::report_at(const AstNode& node, DiagnosticCode code,
                                     const std::string& message) {
        diagnostics_.report(code, node.location, span_length(node), message);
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

    void SemanticAnalyzer::remember(const AstNode* node, const SymbolPtr& symbol) {
        if (node == nullptr) {
            return;
        }
        if (symbol) {
            node_symbols_[node] = symbol;
        }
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

    TypePtr SemanticAnalyzer::type_of(const AstNode* node) const {
        if (node == nullptr) {
            return nullptr;
        }
        const auto entry = node_types_.find(node);
        return entry == node_types_.end() ? nullptr : entry->second;
    }

}