#include "semantic_fixture.hpp"

using fixture::Analysis;
using fixture::find_diagnostic;
using fixture::problems;
using fixture::find_all;
using fixture::find_name;
using fixture::require;

namespace {

std::string rendered(const Analysis& analysis, const bminor::AstNode* node) {
    const bminor::TypePtr type = analysis.analyzer.type_of(node);
    return type ? bminor::type_to_string(*type) : std::string("<none>");
}

void test_literal_types_are_annotated() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  a: integer = 1;\n"
        "  b: boolean = true;\n"
        "  c: char = 'x';\n"
        "  d: string = \"hi\";\n"
        "  return a;\n"
        "}\n");

    require(rendered(analysis, find_all(analysis, bminor::AstKind::IntegerLiteral).front()) ==
                "integer", "integer literal");
    require(rendered(analysis, find_all(analysis, bminor::AstKind::BooleanLiteral).front()) ==
                "boolean", "boolean literal");
    require(rendered(analysis, find_all(analysis, bminor::AstKind::CharacterLiteral).front()) ==
                "char", "character literal");
    require(rendered(analysis, find_all(analysis, bminor::AstKind::StringLiteral).front()) ==
                "string", "string literal");
    require(problems(analysis.diagnostics).empty(), "well typed literals report nothing");
}

void test_every_expression_node_carries_an_annotation() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  return 1 + 2 * 3;\n"
        "}\n");

    const std::vector<const bminor::AstNode*> nodes =
        find_all(analysis, bminor::AstKind::BinaryExpression);
    require(nodes.size() == 2, "two binary nodes");
    for (const bminor::AstNode* node : nodes) {
        require(node->type_annotation.has_value(), "binary node is annotated in the AST");
        require(*node->type_annotation == "integer", "binary node annotation text");
    }
}

void test_arithmetic_result_is_integer() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  return 7 / 2;\n"
        "}\n");

    const bminor::AstNode* division =
        find_all(analysis, bminor::AstKind::BinaryExpression, "/").front();
    require(rendered(analysis, division) == "integer", "division yields integer");
    require(problems(analysis.diagnostics).empty(), "integer arithmetic reports nothing");
}

void test_arithmetic_rejects_non_integer() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  return \"a\" + 1;\n"
        "}\n");
    const bminor::Diagnostic& diagnostic = analysis.diagnostics.diagnostics().front();

    require(problems(analysis.diagnostics) == "SEM011", "string arithmetic reports SEM011");
    require(diagnostic.location.column == 10, "caret sits under the offending string");
    require(diagnostic.length == 3, "length covers the string literal");
}

