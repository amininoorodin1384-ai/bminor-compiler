#include "bminor/completion.hpp"
#include "bminor/diagnostic.hpp"
#include "bminor/highlighter.hpp"
#include "bminor/hover.hpp"
#include "bminor/lexer.hpp"
#include "bminor/parser.hpp"
#include "bminor/semantic.hpp"
#include "bminor/token.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

    void print_usage(const char* program) {
        std::cout << "B-Minor front-end\n"
                  << "Usage:\n"
                  << "  " << program << " --tokens <source-file>\n"
                  << "  " << program << " --parse <source-file> [--diagnostics=json]\n"
                  << "  " << program << " --highlight-ansi <source-file> [--diagnostics=json]\n"
                  << "  " << program << " --highlight-html <source-file> [<output-file>] [--diagnostics=json]\n"
                  << "  " << program << " --check <source-file> [--diagnostics=json]\n"
                  << "  " << program << " --complete <source-file> <line> <column> [--diagnostics=json]\n"
                  << "  " << program << " --hover <source-file> <line> <column> [--diagnostics=json]\n";
    }

    bool read_source_file(const std::string& filename, std::string& source) {
        std::ifstream input(filename, std::ios::binary);
        if (!input) {
            std::cerr << "Cannot open source file: " << filename << '\n';
            return false;
        }
        std::ostringstream buffer;
        buffer << input.rdbuf();
        source = buffer.str();
        return true;
    }

    std::string escape_lexeme(const std::string& lexeme) {
        std::string escaped;
        for (const char character : lexeme) {
            const unsigned char byte = static_cast<unsigned char>(character);
            switch (character) {
                case '\n': escaped += "\\n"; break;
                case '\r': escaped += "\\r"; break;
                case '\t': escaped += "\\t"; break;
                case '"': escaped += "\\\""; break;
                case '\\': escaped += "\\\\"; break;
                default:
                    if (byte < 0x20 || byte == 0x7f) {
                        char buffer[5];
                        std::snprintf(buffer, sizeof(buffer), "\\x%02x", byte);
                        escaped += buffer;
                    } else {
                        escaped += character;
                    }
                    break;
            }
        }
        return escaped;
    }

    void print_ast(const bminor::AstNode& node, int depth) {
        std::cout << std::string(static_cast<std::size_t>(depth) * 2, ' ') << bminor::ast_kind_name(node.kind)
                  << " [" << node.location.filename << ':' << node.location.line << ':' << node.location.column << ']';
        if (!node.value.empty()) {
            std::cout << " \"" << escape_lexeme(node.value) << "\"";
        }
        if (node.type_annotation.has_value()) {
            std::cout << " type=" << *node.type_annotation;
        }
        std::cout << '\n';
        for (const bminor::AstNodePtr& child : node.children) {
            print_ast(*child, depth + 1);
        }
    }

    bminor::DiagnosticCode code_for(const bminor::Token& token) {
        switch (token.reason) {
            case bminor::InvalidReason::UnterminatedString: return bminor::DiagnosticCode::UnterminatedString;
            case bminor::InvalidReason::UnterminatedCharacter: return bminor::DiagnosticCode::UnterminatedCharacter;
            case bminor::InvalidReason::UnterminatedBlockComment: return bminor::DiagnosticCode::UnterminatedBlockComment;
            case bminor::InvalidReason::StringTooLong: return bminor::DiagnosticCode::StringTooLong;
            case bminor::InvalidReason::CharacterLiteralLength: return bminor::DiagnosticCode::CharacterLiteralLength;
            case bminor::InvalidReason::IdentifierTooLong: return bminor::DiagnosticCode::IdentifierTooLong;
            case bminor::InvalidReason::UnrecognizedCharacter:
            case bminor::InvalidReason::None:
            default:
                return bminor::DiagnosticCode::UnrecognizedCharacter;
        }
    }

    std::string message_for(const bminor::Token& token) {
        const std::string lexeme = escape_lexeme(token.lexeme);
        switch (token.reason) {
            case bminor::InvalidReason::UnterminatedString:
                return "unterminated string literal";
            case bminor::InvalidReason::UnterminatedCharacter:
                return "unterminated character literal";
            case bminor::InvalidReason::UnterminatedBlockComment:
                return "unterminated block comment; it runs to the end of the file";
            case bminor::InvalidReason::StringTooLong:
                return "string literal longer than 256 characters";
            case bminor::InvalidReason::CharacterLiteralLength:
                return "character literal must contain exactly one character";
            case bminor::InvalidReason::IdentifierTooLong:
                return "identifier longer than 256 bytes";
            case bminor::InvalidReason::UnrecognizedCharacter:
            case bminor::InvalidReason::None:
            default:
                return "unrecognized character '" + lexeme + "'";
        }
    }

    void report_lexical_errors(const std::vector<bminor::Token>& tokens,
                              bminor::DiagnosticEngine& diagnostics) {
        for (const bminor::Token& token : tokens) {
            if (token.type != bminor::TokenType::Invalid) {
                continue;
            }
            const std::size_t length = bminor::diagnostic_span_length(token.lexeme);
            diagnostics.report(code_for(token), token.location, length, message_for(token));
        }
    }

    bool wants_json(const char* argument) {
        return std::string(argument) == "--diagnostics=json";
    }

    bool parse_position(const std::string& text, std::size_t& value) {
        if (text.empty()) {
            return false;
        }
        for (char character : text) {
            if (character < '0' || character > '9') {
                return false;
            }
        }
        value = static_cast<std::size_t>(std::stoul(text));
        return value >= 1;
    }

    std::string escape_json_text(const std::string& text) {
        std::string escaped;
        for (char character : text) {
            switch (character) {
                case '"': escaped += "\\\""; break;
                case '\\': escaped += "\\\\"; break;
                case '\n': escaped += "\\n"; break;
                case '\t': escaped += "\\t"; break;
                default: escaped += character; break;
            }
        }
        return escaped;
    }

    int run_check(const std::string& filename, const std::string& source, bool json_output) {
        bminor::DiagnosticEngine diagnostics;
        bminor::Lexer lexer(source, filename);
        const std::vector<bminor::Token> tokens = lexer.scan_all();
        report_lexical_errors(tokens, diagnostics);

        bminor::Parser parser(tokens, diagnostics);
        const bminor::AstNodePtr program = parser.parse_program();

        bminor::ScopeManager scopes(diagnostics);
        bminor::SemanticAnalyzer analyzer(diagnostics, scopes);
        if (program) {
            analyzer.analyze(*program);
        }
        diagnostics.finalize();

        if (json_output) {
            std::cout << diagnostics.to_json();
        } else if (!diagnostics.empty()) {
            std::cerr << diagnostics.to_text(bminor::split_source_lines(source));
        }

        if (!json_output) {
            std::cout << scopes.all_symbols().size() << " symbol(s), "
                      << diagnostics.count(bminor::Severity::Error) << " error(s), "
                      << diagnostics.count(bminor::Severity::Warning) << " warning(s), "
                      << diagnostics.count(bminor::Severity::Info) << " info(s)\n";
        }

        return diagnostics.has_errors() ? 1 : 0;
    }

    int run_complete(const std::string& filename, const std::string& source,
                     bminor::SourceLocation position, bool json_output) {
        bminor::CompletionEngine engine(source, filename);
        const bminor::CompletionContext context = engine.context_at(position);
        const std::vector<bminor::CompletionItem> items = engine.complete(position);

        if (json_output) {
            std::cout << "{\"context\":\"" << bminor::completion_context_name(context.kind)
                      << "\",\"prefix\":\"" << escape_json_text(context.prefix) << "\"";
            if (context.expected_type) {
                std::cout << ",\"expected\":\""
                          << escape_json_text(bminor::type_to_string(*context.expected_type)) << "\"";
            }
            std::cout << ",\"items\":[";
            for (std::size_t index = 0; index < items.size(); ++index) {
                if (index != 0) {
                    std::cout << ',';
                }
                std::cout << "{\"name\":\"" << escape_json_text(items[index].name) << "\",\"kind\":\""
                          << bminor::symbol_kind_name(items[index].kind) << "\",\"detail\":\""
                          << escape_json_text(items[index].detail) << "\",\"score\":"
                          << items[index].score << '}';
            }
            std::cout << "]}\n";
            return 0;
        }

        for (const bminor::CompletionItem& item : items) {
            std::cout << item.name << '\t' << bminor::symbol_kind_name(item.kind) << '\t'
                      << item.detail << '\t' << item.score << '\n';
        }
        return 0;
    }

    int run_hover(const std::string& filename, const std::string& source,
                  bminor::SourceLocation position, bool json_output) {
        bminor::CompletionEngine engine(source, filename);
        bminor::HoverProvider provider(engine);
        const std::optional<bminor::HoverInfo> info = provider.at(position);

        if (!info) {
            std::cerr << "no symbol at " << filename << ':' << position.line << ':'
                      << position.column << '\n';
            return 1;
        }

        std::cout << (json_output ? info->to_json() : info->to_text());
        return 0;
    }

}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--help") {
        print_usage(argv[0]);
        return 0;
    }

    if (argc < 3) {
        print_usage(argv[0]);
        return 2;
    }

    const std::string mode = argv[1];
    bool json_output = false;
    std::vector<std::string> positional;
    for (int index = 2; index < argc; ++index) {
        if (wants_json(argv[index])) {
            json_output = true;
        } else {
            positional.push_back(argv[index]);
        }
    }

    if (positional.empty() || positional.size() > 3) {
        print_usage(argv[0]);
        return 2;
    }

    const std::string filename = positional.front();
    const bool writes_html_file = mode == "--highlight-html" && positional.size() == 2;
    const bool takes_position = mode == "--complete" || mode == "--hover";

    if (takes_position && positional.size() != 3) {
        print_usage(argv[0]);
        return 2;
    }
    if (!takes_position && positional.size() == 3) {
        print_usage(argv[0]);
        return 2;
    }
    if (positional.size() == 2 && !writes_html_file) {
        print_usage(argv[0]);
        return 2;
    }

    std::string source;
    if (!read_source_file(filename, source)) {
        return 1;
    }

    if (mode == "--check") {
        return run_check(filename, source, json_output);
    }

    if (takes_position) {
        std::size_t line = 0;
        std::size_t column = 0;
        if (!parse_position(positional[1], line) || !parse_position(positional[2], column)) {
            std::cerr << "line and column must be positive integers\n";
            return 2;
        }
        bminor::SourceLocation position;
        position.filename = filename;
        position.line = line;
        position.column = column;
        return mode == "--hover" ? run_hover(filename, source, position, json_output)
                                 : run_complete(filename, source, position, json_output);
    }

    bminor::Lexer lexer(source, filename);
    const std::vector<bminor::Token> tokens = lexer.scan_all();
    const std::vector<std::string> source_lines = bminor::split_source_lines(source);
    bminor::DiagnosticEngine diagnostics;
    report_lexical_errors(tokens, diagnostics);

    if (mode == "--tokens") {
        for (const bminor::Token& token : tokens) {
            std::cout << token.location.filename << ':'
                      << token.location.line << ':'
                      << token.location.column << ' '
                      << bminor::token_type_name(token.type) << " \""
                      << escape_lexeme(token.lexeme) << "\"";
            if (token.type == bminor::TokenType::Invalid) {
                std::cout << " reason=" << bminor::invalid_reason_name(token.reason);
            }
            std::cout << '\n';
        }
        return diagnostics.has_errors() ? 1 : 0;
    }

    if (mode == "--highlight-ansi" || mode == "--highlight-html") {
        bminor::Parser parser(tokens, diagnostics);
        const bminor::AstNodePtr program = parser.parse_program();
        diagnostics.finalize();

        const std::string highlighted = mode == "--highlight-html"
            ? bminor::highlight_html(source, tokens, program.get())
            : bminor::highlight_ansi(source, tokens, program.get());
        if (writes_html_file) {
            const std::string output_filename = positional.back();
            std::ofstream output(output_filename, std::ios::binary);
            if (!output) {
                std::cerr << "Cannot create HTML output file: " << output_filename << '\n';
                return 1;
            }
            output << highlighted;
            if (!output) {
                std::cerr << "Failed while writing HTML output file: " << output_filename << '\n';
                return 1;
            }
        } else {
            std::cout << highlighted;
        }

        if (json_output) {
            std::cout << diagnostics.to_json();
        } else if (!diagnostics.empty()) {
            std::cerr << diagnostics.to_text(source_lines);
        }
        return diagnostics.has_errors() ? 1 : 0;
    }

    if (mode == "--parse") {
        bminor::Parser parser(tokens, diagnostics);
        const bminor::AstNodePtr program = parser.parse_program();
        diagnostics.finalize();

        if (json_output) {
            std::cout << diagnostics.to_json();
        } else if (!diagnostics.empty()) {
            std::cerr << diagnostics.to_text(source_lines);
        }
        if (program && !json_output) {
            print_ast(*program, 0);
        }
        return diagnostics.has_errors() ? 1 : 0;
    }

    print_usage(argv[0]);
    return 2;
}