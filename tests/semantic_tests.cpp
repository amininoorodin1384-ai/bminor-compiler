#include "semantic_fixture.hpp"

using fixture::Analysis;
using fixture::find_diagnostic;
using fixture::problems;
using fixture::find_all;
using fixture::find_kind;
using fixture::find_name;
using fixture::require;

namespace {

void test_global_variable_is_registered() {
    Analysis analysis("x: integer = 5;\n");
    const bminor::SymbolPtr symbol = analysis.global("x");

    require(symbol != nullptr, "global variable is registered");
    require(symbol->kind == bminor::SymbolKind::Variable, "global variable kind");
    require(symbol->type && bminor::type_to_string(*symbol->type) == "integer",
            "global variable type");
    require(symbol->definition_loc.line == 1 && symbol->definition_loc.column == 1,
            "global variable location");
    require(symbol->scope == analysis.scopes.global_scope(), "global variable scope pointer");
    require(symbol->is_initialized, "initializer marks the variable initialized");
    require(problems(analysis.diagnostics).empty(), "valid program reports nothing");
}

void test_variable_without_initializer_is_not_initialized() {
    Analysis analysis("x: integer;\n");
    const bminor::SymbolPtr symbol = analysis.global("x");

    require(symbol != nullptr, "declaration without initializer is registered");
    require(!symbol->is_initialized, "no initializer leaves the variable uninitialized");
}

void test_array_variable_keeps_its_type() {
    Analysis analysis("buffer: array[8] char;\n");
    const bminor::SymbolPtr symbol = analysis.global("buffer");

    require(symbol != nullptr, "array variable is registered");
    require(bminor::type_to_string(*symbol->type) == "array[8] char", "array type is preserved");
}

void test_function_prototype_is_registered() {
    Analysis analysis("f: function integer (a: integer);\n");
    const bminor::SymbolPtr symbol = analysis.global("f");

    require(symbol != nullptr, "prototype is registered");
    require(symbol->kind == bminor::SymbolKind::Function, "prototype kind is function");
    require(!symbol->has_body, "prototype has no body");
    require(bminor::signature_to_string(*symbol->type) == "function integer (a: integer)",
            "prototype signature");
    require(analysis.analyzer.functions_without_definition().size() == 1,
            "prototype is reported as lacking a definition");
}

void test_function_definition_registers_parameters() {
    Analysis analysis(
        "f: function integer (a: integer, b: array[] char) = {\n"
        "  return a;\n"
        "}\n");
    const bminor::SymbolPtr symbol = analysis.global("f");

    require(symbol != nullptr, "function is registered");
    require(symbol->has_body, "definition records a body");
    require(symbol->inner_scope != nullptr, "function owns a scope node");
    require(symbol->inner_scope->kind() == bminor::ScopeKind::Function, "function scope kind");

    const bminor::SymbolPtr first = symbol->inner_scope->lookup_local("a");
    const bminor::SymbolPtr second = symbol->inner_scope->lookup_local("b");
    require(first != nullptr, "first parameter is registered");
    require(second != nullptr, "second parameter is registered");
    require(first->kind == bminor::SymbolKind::Parameter, "parameter kind");
    require(bminor::type_to_string(*first->type) == "integer", "parameter type");
    require(bminor::type_to_string(*second->type) == "array[] char", "array parameter type");
    require(first->is_initialized, "parameters arrive initialized");
    require(first->scope == symbol->inner_scope, "parameter points at the function scope");
    require(problems(analysis.diagnostics).empty(), "well formed function reports nothing");
}

void test_prototype_then_definition_merge() {
    Analysis analysis(
        "f: function integer (a: integer);\n"
        "f: function integer (a: integer) = {\n"
        "  return a;\n"
        "}\n");
    const bminor::SymbolPtr symbol = analysis.global("f");

    require(symbol != nullptr, "merged function is registered");
    require(symbol->has_body, "definition upgrades the prototype");
    require(problems(analysis.diagnostics).empty(), "matching prototype and definition are not duplicates");
    require(analysis.analyzer.functions_without_definition().empty(),
            "merged function is no longer pending");
}

void test_signature_mismatch_is_reported() {
    Analysis analysis(
        "f: function integer (a: integer);\n"
        "f: function integer (a: boolean) = {\n"
        "  return 0;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM010", "signature mismatch reports SEM010");
    require(analysis.diagnostics.diagnostics().front().severity == bminor::Severity::Error,
            "signature mismatch is an error");
}

void test_double_definition_is_a_duplicate() {
    Analysis analysis(
        "f: function integer () = { return 0; }\n"
        "f: function integer () = { return 1; }\n");

    require(problems(analysis.diagnostics) == "SEM004", "double definition reports SEM004");
}

void test_duplicate_global_variable_is_reported() {
    Analysis analysis(
        "x: integer = 1;\n"
        "x: integer = 2;\n");

    require(problems(analysis.diagnostics) == "SEM004", "duplicate global variable reports SEM004");
}

void test_variable_and_function_with_the_same_name_conflict() {
    Analysis analysis(
        "x: integer = 1;\n"
        "x: function integer () = { return 0; }\n");

    require(problems(analysis.diagnostics) == "SEM004", "name kind conflict reports SEM004");
}

void test_duplicate_parameter_is_reported() {
    Analysis analysis(
        "f: function integer (a: integer, a: boolean) = { return 0; }\n");

    require(problems(analysis.diagnostics) == "SEM004", "duplicate parameter reports SEM004");
}

void test_parameter_shadowing_global_is_a_warning() {
    Analysis analysis(
        "x: integer = 1;\n"
        "f: function integer (x: integer) = { return x; }\n");

    require(problems(analysis.diagnostics) == "SEM007", "parameter shadowing reports SEM007");
    const bminor::Diagnostic* shadowing =
        find_diagnostic(analysis.diagnostics, bminor::DiagnosticCode::ShadowedDeclaration);
    require(shadowing != nullptr, "shadowing diagnostic exists");
    require(shadowing->severity == bminor::Severity::Warning, "shadowing stays a warning");
    require(!analysis.diagnostics.has_errors(), "shadowing does not fail the run");
}

void test_same_parameter_name_in_two_functions_is_fine() {
    Analysis analysis(
        "f: function integer (a: integer) = { return a; }\n"
        "g: function integer (a: integer) = { return a; }\n");

    require(problems(analysis.diagnostics).empty(), "separate functions may reuse parameter names");
    require(analysis.function_scope("f") != analysis.function_scope("g"),
            "each function owns a distinct scope");
}

void test_scope_tree_is_built_under_global() {
    Analysis analysis(
        "main: function integer () = { return 0; }\n"
        "helper: function void () = { }\n");

    require(analysis.scopes.global_scope()->children().size() == 2,
            "both function scopes hang under the global scope");
    require(analysis.scopes.global_scope()->declaration_order().size() == 2,
            "global declaration order holds both functions");
}


void test_local_variable_resolves_inside_its_function() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  return x;\n"
        "}\n");
    const bminor::AstNode* use = find_name(analysis, "x");
    const bminor::SymbolPtr symbol = analysis.analyzer.symbol_at(use);

    require(symbol != nullptr, "reference resolves to a symbol");
    require(symbol->kind == bminor::SymbolKind::Variable, "local resolves to a variable");
    require(symbol->definition_loc.line == 2, "symbol points at the declaration");
    require(symbol->references.size() == 1, "one reference is recorded");
    require(symbol->references.front().line == 3, "reference location is the use site");
    require(problems(analysis.diagnostics).empty(), "resolved program reports nothing");
}

