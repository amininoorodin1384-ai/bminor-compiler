#pragma once

#include <cstddef>
#include <string>

namespace bminor {

    enum class TokenType {
        Identifier,
        Keyword,
        IntegerLiteral,
        StringLiteral,
        CharacterLiteral,
        Operator,
        Separator,
        Invalid,
        EndOfFile
    };

    enum class InvalidReason {
        None,
        UnrecognizedCharacter,
        UnterminatedString,
        UnterminatedCharacter,
        UnterminatedBlockComment,
        StringTooLong,
        CharacterLiteralLength,
        IdentifierTooLong
    };

    struct SourceLocation {
        std::string filename;
        std::size_t line = 1;
        std::size_t column = 1;
    };

    struct Token {
        TokenType type;
        std::string lexeme;
        SourceLocation location;
        InvalidReason reason = InvalidReason::None;
    };

    const char* token_type_name(TokenType type);
    const char* invalid_reason_name(InvalidReason reason);

}
