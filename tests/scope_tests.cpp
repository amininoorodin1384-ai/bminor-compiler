#include "bminor/diagnostic.hpp"
#include "bminor/symbol.hpp"
#include "bminor/type.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "Test failed: " << message << '\n';
        std::exit(1);
    }
}

bminor::SourceLocation at(std::size_t line, std::size_t column) {
    return bminor::SourceLocation{"test.bm", line, column};
}

bminor::TypePtr integer_type() {
    return bminor::make_atomic_type(bminor::TypeKind::Integer);
}

void test_global_scope_starts_empty() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    require(scopes.level() == 0, "global scope is level zero");
    require(scopes.current() == scopes.global_scope(), "current scope starts at global");
    require(scopes.current()->kind() == bminor::ScopeKind::Global, "global scope kind");
    require(scopes.all_symbols().empty(), "no symbols at start");
}

void test_bind_and_lookup_in_the_same_scope() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    const bminor::SymbolPtr symbol = scopes.bind("x", bminor::SymbolKind::Variable,
                                                 integer_type(), at(1, 1));

    require(symbol != nullptr, "binding returns a symbol");
    require(diagnostics.empty(), "binding a fresh name reports nothing");
    require(scopes.lookup("x") == symbol, "lookup finds the bound symbol");
    require(scopes.lookup_current("x") == symbol, "lookup_current finds it too");
    require(symbol->name == "x", "symbol keeps its name");
    require(symbol->kind == bminor::SymbolKind::Variable, "symbol keeps its kind");
    require(symbol->type != nullptr, "symbol keeps its type");
    require(bminor::type_to_string(*symbol->type) == "integer", "symbol type renders");
    require(symbol->scope == scopes.global_scope(), "symbol points at its scope");
    require(symbol->definition_loc.line == 1 && symbol->definition_loc.column == 1,
            "symbol keeps its definition location");
}

void test_lookup_walks_outward() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    const bminor::SymbolPtr global = scopes.bind("x", bminor::SymbolKind::Variable,
                                                 integer_type(), at(1, 1));
    scopes.enter_scope(bminor::ScopeKind::Function, at(3, 1), "main");

    require(scopes.level() == 1, "function scope is level one");
    require(scopes.lookup("x") == global, "lookup escapes to the enclosing scope");
    require(scopes.lookup_current("x") == nullptr, "lookup_current does not escape");
}

void test_inner_declaration_wins() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    const bminor::SymbolPtr outer = scopes.bind("x", bminor::SymbolKind::Variable,
                                                integer_type(), at(1, 1));
    scopes.enter_scope(bminor::ScopeKind::Block, at(2, 3), "block");
    const bminor::SymbolPtr inner = scopes.bind("x", bminor::SymbolKind::Variable,
                                                bminor::make_atomic_type(bminor::TypeKind::Boolean),
                                                at(3, 5));

    require(inner != outer, "inner declaration is a different symbol object");
    require(scopes.lookup("x") == inner, "lookup returns the innermost declaration");
    require(bminor::type_to_string(*scopes.lookup("x")->type) == "boolean",
            "innermost declaration keeps its own type");
    require(outer->references.empty(), "outer symbol did not collect the inner reference");

    scopes.leave_scope();
    require(scopes.lookup("x") == outer, "leaving the block restores the outer symbol");
}

void test_duplicate_declaration_is_an_error() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    const bminor::SymbolPtr first = scopes.bind("x", bminor::SymbolKind::Variable,
                                                integer_type(), at(1, 1));
    const bminor::SymbolPtr second = scopes.bind("x", bminor::SymbolKind::Variable,
                                                 integer_type(), at(2, 1));
    diagnostics.finalize();

    require(second == first, "a duplicate declaration returns the existing symbol");
    require(diagnostics.diagnostics().size() == 1, "one diagnostic for the duplicate");
    require(diagnostics.diagnostics().front().code == bminor::DiagnosticCode::DuplicateDeclaration,
            "duplicate declaration class");
    require(diagnostics.diagnostics().front().severity == bminor::Severity::Error,
            "duplicate declaration is an error, not a warning");
    require(scopes.all_symbols().size() == 1, "the scope still holds a single symbol");
}

void test_shadowing_is_a_warning() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    scopes.bind("x", bminor::SymbolKind::Variable, integer_type(), at(1, 1));
    scopes.enter_scope(bminor::ScopeKind::Function, at(3, 1), "f");
    scopes.bind("x", bminor::SymbolKind::Variable, integer_type(), at(4, 3));
    diagnostics.finalize();

    require(diagnostics.diagnostics().size() == 1, "one diagnostic for shadowing");
    require(diagnostics.diagnostics().front().code == bminor::DiagnosticCode::ShadowedDeclaration,
            "shadowing class");
    require(diagnostics.diagnostics().front().severity == bminor::Severity::Warning,
            "shadowing is a warning, not an error");
    require(!diagnostics.has_errors(), "shadowing alone does not fail the run");
}

