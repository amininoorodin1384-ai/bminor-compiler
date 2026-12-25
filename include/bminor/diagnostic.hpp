#pragma once

#include "bminor/token.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace bminor {

    enum class Severity {
        Error,
        Warning,
        Info
    };

    enum class DiagnosticCode {
        UnrecognizedCharacter,
        UnterminatedString,
        UnterminatedCharacter,
        UnterminatedBlockComment,
        StringTooLong,
        CharacterLiteralLength,
        IdentifierTooLong,
        UnexpectedToken,
        MissingClosingDelimiter,
        UndefinedSymbol,
        TypeMismatchInAssignment,
        TypeMismatchInCall,
        DuplicateDeclaration,
        WrongArgumentCount,
        ReturnTypeMismatch,
        ShadowedDeclaration,
        UseBeforeInitialization,
        UnusedVariable,
        IncompatibleFunctionRedefinition,
        TypeMismatchInExpression
    };

    const char* severity_name(Severity severity);
    const char* diagnostic_code_id(DiagnosticCode code);
    Severity default_severity(DiagnosticCode code);

    struct Diagnostic {
        Severity severity = Severity::Error;
        DiagnosticCode code = DiagnosticCode::UnexpectedToken;
        std::string message;
        SourceLocation location;
        std::size_t length = 1;
    };

    class DiagnosticEngine {
    public:
        void report(DiagnosticCode code,
                    SourceLocation location,
                    std::size_t length,
                    std::string message);

        const std::vector<Diagnostic>& diagnostics() const;
        bool has_errors() const;
        std::size_t count(Severity severity) const;
        bool empty() const;

        void finalize();

        std::string to_text(const std::vector<std::string>& source_lines) const;
        std::string to_json() const;

    private:
        std::vector<Diagnostic> diagnostics_;
    };

    std::size_t diagnostic_span_length(const std::string& lexeme);

    std::vector<std::string> split_source_lines(const std::string& source);

}