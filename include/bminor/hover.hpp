#pragma once

#include "bminor/completion.hpp"
#include "bminor/symbol.hpp"
#include "bminor/token.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace bminor {

    struct HoverInfo {
        std::string name;
        SymbolKind kind = SymbolKind::Variable;
        TypePtr type;
        SourceLocation declaration;
        std::size_t references = 0;
        std::string signature;

        std::string to_text() const;
        std::string to_json() const;
    };

    class HoverProvider {
    public:
        explicit HoverProvider(CompletionEngine& engine);

        std::optional<HoverInfo> at(SourceLocation position) const;

        const Token* identifier_at(SourceLocation position) const;

    private:
        SymbolPtr symbol_for(const Token& token, SourceLocation position) const;

        CompletionEngine& engine_;
        std::vector<Token> tokens_;
    };

}