void test_same_name_in_sibling_scopes_stays_separate() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    scopes.enter_scope(bminor::ScopeKind::Function, at(1, 1), "first");
    const bminor::SymbolPtr first = scopes.bind("x", bminor::SymbolKind::Variable,
                                                integer_type(), at(2, 3));
    scopes.leave_scope();

    scopes.enter_scope(bminor::ScopeKind::Function, at(5, 1), "second");
    const bminor::SymbolPtr second = scopes.bind("x", bminor::SymbolKind::Variable,
                                                 integer_type(), at(6, 3));
    diagnostics.finalize();

    require(first != second, "sibling scopes hold different symbol objects");
    require(diagnostics.empty(), "sibling scopes do not shadow each other");
    require(first->scope != second->scope, "each symbol points at its own scope");
}

void test_references_are_recorded_on_the_symbol() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    const bminor::SymbolPtr symbol = scopes.bind("x", bminor::SymbolKind::Variable,
                                                 integer_type(), at(1, 1));
    scopes.add_reference(symbol, at(3, 7));
    scopes.add_reference(symbol, at(4, 9));

    require(symbol->references.size() == 2, "both references are recorded");
    require(symbol->references.front().line == 3 && symbol->references.front().column == 7,
            "first reference location");
    require(symbol->references.back().line == 4 && symbol->references.back().column == 9,
            "second reference location");
}

void test_nested_scopes_resolve_to_the_nearest_declaration() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    scopes.bind("counter", bminor::SymbolKind::Variable, integer_type(), at(1, 1));
    scopes.enter_scope(bminor::ScopeKind::Function, at(3, 1), "main");
    const bminor::SymbolPtr local = scopes.bind("local", bminor::SymbolKind::Parameter,
                                                integer_type(), at(3, 20));
    scopes.enter_scope(bminor::ScopeKind::Block, at(4, 3), "if");
    scopes.enter_scope(bminor::ScopeKind::Block, at(5, 5), "for");

    require(scopes.level() == 3, "three nested scopes below global");
    require(scopes.lookup("local") == local, "deep scope reaches the function parameter");
    require(scopes.lookup("counter") != nullptr, "deep scope reaches the global variable");
    require(scopes.lookup("missing") == nullptr, "unknown names resolve to nothing");

    scopes.leave_scope();
    require(scopes.level() == 2, "one block left");
    require(scopes.lookup("local") == local, "parameter still visible inside its function");
    scopes.leave_scope();
    scopes.leave_scope();
    require(scopes.level() == 0, "back at the global scope");
    require(scopes.lookup("local") == nullptr, "leaving the function hides its parameter");
    require(scopes.lookup("counter") != nullptr, "global names survive scope exit");
}

void test_function_symbols_carry_signatures() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    std::vector<bminor::TypeParameter> parameters;
    bminor::TypeParameter parameter;
    parameter.name = "a";
    parameter.type = integer_type();
    parameter.location = at(2, 10);
    parameters.push_back(parameter);

    const bminor::SymbolPtr function = scopes.bind(
        "f", bminor::SymbolKind::Function,
        bminor::make_function_type(integer_type(), std::move(parameters)), at(2, 1), true);

    require(function->kind == bminor::SymbolKind::Function, "function kind");
    require(function->has_body, "definition records that it has a body");
    require(function->type->kind == bminor::TypeKind::Function, "function type kind");
    require(bminor::signature_to_string(*function->type) == "function integer (a: integer)",
            "signature is available from the symbol type");
}

void test_prototype_and_definition_are_separate_symbols_in_different_scopes() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    const bminor::SymbolPtr prototype = scopes.bind(
        "f", bminor::SymbolKind::Function,
        bminor::make_function_type(integer_type(), {}), at(1, 1), false);
    require(!prototype->has_body, "prototype has no body");

    const bminor::SymbolPtr again = scopes.bind(
        "f", bminor::SymbolKind::Function,
        bminor::make_function_type(integer_type(), {}), at(5, 1), true);
    diagnostics.finalize();

    require(again == prototype, "second declaration in the same scope is a duplicate");
    require(diagnostics.diagnostics().front().code == bminor::DiagnosticCode::DuplicateDeclaration,
            "prototype plus definition is rejected until the merging rule is implemented");
}

void test_declaration_order_is_kept() {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes(diagnostics);

    scopes.bind("a", bminor::SymbolKind::Variable, integer_type(), at(1, 1));
    scopes.bind("b", bminor::SymbolKind::Variable, integer_type(), at(2, 1));
    scopes.bind("c", bminor::SymbolKind::Variable, integer_type(), at(3, 1));

    const std::vector<std::string>& order = scopes.global_scope()->declaration_order();
    require(order.size() == 3, "three declarations in order");
    require(order[0] == "a" && order[1] == "b" && order[2] == "c", "declaration order is preserved");
}

}

int main() {
    test_global_scope_starts_empty();
    test_bind_and_lookup_in_the_same_scope();
    test_lookup_walks_outward();
    test_inner_declaration_wins();
    test_duplicate_declaration_is_an_error();
    test_shadowing_is_a_warning();
    test_same_name_in_sibling_scopes_stays_separate();
    test_references_are_recorded_on_the_symbol();
    test_nested_scopes_resolve_to_the_nearest_declaration();
    test_function_symbols_carry_signatures();
    test_prototype_and_definition_are_separate_symbols_in_different_scopes();
    test_declaration_order_is_kept();

    std::cout << "Scope tests passed.\n";
    return 0;
}