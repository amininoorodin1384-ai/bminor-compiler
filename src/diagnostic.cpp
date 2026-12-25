#include "bminor/diagnostic.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>

namespace bminor {

    namespace {

        bool is_lexical(DiagnosticCode code) {
            switch (code) {
                case DiagnosticCode::UnrecognizedCharacter:
                case DiagnosticCode::UnterminatedString:
                case DiagnosticCode::UnterminatedCharacter:
                case DiagnosticCode::UnterminatedBlockComment:
                case DiagnosticCode::StringTooLong:
                case DiagnosticCode::CharacterLiteralLength:
                case DiagnosticCode::IdentifierTooLong:
                    return true;
                default:
                    return false;
            }
        }

        bool same_position(const SourceLocation& left, const SourceLocation& right) {
            return left.filename == right.filename && left.line == right.line &&
                   left.column == right.column;
        }

        std::string json_escape(const std::string& text) {
            std::string escaped;
            escaped.reserve(text.size() + 8);

            for (const char character : text) {
                const unsigned char byte = static_cast<unsigned char>(character);
                switch (character) {
                    case '"': escaped += "\\\""; break;
                    case '\\': escaped += "\\\\"; break;
                    case '\n': escaped += "\\n"; break;
                    case '\r': escaped += "\\r"; break;
                    case '\t': escaped += "\\t"; break;
                    default:
                        if (byte < 0x20) {
                            char buffer[7];
                            std::snprintf(buffer, sizeof(buffer), "\\u%04x", byte);
                            escaped += buffer;
                        } else {
                            escaped += character;
                        }
                        break;
                }
            }
            return escaped;
        }

        std::string number_to_string(std::size_t value) {
            return std::to_string(value);
        }

    }

    const char* severity_name(Severity severity) {
        switch (severity) {
            case Severity::Error: return "error";
            case Severity::Warning: return "warning";
            case Severity::Info: return "info";
        }
        return "error";
    }

    const char* diagnostic_code_id(DiagnosticCode code) {
        switch (code) {
            case DiagnosticCode::UnrecognizedCharacter: return "LEX001";
            case DiagnosticCode::UnterminatedString: return "LEX002";
            case DiagnosticCode::UnterminatedCharacter: return "LEX003";
            case DiagnosticCode::UnterminatedBlockComment: return "LEX004";
            case DiagnosticCode::StringTooLong: return "LEX005";
            case DiagnosticCode::CharacterLiteralLength: return "LEX006";
            case DiagnosticCode::IdentifierTooLong: return "LEX007";
            case DiagnosticCode::UnexpectedToken: return "PAR001";
            case DiagnosticCode::MissingClosingDelimiter: return "PAR002";
            case DiagnosticCode::UndefinedSymbol: return "SEM001";
            case DiagnosticCode::TypeMismatchInAssignment: return "SEM002";
            case DiagnosticCode::TypeMismatchInCall: return "SEM003";
            case DiagnosticCode::DuplicateDeclaration: return "SEM004";
            case DiagnosticCode::WrongArgumentCount: return "SEM005";
            case DiagnosticCode::ReturnTypeMismatch: return "SEM006";
            case DiagnosticCode::ShadowedDeclaration: return "SEM007";
            case DiagnosticCode::UseBeforeInitialization: return "SEM008";
            case DiagnosticCode::UnusedVariable: return "SEM009";
            case DiagnosticCode::IncompatibleFunctionRedefinition: return "SEM010";
            case DiagnosticCode::TypeMismatchInExpression: return "SEM011";
        }
        return "UNKNOWN";
    }

    Severity default_severity(DiagnosticCode code) {
        switch (code) {
            case DiagnosticCode::ShadowedDeclaration:
            case DiagnosticCode::UseBeforeInitialization:
                return Severity::Warning;
            case DiagnosticCode::UnusedVariable:
                return Severity::Info;
            default:
                return Severity::Error;
        }
    }

    void DiagnosticEngine::report(DiagnosticCode code,
                                  SourceLocation location,
                                  std::size_t length,
                                  std::string message) {
        Diagnostic diagnostic;
        diagnostic.severity = default_severity(code);
        diagnostic.code = code;
        diagnostic.message = std::move(message);
        diagnostic.location = std::move(location);
        diagnostic.length = length == 0 ? 1 : length;
        diagnostics_.push_back(std::move(diagnostic));
    }

    const std::vector<Diagnostic>& DiagnosticEngine::diagnostics() const {
        return diagnostics_;
    }

    bool DiagnosticEngine::has_errors() const {
        return std::any_of(diagnostics_.begin(), diagnostics_.end(),
                           [](const Diagnostic& diagnostic) {
                               return diagnostic.severity == Severity::Error;
                           });
    }

    std::size_t DiagnosticEngine::count(Severity severity) const {
        return static_cast<std::size_t>(
            std::count_if(diagnostics_.begin(), diagnostics_.end(),
                          [severity](const Diagnostic& diagnostic) {
                              return diagnostic.severity == severity;
                          }));
    }

    bool DiagnosticEngine::empty() const {
        return diagnostics_.empty();
    }

