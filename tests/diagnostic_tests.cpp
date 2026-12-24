#include "bminor/diagnostic.hpp"
#include "bminor/lexer.hpp"
#include "bminor/parser.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "Test failed: " << message << '\n';
        std::exit(1);
    }
}

bminor::DiagnosticEngine analyze(const std::string& source, const std::string& filename = "test.bm") {
    bminor::DiagnosticEngine diagnostics;
    bminor::Lexer lexer(source, filename);
    const std::vector<bminor::Token> tokens = lexer.scan_all();

    for (const bminor::Token& token : tokens) {
        if (token.type != bminor::TokenType::Invalid) {
            continue;
        }
        bminor::DiagnosticCode code = bminor::DiagnosticCode::UnrecognizedCharacter;
        switch (token.reason) {
            case bminor::InvalidReason::UnterminatedString: code = bminor::DiagnosticCode::UnterminatedString; break;
            case bminor::InvalidReason::UnterminatedCharacter: code = bminor::DiagnosticCode::UnterminatedCharacter; break;
            case bminor::InvalidReason::UnterminatedBlockComment: code = bminor::DiagnosticCode::UnterminatedBlockComment; break;
            case bminor::InvalidReason::StringTooLong: code = bminor::DiagnosticCode::StringTooLong; break;
            case bminor::InvalidReason::CharacterLiteralLength: code = bminor::DiagnosticCode::CharacterLiteralLength; break;
            case bminor::InvalidReason::IdentifierTooLong: code = bminor::DiagnosticCode::IdentifierTooLong; break;
            default: break;
        }
        const std::size_t length = bminor::diagnostic_span_length(token.lexeme);
        diagnostics.report(code, token.location, length, bminor::diagnostic_code_id(code));
    }

    bminor::Parser parser(tokens, diagnostics);
    parser.parse_program();
    diagnostics.finalize();

    return diagnostics;
}

void require_single(const bminor::DiagnosticEngine& diagnostics,
                    bminor::DiagnosticCode code,
                    std::size_t line,
                    std::size_t column,
                    std::size_t length,
                    const std::string& label) {
    require(diagnostics.diagnostics().size() == 1,
            label + ": expected exactly one diagnostic");
    const bminor::Diagnostic& diagnostic = diagnostics.diagnostics().front();
    require(diagnostic.code == code, label + ": diagnostic class");
    require(diagnostic.location.line == line, label + ": line");
    require(diagnostic.location.column == column, label + ": column");
    require(diagnostic.length == length, label + ": span length");
    require(diagnostic.severity == bminor::Severity::Error, label + ": severity is error");
}

void test_unterminated_string() {
    require_single(analyze("x: integer = \"abc;\n"),
                   bminor::DiagnosticCode::UnterminatedString, 1, 14, 5,
                   "unterminated string");
}

void test_unrecognized_character() {
    require_single(analyze("y: integer = @;\n"),
                   bminor::DiagnosticCode::UnrecognizedCharacter, 1, 14, 1,
                   "unrecognized character");
}

void test_character_literal_length() {
    require_single(analyze("a: char = 'ab';\n"),
                   bminor::DiagnosticCode::CharacterLiteralLength, 1, 11, 4,
                   "multi-character literal");
}

void test_string_too_long() {
    require_single(analyze("s: string = \"" + std::string(300, 'x') + "\";\n"),
                   bminor::DiagnosticCode::StringTooLong, 1, 13, 302,
                   "string literal too long");
}

void test_identifier_too_long() {
    require_single(analyze(std::string(300, 'i') + ": integer = 1;\n"),
                   bminor::DiagnosticCode::IdentifierTooLong, 1, 1, 300,
                   "identifier too long");
}

void test_unterminated_block_comment_span_is_clamped_to_first_line() {
    const bminor::DiagnosticEngine diagnostics =
        analyze("x: integer = 1;\n/* never closed\nmore text here;\n");
    require(diagnostics.diagnostics().size() == 1,
            "unterminated block comment reports once");
    const bminor::Diagnostic& diagnostic = diagnostics.diagnostics().front();
    require(diagnostic.code == bminor::DiagnosticCode::UnterminatedBlockComment,
            "unterminated block comment class");
    require(diagnostic.location.line == 2 && diagnostic.location.column == 1,
            "unterminated block comment location");
    require(diagnostic.length == 15, "unterminated block comment span stays on its first line");
}

void test_no_cascading_reports_for_one_invalid_token() {
    const bminor::DiagnosticEngine diagnostics = analyze("main: function integer () = { y = @; return 0; }\n");
    require(diagnostics.diagnostics().size() == 1,
            "one invalid token produces exactly one diagnostic");
    require(diagnostics.diagnostics().front().code == bminor::DiagnosticCode::UnrecognizedCharacter,
            "surviving diagnostic is the lexical one");
}