void test_parameter_resolves_inside_the_body() {
    Analysis analysis(
        "f: function integer (a: integer) = {\n"
        "  return a;\n"
        "}\n");
    const bminor::AstNode* use = find_name(analysis, "a");
    const bminor::SymbolPtr symbol = analysis.analyzer.symbol_at(use);

    require(symbol != nullptr, "parameter reference resolves");
    require(symbol->kind == bminor::SymbolKind::Parameter, "resolves to the parameter");
    require(problems(analysis.diagnostics).empty(), "parameter use reports nothing");
}

void test_call_to_a_later_function_resolves() {
    Analysis analysis(
        "first: function integer () = {\n"
        "  return second();\n"
        "}\n"
        "second: function integer () = {\n"
        "  return 0;\n"
        "}\n");
    const bminor::AstNode* use = find_name(analysis, "second");
    const bminor::SymbolPtr symbol = analysis.analyzer.symbol_at(use);

    require(symbol != nullptr, "forward call resolves");
    require(symbol->kind == bminor::SymbolKind::Function, "forward call resolves to a function");
    require(problems(analysis.diagnostics).empty(), "forward call reports nothing");
}

void test_undefined_name_is_reported() {
    Analysis analysis("main: function integer () = { return nope; }\n");

    require(problems(analysis.diagnostics) == "SEM001", "undefined name reports SEM001");
    const bminor::Diagnostic& diagnostic = analysis.diagnostics.diagnostics().front();
    require(diagnostic.severity == bminor::Severity::Error, "undefined name is an error");
    require(diagnostic.location.line == 1 && diagnostic.location.column == 38,
            "undefined name location points at the identifier");
}

void test_undefined_callee_is_reported_once() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  nope();\n"
        "  return 0;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM001", "undefined callee reports a single SEM001");
}

void test_undefined_global_initializer_is_reported() {
    Analysis analysis("a: integer = zzz;\n");

    require(problems(analysis.diagnostics) == "SEM001", "undefined initializer reports SEM001");
}

void test_global_initializer_sees_every_global_name() {
    Analysis analysis(
        "a: integer = b;\n"
        "b: integer = 1;\n");
    const bminor::SymbolPtr target = analysis.global("b");

    require(problems(analysis.diagnostics).empty(), "the declaration pass makes later globals visible");
    require(target->references.size() == 1, "the initializer reference is recorded");
}

