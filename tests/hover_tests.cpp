#include "bminor/completion.hpp"
#include "bminor/hover.hpp"
#include "semantic_fixture.hpp"

#include <optional>
#include <string>

using fixture::require;

namespace {

bminor::SourceLocation at(std::size_t line, std::size_t column) {
    bminor::SourceLocation location;
    location.filename = "hover.bm";
    location.line = line;
    location.column = column;
    return location;
}

const std::string program =
    "limit: integer = 10;\n"
    "double: function integer (value: integer) = {\n"
    "  return value * 2;\n"
    "}\n"
    "main: function integer () = {\n"
    "  limit: integer = 1;\n"
    "  total: integer = double(limit);\n"
    "  return total;\n"
    "}\n";

struct Hovered {
    bminor::CompletionEngine engine;
    bminor::HoverProvider provider;

    explicit Hovered(const std::string& source) : engine(source, "hover.bm"), provider(engine) {}

    std::optional<bminor::HoverInfo> at_position(std::size_t line, std::size_t column) {
        return provider.at(at(line, column));
    }
};

void test_local_variable_hover() {
    Hovered hover(program);
    const auto info = hover.at_position(8, 11);

    require(info.has_value(), "the local variable is found");
    require(info->name == "total", "the name is reported");
    require(info->kind == bminor::SymbolKind::Variable, "the kind is reported");
    require(info->type && bminor::type_to_string(*info->type) == "integer", "the type is reported");
    require(info->declaration.line == 7 && info->declaration.column == 3,
            "the declaration site is reported");
    require(info->signature.empty(), "a variable has no signature");
}

void test_hover_on_the_declaration_matches_the_use() {
    Hovered hover(program);
    const auto declaration = hover.at_position(7, 4);
    const auto use = hover.at_position(8, 11);

    require(declaration.has_value(), "the declaration itself is hoverable");
    require(use.has_value(), "the use is hoverable");
    require(declaration->declaration.line == use->declaration.line &&
                declaration->declaration.column == use->declaration.column,
            "both positions describe the same declaration");
}

void test_parameter_hover() {
    Hovered hover(program);
    const auto info = hover.at_position(3, 11);

    require(info.has_value(), "the parameter is found");
    require(info->name == "value", "the parameter name is reported");
    require(info->kind == bminor::SymbolKind::Parameter, "the parameter kind is reported");
    require(info->declaration.line == 2 && info->declaration.column == 27,
            "the parameter declaration is reported");
}

void test_function_hover_reports_the_signature() {
    Hovered hover(program);
    const auto info = hover.at_position(7, 21);

    require(info.has_value(), "the function is found");
    require(info->name == "double", "the function name is reported");
    require(info->kind == bminor::SymbolKind::Function, "the function kind is reported");
    require(info->signature == "function integer (value: integer)",
            "the signature is rendered with parameter names");
    require(info->declaration.line == 2 && info->declaration.column == 1,
            "the definition site is reported");
}

void test_shadowed_names_report_their_own_declaration() {
    Hovered hover(program);
    const auto global = hover.at_position(1, 2);
    const auto local = hover.at_position(7, 28);

    require(global.has_value() && local.has_value(), "both declarations are hoverable");
    require(global->declaration.line == 1, "the global declaration is line one");
    require(local->declaration.line == 6, "the inner use points at the inner declaration");
    require(global->declaration.line != local->declaration.line,
            "the two same names are told apart");
}

void test_reference_count_is_reported() {
    Hovered hover(program);
    const auto local = hover.at_position(7, 28);

    require(local.has_value(), "the local is found");
    require(local->references == 1, "one reference is recorded for the inner limit");
}

void test_literals_and_types_are_not_symbols() {
    Hovered hover(program);

    require(!hover.at_position(1, 17).has_value(), "a literal is not a symbol");
    require(!hover.at_position(2, 20).has_value(), "a type name is not a symbol");
}

void test_whitespace_reports_nothing() {
    Hovered hover(program);

    require(!hover.at_position(4, 1).has_value(), "an empty line has no symbol");
    require(!hover.at_position(1, 9).has_value(), "a space between tokens has no symbol");
}

void test_undefined_name_reports_nothing() {
    const std::string source =
        "main: function integer () = {\n"
        "  return missing;\n"
        "}\n";
    Hovered hover(source);

    require(!hover.at_position(2, 11).has_value(), "an undefined name has no symbol to describe");
}

void test_text_and_json_renderings() {
    Hovered hover(program);
    const auto info = hover.at_position(7, 21);

    require(info.has_value(), "the function is found");
    const std::string text = info->to_text();
    require(text.find("double") != std::string::npos, "text contains the name");
    require(text.find("signature: function integer (value: integer)") != std::string::npos,
            "text contains the signature");
    require(text.find("declared: hover.bm:2:1") != std::string::npos,
            "text contains the declaration location");

    const std::string json = info->to_json();
    require(json.find("\"name\":\"double\"") != std::string::npos, "json contains the name");
    require(json.find("\"line\":2") != std::string::npos, "json contains the declaration line");
}

void test_global_hover_from_inside_a_function() {
    Hovered hover(program);
    const auto info = hover.at_position(1, 2);

    require(info.has_value(), "the global is found");
    require(info->declaration.line == 1 && info->declaration.column == 1,
            "the global declaration is reported");
    require(info->references == 0, "the shadowed global is never referenced");
}

}

int main() {
    test_local_variable_hover();
    test_hover_on_the_declaration_matches_the_use();
    test_parameter_hover();
    test_function_hover_reports_the_signature();
    test_shadowed_names_report_their_own_declaration();
    test_reference_count_is_reported();
    test_literals_and_types_are_not_symbols();
    test_whitespace_reports_nothing();
    test_undefined_name_reports_nothing();
    test_text_and_json_renderings();
    test_global_hover_from_inside_a_function();

    std::cout << "Hover tests passed.\n";
    return 0;
}