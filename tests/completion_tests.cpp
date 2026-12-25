#include "bminor/completion.hpp"
#include "semantic_fixture.hpp"

#include <string>
#include <vector>

using fixture::require;

namespace {

using bminor::CompletionContextKind;
using bminor::CompletionEngine;
using bminor::CompletionItem;
bminor::SourceLocation at(std::size_t line, std::size_t column) {
    bminor::SourceLocation location;
    location.filename = "completion.bm";
    location.line = line;
    location.column = column;
    return location;
}

bool offers(const std::vector<CompletionItem>& items, const std::string& name) {
    for (const CompletionItem& item : items) {
        if (item.name == name) {
            return true;
        }
    }
    return false;
}

std::string joined(const std::vector<CompletionItem>& items) {
    std::string result;
    for (const CompletionItem& item : items) {
        if (!result.empty()) {
            result += ",";
        }
        result += item.name;
    }
    return result;
}

const std::string program =
    "limit: integer = 10;\n"
    "helper: function integer (value: integer) = {\n"
    "  hidden: integer = 1;\n"
    "  return hidden + value;\n"
    "}\n"
    "main: function integer () = {\n"
    "  counter: integer = 0;\n"
    "  label: char = 'a';\n"
    "  counter = 1;\n"
    "  return counter;\n"
    "}\n";

void test_expression_context_offers_visible_symbols() {
    CompletionEngine engine(program, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(9, 3));

    require(offers(items, "counter"), "local variable is offered");
    require(offers(items, "label"), "another local variable is offered");
    require(offers(items, "limit"), "global variable is visible inside a function");
    require(offers(items, "helper"), "global function is visible inside a function");
    require(offers(items, "main"), "the function itself is visible");
}

void test_symbols_of_another_function_are_not_offered() {
    CompletionEngine engine(program, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(9, 3));

    require(!offers(items, "hidden"), "a local of another function stays out of scope");
    require(!offers(items, "value"), "a parameter of another function stays out of scope");
}

void test_prefix_filters_the_list() {
    CompletionEngine engine(program, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(9, 8));

    require(items.size() == 1, "only one symbol starts with counter");
    require(joined(items) == "counter", "the prefix selects the counter variable");
}

void test_prefix_is_read_from_the_line() {
    const std::string source =
        "main: function integer () = {\n"
        "  counter: integer = 0;\n"
        "  count: integer = 1;\n"
        "  cou\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(4, 6));

    require(items.size() == 2, "both counters match the prefix");
    require(joined(items) == "count,counter", "alphabetical order for equal scores");
}

void test_fuzzy_match_finds_scattered_letters() {
    const std::string source =
        "main: function integer () = {\n"
        "  counter: integer = 0;\n"
        "  cnt\n"
        "  return counter;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(3, 6));

    require(offers(items, "counter"), "cnt still finds counter through a subsequence match");
}

void test_prefix_match_ranks_above_fuzzy_match() {
    const std::string source =
        "main: function integer () = {\n"
        "  counter: integer = 0;\n"
        "  char_output_units: integer = 1;\n"
        "  cou\n"
        "  return counter;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(4, 6));

    require(offers(items, "counter"), "the prefix match is offered");
    require(offers(items, "char_output_units"), "the fuzzy match is offered too");
    require(items.front().name == "counter", "a real prefix match ranks first");
    require(items.front().score > items.back().score, "the prefix match scores higher");
}

void test_block_scope_sees_outer_locals() {
    const std::string source =
        "main: function integer () = {\n"
        "  outer: integer = 1;\n"
        "  if (true) {\n"
        "    inner: integer = 2;\n"
        "    \n"
        "  }\n"
        "  return 0;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(5, 5));

    require(offers(items, "inner"), "the block sees its own declaration");
    require(offers(items, "outer"), "the block sees the enclosing declaration");
}

void test_inner_declaration_wins_over_the_outer_one() {
    const std::string source =
        "main: function integer () = {\n"
        "  shadow: integer = 1;\n"
        "  if (true) {\n"
        "    shadow: char = 'a';\n"
        "    \n"
        "  }\n"
        "  return 0;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(5, 5));

    std::size_t matches = 0;
    std::string detail;
    for (const CompletionItem& item : items) {
        if (item.name == "shadow") {
            ++matches;
            detail = item.detail;
        }
    }
    require(matches == 1, "the shadowed name is offered once");
    require(detail == "char", "the offer describes the innermost declaration");
}

void test_type_context_offers_the_builtin_types() {
    const std::string source =
        "main: function integer () = {\n"
        "  x: \n"
        "  return 0;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const auto context = engine.context_at(at(2, 6));

    require(context.kind == CompletionContextKind::Type, "position after a colon is a type context");
    const std::vector<CompletionItem> items = engine.complete(at(2, 6));
    require(offers(items, "integer"), "integer is offered");
    require(offers(items, "boolean"), "boolean is offered");
    require(offers(items, "char"), "char is offered");
    require(offers(items, "string"), "string is offered");
    require(!offers(items, "counter"), "variables are not offered where a type belongs");
}

void test_type_context_survives_a_partial_type_name() {
    const std::string source =
        "main: function integer () = {\n"
        "  x: integ\n"
        "  return 0;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const auto context = engine.context_at(at(2, 11));

    require(context.kind == CompletionContextKind::Type, "a partial type name stays a type context");
    require(context.prefix == "integ", "the partial name is the prefix");
    const std::vector<CompletionItem> items = engine.complete(at(2, 11));
    require(joined(items) == "integer", "only integer matches integ");
}

void test_type_context_offers_void_after_function() {
    const std::string source =
        "f: function \n";
    CompletionEngine engine(source, "completion.bm");
    const auto context = engine.context_at(at(1, 13));

    require(context.kind == CompletionContextKind::Type, "position after function is a type context");
    const std::vector<CompletionItem> items = engine.complete(at(1, 13));
    require(offers(items, "void"), "void is valid as a return type");
    require(offers(items, "integer"), "integer is valid as a return type");
}

void test_argument_context_uses_the_parameter_type() {
    const std::string source =
        "writechar: function integer (c: char) = { return 0; }\n"
        "main: function integer () = {\n"
        "  number: integer = 5;\n"
        "  letter: char = 'a';\n"
        "  number = writechar(\n"
        "  return 0;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const auto context = engine.context_at(at(5, 24));

    require(context.kind == CompletionContextKind::Argument, "inside the call is an argument context");
    require(context.callee == "writechar", "the callee name is recovered");
    require(context.argument_index == 1, "we are on the first argument");
    require(context.expected_type && bminor::type_to_string(*context.expected_type) == "char",
            "the expected type comes from the signature");

    const std::vector<CompletionItem> items = engine.complete(at(5, 24));
    require(offers(items, "letter"), "a char argument is offered");
    require(!offers(items, "number"), "an integer argument is filtered out");
}

void test_second_argument_uses_the_second_parameter() {
    const std::string source =
        "mix: function integer (a: char, b: integer) = { return 0; }\n"
        "main: function integer () = {\n"
        "  number: integer = 5;\n"
        "  letter: char = 'a';\n"
        "  number = mix(letter, \n"
        "  return 0;\n"
        "}\n";
    CompletionEngine engine(source, "completion.bm");
    const auto context = engine.context_at(at(5, 26));

    require(context.argument_index == 2, "the comma moves the argument index forward");
    require(context.expected_type && bminor::type_to_string(*context.expected_type) == "integer",
            "the second parameter type is expected");

    const std::vector<CompletionItem> items = engine.complete(at(5, 26));
    require(offers(items, "number"), "an integer argument is offered");
    require(!offers(items, "letter"), "a char argument is filtered out");
}

void test_completion_survives_incomplete_code() {
    const std::string source =
        "limit: integer = 10;\n"
        "main: function integer () = {\n"
        "  counter: integer = 0;\n"
        "  counter = limit + cou\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> wide = engine.complete(at(4, 21));

    require(offers(wide, "counter"), "the scope is rebuilt despite the syntax error");
    require(offers(wide, "limit"), "the global declaration survives the syntax error");

    const std::vector<CompletionItem> typed = engine.complete(at(4, 24));
    require(offers(typed, "counter"), "a half typed identifier still gets suggestions");
    require(!offers(typed, "limit"), "the half typed prefix narrows the list");
}

void test_unclosed_block_still_offers_symbols() {
    const std::string source =
        "main: function integer () = {\n"
        "  total: integer = 0;\n"
        "  \n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(3, 3));

    require(offers(items, "total"), "the local is suggested inside an unclosed block");
}

void test_global_scope_offers_only_globals() {
    const std::string source =
        "shared: integer = 1;\n"
        "compute: function integer (input: integer) = {\n"
        "  local: integer = 2;\n"
        "  return local + input;\n"
        "}\n"
        "s\n";
    CompletionEngine engine(source, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(6, 2));

    require(offers(items, "shared"), "globals are offered at global scope");
    require(!offers(items, "local"), "a function local is not visible at global scope");
    require(!offers(items, "input"), "a parameter is not visible at global scope");
}

void test_parameters_are_offered_inside_the_body() {
    CompletionEngine engine(program, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(4, 10));

    require(offers(items, "value"), "the parameter is offered inside its own function");
    require(offers(items, "hidden"), "the local above the cursor is offered");
}

void test_items_carry_a_rendered_detail() {
    CompletionEngine engine(program, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(9, 3));

    for (const CompletionItem& item : items) {
        if (item.name == "helper") {
            require(item.detail == "function integer (value: integer)",
                    "a function is described by its signature");
            require(item.kind == bminor::SymbolKind::Function, "function kind is reported");
        }
        if (item.name == "limit") {
            require(item.detail == "integer", "a variable is described by its type");
        }
    }
}

void test_scores_are_ordered() {
    CompletionEngine engine(program, "completion.bm");
    const std::vector<CompletionItem> items = engine.complete(at(9, 3));

    require(items.size() > 1, "several suggestions");
    for (std::size_t index = 1; index < items.size(); ++index) {
        require(items[index - 1].score >= items[index].score, "scores never increase down the list");
    }
}

}

int main() {
    test_expression_context_offers_visible_symbols();
    test_symbols_of_another_function_are_not_offered();
    test_prefix_filters_the_list();
    test_prefix_is_read_from_the_line();
    test_fuzzy_match_finds_scattered_letters();
    test_prefix_match_ranks_above_fuzzy_match();
    test_block_scope_sees_outer_locals();
    test_inner_declaration_wins_over_the_outer_one();
    test_type_context_offers_the_builtin_types();
    test_type_context_survives_a_partial_type_name();
    test_type_context_offers_void_after_function();
    test_argument_context_uses_the_parameter_type();
    test_second_argument_uses_the_second_parameter();
    test_completion_survives_incomplete_code();
    test_unclosed_block_still_offers_symbols();
    test_global_scope_offers_only_globals();
    test_parameters_are_offered_inside_the_body();
    test_items_carry_a_rendered_detail();
    test_scores_are_ordered();

    std::cout << "Completion tests passed.\n";
    return 0;
}