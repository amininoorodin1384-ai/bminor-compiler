#include "bminor/hover.hpp"

#include "bminor/lexer.hpp"

#include <sstream>

namespace bminor {

    namespace {

        bool same_location(const SourceLocation& left, const SourceLocation& right) {
            return left.line == right.line && left.column == right.column;
        }

        void collect_matching(const AstNode& node, const SourceLocation& location,
                              std::vector<const AstNode*>& out) {
            if (same_location(node.location, location)) {
                out.push_back(&node);
            }
            for (const AstNodePtr& child : node.children) {
                if (child) {
                    collect_matching(*child, location, out);
                }
            }
        }

        std::string escape_json(const std::string& text) {
            std::string escaped;
            for (char character : text) {
                switch (character) {
                    case '"': escaped += "\\\""; break;
                    case '\\': escaped += "\\\\"; break;
                    case '\n': escaped += "\\n"; break;
                    case '\r': escaped += "\\r"; break;
                    case '\t': escaped += "\\t"; break;
                    default: escaped += character; break;
                }
            }
            return escaped;
        }

    }

    HoverProvider::HoverProvider(CompletionEngine& engine) : engine_(engine) {
        Lexer lexer(engine_.source_text(), engine_.file_name());
        tokens_ = lexer.scan_all();
    }

    const Token* HoverProvider::identifier_at(SourceLocation position) const {
        for (const Token& token : tokens_) {
            if (token.type != TokenType::Identifier) {
                continue;
            }
            if (token.location.line != position.line) {
                continue;
            }
            const std::size_t end = token.location.column + token.lexeme.size();
            if (position.column >= token.location.column && position.column < end) {
                return &token;
            }
        }
        return nullptr;
    }

    SymbolPtr HoverProvider::symbol_for(const Token& token, SourceLocation position) const {
        SemanticAnalyzer& analyzer = engine_.analyzer();

        if (engine_.program() != nullptr) {
            std::vector<const AstNode*> matches;
            collect_matching(*engine_.program(), token.location, matches);
            for (const AstNode* node : matches) {
                if (node->kind != AstKind::NameExpression) {
                    continue;
                }
                const SymbolPtr symbol = analyzer.symbol_at(node);
                if (symbol) {
                    return symbol;
                }
            }
        }

        for (const SymbolPtr& symbol : analyzer.scopes().all_symbols()) {
            if (symbol && same_location(symbol->definition_loc, token.location)) {
                return symbol;
            }
        }

        const Scope* scope = engine_.scope_at(position);
        const SymbolPtr visible = scope != nullptr ? scope->find_upward(token.lexeme) : nullptr;
        if (visible && visible->name == token.lexeme) {
            return visible;
        }
        return nullptr;
    }

    std::optional<HoverInfo> HoverProvider::at(SourceLocation position) const {
        const Token* token = identifier_at(position);
        if (token == nullptr) {
            return std::nullopt;
        }

        const SymbolPtr symbol = symbol_for(*token, position);
        if (!symbol) {
            return std::nullopt;
        }

        HoverInfo info;
        info.name = symbol->name;
        info.kind = symbol->kind;
        info.type = symbol->type;
        info.declaration = symbol->definition_loc;
        info.references = symbol->references.size();
        if (symbol->type && symbol->type->kind == TypeKind::Function) {
            info.signature = signature_to_string(*symbol->type);
        }
        return info;
    }

    std::string HoverInfo::to_text() const {
        std::ostringstream output;
        output << name << '\n'
               << "  kind: " << symbol_kind_name(kind) << '\n';
        if (!signature.empty()) {
            output << "  signature: " << signature << '\n';
        }
        if (type) {
            output << "  type: " << type_to_string(*type) << '\n';
        }
        output << "  declared: " << declaration.filename << ':' << declaration.line << ':'
               << declaration.column << '\n'
               << "  references: " << references << '\n';
        return output.str();
    }

    std::string HoverInfo::to_json() const {
        std::ostringstream output;
        output << "{\"symbol\":{\"name\":\"" << escape_json(name) << "\",\"kind\":\""
               << symbol_kind_name(kind) << "\"";
        if (type) {
            output << ",\"type\":\"" << escape_json(type_to_string(*type)) << "\"";
        }
        if (!signature.empty()) {
            output << ",\"signature\":\"" << escape_json(signature) << "\"";
        }
        output << ",\"declaration\":{\"file\":\"" << escape_json(declaration.filename)
               << "\",\"line\":" << declaration.line << ",\"column\":" << declaration.column
               << "},\"references\":" << references << "}}\n";
        return output.str();
    }

}