void test_logical_operator_requires_boolean() {
    Analysis analysis(
        "main: function boolean () = {\n"
        "  return 1 && true;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "logical on integer reports SEM011");
}

void test_ordering_operator_accepts_integers_only() {
    Analysis analysis(
        "main: function boolean () = {\n"
        "  return 'a' < 'b';\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "ordering on char reports SEM011");
}

void test_ordering_result_is_boolean() {
    Analysis analysis(
        "main: function boolean () = {\n"
        "  return 1 < 2;\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "integer comparison reports nothing");
    const bminor::AstNode* comparison =
        find_all(analysis, bminor::AstKind::BinaryExpression, "<").front();
    require(rendered(analysis, comparison) == "boolean", "comparison yields boolean");
}

void test_equality_requires_matching_types() {
    Analysis analysis(
        "main: function boolean () = {\n"
        "  return 1 == 'c';\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "mixed equality reports SEM011");
}

void test_equality_rejects_arrays() {
    Analysis analysis(
        "x: array[3] integer = {1, 2, 3};\n"
        "y: array[3] integer = {1, 2, 3};\n"
        "main: function boolean () = {\n"
        "  return x == y;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "array equality reports SEM011");
}

void test_unary_operators_are_checked() {
    Analysis analysis(
        "main: function boolean () = {\n"
        "  return !1;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "logical not on integer reports SEM011");
}

void test_negation_requires_integer() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  return -\"a\";\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "negating a string reports SEM011");
}

void test_assignment_requires_the_exact_type() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  x = \"hi\";\n"
        "  return x;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM002", "assigning string to integer reports SEM002");
}

void test_initializer_must_match_the_declared_type() {
    Analysis analysis(
        "x: integer = \"hi\";\n");

    require(problems(analysis.diagnostics) == "SEM002", "declared type mismatch reports SEM002");
}

void test_char_and_integer_do_not_mix() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  c: char = 'a';\n"
        "  n: integer = c;\n"
        "  return n;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM002", "char to integer reports SEM002");
}

void test_assignment_to_a_function_is_rejected() {
    Analysis analysis(
        "f: function integer () = { return 0; }\n"
        "main: function integer () = {\n"
        "  f = 1;\n"
        "  return 0;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM002", "assigning to a function reports SEM002");
}

void test_call_argument_count_is_checked() {
    Analysis analysis(
        "f: function integer (a: integer) = { return a; }\n"
        "main: function integer () = {\n"
        "  return f(1, 2);\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM005", "extra argument reports SEM005");
}

void test_call_argument_type_is_checked() {
    Analysis analysis(
        "writechar: function integer (c: char) = { return 0; }\n"
        "main: function integer () = {\n"
        "  return writechar(65);\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM003", "integer for char reports SEM003");
}

void test_unsized_array_accepts_a_sized_argument() {
    Analysis analysis(
        "total: function integer (values: array[] integer) = { return values[0]; }\n"
        "main: function integer () = {\n"
        "  numbers: array[4] integer = {1, 2, 3, 4};\n"
        "  return total(numbers);\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "array[] parameter accepts array[4] argument");
}

void test_array_size_mismatch_is_reported() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  wider: array[4] integer = {1, 2, 3, 4};\n"
        "  narrower: array[3] integer = wider;\n"
        "  return 0;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM002", "array[3] versus array[4] reports SEM002");
}

void test_array_parameter_must_be_unsized() {
    Analysis analysis(
        "total: function integer (values: array[3] integer) = { return values[0]; }\n");

    require(problems(analysis.diagnostics).rfind("PAR002", 0) == 0,
            "a sized array parameter is a grammar error, as in B-Minor");
}

void test_return_type_must_match_the_signature() {
    Analysis analysis(
        "f: function integer () = {\n"
        "  return true;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM006", "boolean return from integer function");
}

void test_void_function_cannot_return_a_value() {
    Analysis analysis(
        "v: function void () = {\n"
        "  return 1;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM006", "value return from a void function");
}

void test_value_function_cannot_return_nothing() {
    Analysis analysis(
        "f: function integer () = {\n"
        "  return;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM006", "bare return in an integer function");
}

void test_indexing_requires_an_array() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  return x[0];\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "indexing an integer reports SEM011");
}

void test_index_must_be_an_integer() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  values: array[2] integer = {1, 2};\n"
        "  return values[\"a\"];\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "string index reports SEM011");
}

void test_index_expression_has_the_element_type() {
    Analysis analysis(
        "main: function char () = {\n"
        "  letters: array[3] char = {'a', 'b', 'c'};\n"
        "  return letters[1];\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "char array indexing reports nothing");
    const bminor::AstNode* index = find_all(analysis, bminor::AstKind::IndexExpression).front();
    require(rendered(analysis, index) == "char", "index expression yields the element type");
}

void test_array_initializer_count_is_checked() {
    Analysis analysis("values: array[2] integer = {1, 2, 3};\n");

    require(problems(analysis.diagnostics) == "SEM002", "too many elements reports SEM002");
}

void test_array_initializer_element_type_is_checked() {
    Analysis analysis("values: array[2] integer = {1, \"x\"};\n");

    require(problems(analysis.diagnostics) == "SEM002", "wrong element type reports SEM002");
}

void test_assignment_to_an_array_element_is_checked() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  values: array[2] integer = {1, 2};\n"
        "  values[0] = \"x\";\n"
        "  return 0;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM002", "element assignment checks the value type");
}