    void DiagnosticEngine::finalize() {
        std::stable_sort(diagnostics_.begin(), diagnostics_.end(),
                         [](const Diagnostic& left, const Diagnostic& right) {
                             return std::tie(left.location.filename,
                                             left.location.line,
                                             left.location.column,
                                             left.code) <
                                    std::tie(right.location.filename,
                                             right.location.line,
                                             right.location.column,
                                             right.code);
                         });

        std::vector<Diagnostic> unique;
        unique.reserve(diagnostics_.size());
        for (const Diagnostic& diagnostic : diagnostics_) {
            const bool duplicate =
                !unique.empty() &&
                unique.back().code == diagnostic.code &&
                same_position(unique.back().location, diagnostic.location);
            if (!duplicate) {
                unique.push_back(diagnostic);
            }
        }
        diagnostics_ = std::move(unique);

        std::vector<Diagnostic> filtered;
        filtered.reserve(diagnostics_.size());
        for (const Diagnostic& diagnostic : diagnostics_) {
            if (!is_lexical(diagnostic.code)) {
                const bool echoes_lexical_error =
                    std::any_of(diagnostics_.begin(), diagnostics_.end(),
                                [&diagnostic](const Diagnostic& candidate) {
                                    return is_lexical(candidate.code) &&
                                           same_position(candidate.location,
                                                         diagnostic.location);
                                });
                if (echoes_lexical_error) {
                    continue;
                }
            }
            filtered.push_back(diagnostic);
        }
        diagnostics_ = std::move(filtered);
    }

    std::string DiagnosticEngine::to_text(const std::vector<std::string>& source_lines) const {
        std::ostringstream output;

        for (const Diagnostic& diagnostic : diagnostics_) {
            output << diagnostic.location.filename << ':'
                   << diagnostic.location.line << ':'
                   << diagnostic.location.column << ": "
                   << severity_name(diagnostic.severity) << ": ["
                   << diagnostic_code_id(diagnostic.code) << "] "
                   << diagnostic.message << '\n';

            const std::size_t line_index = diagnostic.location.line;
            if (line_index == 0 || line_index > source_lines.size()) {
                continue;
            }
            const std::string& line_text = source_lines[line_index - 1];
            output << "  " << line_text << '\n';

            const std::size_t marker_column = diagnostic.location.column == 0
                                                  ? 0
                                                  : diagnostic.location.column - 1;
            std::string marker = "  ";
            for (std::size_t index = 0; index < marker_column && index < line_text.size(); ++index) {
                marker += line_text[index] == '\t' ? '\t' : ' ';
            }
            marker += '^';
            const std::size_t underline = diagnostic.length > 1 ? diagnostic.length - 1 : 0;
            marker.append(underline, '~');
            output << marker << '\n';
        }

        if (!diagnostics_.empty()) {
            output << diagnostics_.front().location.filename << ": "
                   << count(Severity::Error) << " error"
                   << (count(Severity::Error) == 1 ? "" : "s") << ", "
                   << count(Severity::Warning) << " warning"
                   << (count(Severity::Warning) == 1 ? "" : "s") << ", "
                   << count(Severity::Info) << " info"
                   << (count(Severity::Info) == 1 ? "" : "s") << '\n';
        }

        return output.str();
    }

    std::string DiagnosticEngine::to_json() const {
        const std::string filename =
            diagnostics_.empty() ? std::string() : diagnostics_.front().location.filename;

        std::ostringstream output;
        output << "{\n";
        output << "  \"file\": \"" << json_escape(filename) << "\",\n";
        output << "  \"diagnostics\": [";

        for (std::size_t index = 0; index < diagnostics_.size(); ++index) {
            const Diagnostic& diagnostic = diagnostics_[index];
            output << (index == 0 ? "\n" : ",\n");
            output << "    {\n";
            output << "      \"severity\": \"" << severity_name(diagnostic.severity) << "\",\n";
            output << "      \"code\": \"" << diagnostic_code_id(diagnostic.code) << "\",\n";
            output << "      \"message\": \"" << json_escape(diagnostic.message) << "\",\n";
            output << "      \"line\": " << number_to_string(diagnostic.location.line) << ",\n";
            output << "      \"column\": " << number_to_string(diagnostic.location.column) << ",\n";
            output << "      \"length\": " << number_to_string(diagnostic.length) << "\n";
            output << "    }";
        }

        output << (diagnostics_.empty() ? "],\n" : "\n  ],\n");
        output << "  \"summary\": {\n";
        output << "    \"errors\": " << number_to_string(count(Severity::Error)) << ",\n";
        output << "    \"warnings\": " << number_to_string(count(Severity::Warning)) << ",\n";
        output << "    \"infos\": " << number_to_string(count(Severity::Info)) << "\n";
        output << "  }\n";
        output << "}\n";

        return output.str();
    }

    std::size_t diagnostic_span_length(const std::string& lexeme) {
        if (lexeme.empty()) {
            return 1;
        }
        const std::size_t newline = lexeme.find('\n');
        const std::size_t carriage_return = lexeme.find('\r');
        std::size_t end = lexeme.size();
        if (newline != std::string::npos) {
            end = newline;
        }
        if (carriage_return != std::string::npos && carriage_return < end) {
            end = carriage_return;
        }
        return end == 0 ? 1 : end;
    }

    std::vector<std::string> split_source_lines(const std::string& source) {
        std::vector<std::string> lines;
        std::string current;

        for (const char character : source) {
            if (character == '\n') {
                lines.push_back(current);
                current.clear();
            } else if (character != '\r') {
                current += character;
            }
        }
        lines.push_back(current);

        return lines;
    }

}