void test_local_variable_is_created_in_a_block_scope() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  {\n"
        "    y: integer = 1;\n"
        "  }\n"
        "  return 0;\n"
        "}\n");
    const bminor::AstNode* declaration =
        find_kind(analysis, bminor::AstKind::VariableDeclaration);
    const bminor::SymbolPtr symbol = analysis.analyzer.symbol_at(declaration);

    require(symbol != nullptr, "block declaration is registered");
    require(symbol->scope != nullptr, "block declaration records its scope");
    require(symbol->scope->kind() == bminor::ScopeKind::Block, "block declaration scope kind");
    require(symbol->scope->parent() == analysis.function_scope("main"),
            "block scope hangs under the function scope");
}

void test_block_scope_does_not_leak_outwards() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  {\n"
        "    y: integer = 1;\n"
        "  }\n"
        "  return y;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM001", "name is gone after the block ends");
    require(analysis.function_scope("main")->lookup_local("y") == nullptr,
            "the block variable is not in the function scope");
}

void test_body_redeclaring_a_parameter_is_an_error() {
    Analysis analysis(
        "f: function integer (a: integer) = {\n"
        "  a: integer = 1;\n"
        "  return a;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM004",
            "the body shares the parameter scope, so redeclaring is an error");
}

void test_inner_block_shadows_the_function_level_variable() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  {\n"
        "    x: integer = 2;\n"
        "    print x;\n"
        "  }\n"
        "  return x;\n"
        "}\n");
    const bminor::SymbolPtr outer = analysis.function_scope("main")->lookup_local("x");

    require(problems(analysis.diagnostics) == "SEM007", "inner declaration reports shadowing");
    require(outer != nullptr, "outer variable still exists");
    require(outer->references.size() == 1, "only the outer return resolves to the outer symbol");
    require(outer->references.front().line == 7, "the outer reference is the return statement");

    const bminor::AstNode* inner_print = find_name(analysis, "x", 0);
    const bminor::SymbolPtr inner = analysis.analyzer.symbol_at(inner_print);
    require(inner != nullptr && inner != outer, "the print resolves to the inner symbol");
    require(inner->references.size() == 1, "the inner symbol owns the inner reference");
    require(inner->references.front().line == 5, "inner reference is the print statement");
}

void test_every_reference_is_kept_in_order() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  x = x + 1;\n"
        "  return x;\n"
        "}\n");
    const bminor::SymbolPtr symbol = analysis.function_scope("main")->lookup_local("x");

    require(symbol != nullptr, "variable exists");
    require(symbol->references.size() == 3, "all three uses are recorded");
    require(symbol->references[0].line == 3 && symbol->references[0].column == 7,
            "the right side of the assignment is evaluated first");
    require(symbol->references[1].column == 3, "the assignment target is visited second");
    require(symbol->references[2].line == 4, "return use is the last reference");
}

void test_scope_of_a_reference_is_recorded() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  return x;\n"
        "}\n");
    const bminor::AstNode* use = find_name(analysis, "x");

    require(analysis.analyzer.scope_at(use) == analysis.function_scope("main"),
            "a reference knows the scope it was resolved in");
}

void test_declaration_scope_matches_where_it_was_resolved() {
    Analysis analysis(
        "g: integer = 7;\n"
        "main: function integer () = {\n"
        "  return g;\n"
        "}\n");
    const bminor::SymbolPtr symbol = analysis.global("g");

    require(problems(analysis.diagnostics).empty(), "global use inside a body resolves outward");
    require(symbol->references.size() == 1, "the global records the inner reference");
    require(symbol->references.front().line == 3, "reference points inside the function");
}

}

int main() {
    test_global_variable_is_registered();
    test_variable_without_initializer_is_not_initialized();
    test_array_variable_keeps_its_type();
    test_function_prototype_is_registered();
    test_function_definition_registers_parameters();
    test_prototype_then_definition_merge();
    test_signature_mismatch_is_reported();
    test_double_definition_is_a_duplicate();
    test_duplicate_global_variable_is_reported();
    test_variable_and_function_with_the_same_name_conflict();
    test_duplicate_parameter_is_reported();
    test_parameter_shadowing_global_is_a_warning();
    test_same_parameter_name_in_two_functions_is_fine();
    test_scope_tree_is_built_under_global();
    test_local_variable_resolves_inside_its_function();
    test_parameter_resolves_inside_the_body();
    test_call_to_a_later_function_resolves();
    test_undefined_name_is_reported();
    test_undefined_callee_is_reported_once();
    test_undefined_global_initializer_is_reported();
    test_global_initializer_sees_every_global_name();
    test_local_variable_is_created_in_a_block_scope();
    test_block_scope_does_not_leak_outwards();
    test_body_redeclaring_a_parameter_is_an_error();
    test_inner_block_shadows_the_function_level_variable();
    test_every_reference_is_kept_in_order();
    test_scope_of_a_reference_is_recorded();
    test_declaration_scope_matches_where_it_was_resolved();

    std::cout << "Semantic tests passed.\n";
    return 0;
}