void test_array_literal_elements_are_analyzed_once() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  v: integer = 5;\n"
        "  values: array[2] integer = {v, v};\n"
        "  return v;\n"
        "}\n");
    const bminor::SymbolPtr symbol = analysis.function_scope("main")->lookup_local("v");

    require(problems(analysis.diagnostics).empty(), "an array initializer of names is well typed");
    require(symbol->references.size() == 3, "each use is recorded exactly once");
}

void test_condition_must_be_boolean() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  if (1) {\n"
        "    return 0;\n"
        "  }\n"
        "  return 1;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "integer condition reports SEM011");
}

void test_for_condition_must_be_boolean() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  i: integer = 0;\n"
        "  for (i = 0; \"x\"; i = i + 1) {\n"
        "    print i;\n"
        "  }\n"
        "  return 0;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM011", "string for condition reports SEM011");
}

void test_undefined_name_produces_a_single_diagnostic() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  return nope + 1;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM001", "unknown propagates without new errors");
}

void test_unknown_in_assignment_does_not_cascade() {
    Analysis analysis(
        "main: function integer () = {\n"
        "  x: integer = 1;\n"
        "  x = nope;\n"
        "  return x;\n"
        "}\n");

    require(problems(analysis.diagnostics) == "SEM001", "only the undefined name is reported");
}

void test_valid_program_stays_clean() {
    Analysis analysis(
        "count: integer = 3;\n"
        "double: function integer (value: integer) = {\n"
        "  return value * 2;\n"
        "}\n"
        "main: function integer () = {\n"
        "  i: integer = 0;\n"
        "  total: integer = 0;\n"
        "  for (i = 0; i < count; i = i + 1) {\n"
        "    total = total + double(i);\n"
        "  }\n"
        "  if (total > 0) {\n"
        "    print total;\n"
        "  }\n"
        "  return total;\n"
        "}\n");

    require(problems(analysis.diagnostics).empty(), "a correct program reports nothing");
    require(!analysis.diagnostics.has_errors(), "no errors");
}

}

int main() {
    test_literal_types_are_annotated();
    test_every_expression_node_carries_an_annotation();
    test_arithmetic_result_is_integer();
    test_arithmetic_rejects_non_integer();
    test_logical_operator_requires_boolean();
    test_ordering_operator_accepts_integers_only();
    test_ordering_result_is_boolean();
    test_equality_requires_matching_types();
    test_equality_rejects_arrays();
    test_unary_operators_are_checked();
    test_negation_requires_integer();
    test_assignment_requires_the_exact_type();
    test_initializer_must_match_the_declared_type();
    test_char_and_integer_do_not_mix();
    test_assignment_to_a_function_is_rejected();
    test_call_argument_count_is_checked();
    test_call_argument_type_is_checked();
    test_unsized_array_accepts_a_sized_argument();
    test_array_size_mismatch_is_reported();
    test_array_parameter_must_be_unsized();
    test_return_type_must_match_the_signature();
    test_void_function_cannot_return_a_value();
    test_value_function_cannot_return_nothing();
    test_indexing_requires_an_array();
    test_index_must_be_an_integer();
    test_index_expression_has_the_element_type();
    test_array_initializer_count_is_checked();
    test_array_initializer_element_type_is_checked();
    test_assignment_to_an_array_element_is_checked();
    test_array_literal_elements_are_analyzed_once();
    test_condition_must_be_boolean();
    test_for_condition_must_be_boolean();
    test_undefined_name_produces_a_single_diagnostic();
    test_unknown_in_assignment_does_not_cascade();
    test_valid_program_stays_clean();

    std::cout << "Type checking tests passed.\n";
    return 0;
}