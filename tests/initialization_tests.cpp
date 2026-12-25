#include "semantic_fixture.hpp"

using fixture::Analysis;
using fixture::codes;
using fixture::find_diagnostic;
using fixture::problems;
using fixture::require;

namespace {

std::size_t count(const bminor::DiagnosticEngine& diagnostics, bminor::DiagnosticCode code) {
    std::size_t total = 0;
    for (const bminor::Diagnostic& diagnostic : diagnostics.diagnostics()) {
        if (diagnostic.code == code) {
            ++total;
        }
    }
    return total;
}

void test_reading_an_uninitialized_variable_warns() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer;\n"
        "  return x;\n"
        "}\n");
    const bminor::Diagnostic* warning =
        find_diagnostic(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization);

    require(warning != nullptr, "reading an uninitialized variable warns");
    require(warning->severity == bminor::Severity::Warning, "use before initialization is a warning");
    require(warning->location.line == 3, "the warning points at the read, not the declaration");
    require(!analysis.diagnostics.has_errors(), "the warning does not fail the build");
}

void test_initializer_before_the_read_keeps_it_quiet() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  return x;\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "an initialized read reports nothing");
}

void test_assignment_before_the_read_keeps_it_quiet() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer;\n"
        "  x = 4;\n"
        "  return x;\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "assignment counts as initialization");
}

void test_use_before_initialization_is_reported_once() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer;\n"
        "  print x;\n"
        "  print x;\n"
        "  return 0;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization) == 1,
            "the same variable warns only once");
}

void test_self_assignment_reads_before_writing() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer;\n"
        "  x = x + 1;\n"
        "  return x;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization) == 1,
            "the right side reads before the left side is written");
}

void test_parameter_is_initialized_on_entry() {
    Analysis analysis(
        "f: function integer (a: integer) = {\n"
        "  return a;\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "parameters arrive initialized");
}

void test_global_without_initializer_warns_when_read() {
    Analysis analysis(
        "shared: integer;\n"
        "main: function integer () = {\n"
        "  return shared;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization) == 1,
            "an uninitialized global is reported when read");
}

void test_increment_reads_and_writes() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer;\n"
        "  x++;\n"
        "  return 0;\n"
        "}\n");
    const bminor::SymbolPtr symbol = analysis.function_scope("main")->lookup_local("x");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization) == 1,
            "increment reads the old value first");
    require(symbol->is_initialized, "increment leaves the variable initialized");
    require(symbol->is_used, "increment counts as a read");
}

void test_writing_an_array_element_reads_the_array() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  values: array[2] integer;\n"
        "  values[0] = 1;\n"
        "  return 0;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization) == 1,
            "indexing an uninitialized array is a read of that array");
}

void test_unused_variable_is_reported_as_info() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  spare: integer = 1;\n"
        "  return 0;\n"
        "}\n");
    const bminor::Diagnostic* info =
        find_diagnostic(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable);

    require(info != nullptr, "an unread variable is reported");
    require(info->severity == bminor::Severity::Info, "unused variable is informational");
    require(info->location.line == 2 && info->location.column == 3,
            "the info points at the declaration");
    require(info->length == 5, "the info underlines the name");
}

void test_used_variable_is_not_reported() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  used: integer = 1;\n"
        "  return used;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable) == 0,
            "a read variable is not reported");
}

void test_write_only_variable_is_unused() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  sink: integer;\n"
        "  sink = 5;\n"
        "  return 0;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable) == 1,
            "writing without reading is still unused");
    require(count(analysis.diagnostics, bminor::DiagnosticCode::UseBeforeInitialization) == 0,
            "writing does not read");
}

void test_parameter_is_exempt_from_the_unused_warning() {
    Analysis analysis(
        "f: function integer (ignored: integer) = {\n"
        "  return 0;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable) == 0,
            "an unused parameter stays silent");
}

void test_unused_global_is_reported() {
    Analysis analysis("leftover: integer = 7;\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable) == 1,
            "an unread global is reported too");
}

void test_unused_variable_inside_a_block_is_reported() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  if (true) {\n"
        "    buried: integer = 2;\n"
        "  }\n"
        "  return 0;\n"
        "}\n");

    require(count(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable) == 1,
            "block locals are checked as well");
}

void test_initialization_flag_tracks_the_final_state() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer;\n"
        "  y: integer = 0;\n"
        "  x = 2;\n"
        "  return x + y;\n"
        "}\n");
    const bminor::Scope* scope = analysis.function_scope("main");
    const bminor::SymbolPtr x = scope->lookup_local("x");
    const bminor::SymbolPtr y = scope->lookup_local("y");

    require(x->is_initialized, "assigned variable ends up initialized");
    require(x->is_used, "read variable ends up used");
    require(y->is_initialized, "initialized declaration");
    require(problems(analysis.diagnostics).empty(), "no errors or warnings");
    require(codes(analysis.diagnostics).empty(), "no infos either");
}

void test_shadowed_outer_variable_is_unused() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  if (true) {\n"
        "    x: integer = 2;\n"
        "    print x;\n"
        "  }\n"
        "  return 0;\n"
        "}\n");
    const bminor::SymbolPtr outer = analysis.function_scope("main")->lookup_local("x");

    require(problems(analysis.diagnostics) == "SEM007", "inner declaration shadows the outer one");
    require(!outer->is_used, "the outer variable is never read");
    require(count(analysis.diagnostics, bminor::DiagnosticCode::UnusedVariable) == 1,
            "the shadowed outer variable is reported as unused");
}

}

int main() {
    test_reading_an_uninitialized_variable_warns();
    test_initializer_before_the_read_keeps_it_quiet();
    test_assignment_before_the_read_keeps_it_quiet();
    test_use_before_initialization_is_reported_once();
    test_self_assignment_reads_before_writing();
    test_parameter_is_initialized_on_entry();
    test_global_without_initializer_warns_when_read();
    test_increment_reads_and_writes();
    test_writing_an_array_element_reads_the_array();
    test_unused_variable_is_reported_as_info();
    test_used_variable_is_not_reported();
    test_write_only_variable_is_unused();
    test_parameter_is_exempt_from_the_unused_warning();
    test_unused_global_is_reported();
    test_unused_variable_inside_a_block_is_reported();
    test_initialization_flag_tracks_the_final_state();
    test_shadowed_outer_variable_is_unused();

    std::cout << "Initialization tests passed.\n";
    return 0;
}