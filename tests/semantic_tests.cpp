#include "bminor/diagnostic.hpp"
#include "bminor/lexer.hpp"
#include "bminor/parser.hpp"
#include "bminor/semantic.hpp"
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

struct Analysis {
    bminor::DiagnosticEngine diagnostics;
    bminor::ScopeManager scopes;
    bminor::SemanticAnalyzer analyzer;
    bminor::AstNodePtr program;

    explicit Analysis(const std::string& source)
        : scopes(diagnostics), analyzer(diagnostics, scopes) {
        bminor::Lexer lexer(source, "semantic.bm");
        bminor::Parser parser(lexer.scan_all(), diagnostics);
        program = parser.parse_program();
        if (program) {
            analyzer.analyze(*program);
        }
        diagnostics.finalize();
    }

    bminor::SymbolPtr global(const std::string& name) {
        return scopes.global_scope()->lookup_local(name);
    }

    bminor::Scope* function_scope(const std::string& name) {
        const bminor::SymbolPtr symbol = global(name);
        return symbol ? symbol->inner_scope : nullptr;
    }
};

std::string codes(const bminor::DiagnosticEngine& diagnostics) {
    std::string result;
    for (const bminor::Diagnostic& diagnostic : diagnostics.diagnostics()) {
        if (!result.empty()) {
            result += ",";
        }
        result += bminor::diagnostic_code_id(diagnostic.code);
    }
    return result;
}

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
    require(analysis.diagnostics.empty(), "valid program reports nothing");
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
    require(analysis.diagnostics.empty(), "well formed function reports nothing");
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
    require(analysis.diagnostics.empty(), "matching prototype and definition are not duplicates");
    require(analysis.analyzer.functions_without_definition().empty(),
            "merged function is no longer pending");
}

void test_signature_mismatch_is_reported() {
    Analysis analysis(
        "f: function integer (a: integer);\n"
        "f: function integer (a: boolean) = {\n"
        "  return 0;\n"
        "}\n");

    require(codes(analysis.diagnostics) == "SEM010", "signature mismatch reports SEM010");
    require(analysis.diagnostics.diagnostics().front().severity == bminor::Severity::Error,
            "signature mismatch is an error");
}

void test_double_definition_is_a_duplicate() {
    Analysis analysis(
        "f: function integer () = { return 0; }\n"
        "f: function integer () = { return 1; }\n");

    require(codes(analysis.diagnostics) == "SEM004", "double definition reports SEM004");
}

void test_duplicate_global_variable_is_reported() {
    Analysis analysis(
        "x: integer = 1;\n"
        "x: integer = 2;\n");

    require(codes(analysis.diagnostics) == "SEM004", "duplicate global variable reports SEM004");
}

void test_variable_and_function_with_the_same_name_conflict() {
    Analysis analysis(
        "x: integer = 1;\n"
        "x: function integer () = { return 0; }\n");

    require(codes(analysis.diagnostics) == "SEM004", "name kind conflict reports SEM004");
}

void test_duplicate_parameter_is_reported() {
    Analysis analysis(
        "f: function integer (a: integer, a: boolean) = { return 0; }\n");

    require(codes(analysis.diagnostics) == "SEM004", "duplicate parameter reports SEM004");
}

void test_parameter_shadowing_global_is_a_warning() {
    Analysis analysis(
        "x: integer = 1;\n"
        "f: function integer (x: integer) = { return x; }\n");

    require(codes(analysis.diagnostics) == "SEM007", "parameter shadowing reports SEM007");
    require(analysis.diagnostics.diagnostics().front().severity == bminor::Severity::Warning,
            "shadowing stays a warning");
    require(!analysis.diagnostics.has_errors(), "shadowing does not fail the run");
}

void test_same_parameter_name_in_two_functions_is_fine() {
    Analysis analysis(
        "f: function integer (a: integer) = { return a; }\n"
        "g: function integer (a: integer) = { return a; }\n");

    require(analysis.diagnostics.empty(), "separate functions may reuse parameter names");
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

    std::cout << "Semantic tests passed.\n";
    return 0;
}