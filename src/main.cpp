#include "bminor/diagnostic.hpp"
#include "bminor/highlighter.hpp"
#include "bminor/lexer.hpp"
#include "bminor/parser.hpp"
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
                  << "  " << program << " --highlight-html <source-file> [<output-file>] [--diagnostics=json]\n";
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

    if (positional.empty() || positional.size() > 2) {
        print_usage(argv[0]);
        return 2;
    }

    const std::string filename = positional.front();
    const bool writes_html_file = mode == "--highlight-html" && positional.size() == 2;
    if (positional.size() == 2 && !writes_html_file) {
        print_usage(argv[0]);
        return 2;
    }

    std::string source;
    if (!read_source_file(filename, source)) {
        return 1;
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