void test_diagnostics_are_sorted_by_source_position() {
    const bminor::DiagnosticEngine diagnostics =
        analyze("a: integer = 1;\nb: integer = 2;\nc: integer = @;\nd: integer = 4;\ne: integer = @;\n");
    require(diagnostics.diagnostics().size() == 2, "two invalid tokens report twice");
    require(diagnostics.diagnostics()[0].location.line < diagnostics.diagnostics()[1].location.line,
            "diagnostics are ordered by line");
}

void test_duplicate_reports_are_collapsed() {
    bminor::DiagnosticEngine diagnostics;
    bminor::SourceLocation location{"dup.bm", 3, 7};
    diagnostics.report(bminor::DiagnosticCode::UnrecognizedCharacter, location, 1, "first");
    diagnostics.report(bminor::DiagnosticCode::UnrecognizedCharacter, location, 1, "second");
    diagnostics.finalize();
    require(diagnostics.diagnostics().size() == 1, "identical position and class is reported once");
}

void test_severity_table() {
    require(bminor::default_severity(bminor::DiagnosticCode::DuplicateDeclaration) ==
                bminor::Severity::Error,
            "duplicate declaration is an error");
    require(bminor::default_severity(bminor::DiagnosticCode::ShadowedDeclaration) ==
                bminor::Severity::Warning,
            "shadowing is a warning");
    require(bminor::default_severity(bminor::DiagnosticCode::UseBeforeInitialization) ==
                bminor::Severity::Warning,
            "use before initialization is a warning");
    require(bminor::default_severity(bminor::DiagnosticCode::UnusedVariable) ==
                bminor::Severity::Info,
            "unused variable is informational");
}

void test_warnings_do_not_count_as_errors() {
    bminor::DiagnosticEngine diagnostics;
    diagnostics.report(bminor::DiagnosticCode::ShadowedDeclaration, {"w.bm", 1, 1}, 3, "shadows");
    diagnostics.finalize();
    require(!diagnostics.has_errors(), "warnings alone do not fail the run");
    require(diagnostics.count(bminor::Severity::Warning) == 1, "warning is counted");
}

void test_json_output_is_escaped() {
    bminor::DiagnosticEngine diagnostics;
    diagnostics.report(bminor::DiagnosticCode::UnrecognizedCharacter,
                       {"bin.bm", 1, 3}, 1, "raw byte '\x01' and quote \" here");
    diagnostics.finalize();

    const std::string json = diagnostics.to_json();
    require(json.find("\\u0001") != std::string::npos, "control byte is escaped");
    require(json.find("\\\"") != std::string::npos, "quote is escaped");
    require(json.find("\"code\": \"LEX001\"") != std::string::npos, "code appears in JSON");
    require(json.find("\"length\": 1") != std::string::npos, "length appears in JSON");
    require(json.find("\"summary\"") != std::string::npos, "summary appears in JSON");
}

void test_clean_input_produces_no_diagnostics() {
    const bminor::DiagnosticEngine diagnostics =
        analyze("main: function integer () = { x: integer = 1; return x; }\n");
    require(diagnostics.empty(), "valid program reports nothing");
    require(!diagnostics.has_errors(), "valid program has no errors");
}

void test_text_output_points_at_the_span() {
    bminor::DiagnosticEngine diagnostics;
    diagnostics.report(bminor::DiagnosticCode::UnrecognizedCharacter, {"t.bm", 1, 5}, 3, "bad thing");
    diagnostics.finalize();

    const std::string text = diagnostics.to_text({"abc  xyz"});
    require(text.find("t.bm:1:5: error: [LEX001] bad thing") != std::string::npos,
            "text output header");
    require(text.find("^~~") != std::string::npos, "text output underlines the span");
    require(text.find("1 error, 0 warnings, 0 infos") != std::string::npos,
            "text output ends with a summary");
}

}

int main() {
    test_unterminated_string();
    test_unrecognized_character();
    test_character_literal_length();
    test_string_too_long();
    test_identifier_too_long();
    test_unterminated_block_comment_span_is_clamped_to_first_line();
    test_no_cascading_reports_for_one_invalid_token();
    test_diagnostics_are_sorted_by_source_position();
    test_duplicate_reports_are_collapsed();
    test_severity_table();
    test_warnings_do_not_count_as_errors();
    test_json_output_is_escaped();
    test_clean_input_produces_no_diagnostics();
    test_text_output_points_at_the_span();

    std::cout << "Diagnostic tests passed.\n";
    return 0;
}
