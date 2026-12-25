#pragma once

#include "bminor/ast.hpp"
#include "bminor/diagnostic.hpp"
#include "bminor/semantic.hpp"
#include "bminor/symbol.hpp"
#include "bminor/type.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace bminor {

    enum class CompletionContextKind {
        Expression,
        Type,
        Argument
    };

    const char* completion_context_name(CompletionContextKind kind);

    struct CompletionContext {
        CompletionContextKind kind = CompletionContextKind::Expression;
        std::string prefix;
        std::string callee;
        std::string modifier;
        std::size_t argument_index = 0;
        TypePtr expected_type;
        Scope* scope = nullptr;
        SourceLocation position;
    };

    struct CompletionItem {
        std::string name;
        SymbolKind kind = SymbolKind::Variable;
        TypePtr type;
        std::string detail;
        int scope_distance = 0;
        int score = 0;
    };

    class CompletionEngine {
    public:
        CompletionEngine(std::string source, std::string file);

        CompletionContext context_at(SourceLocation position);

        std::vector<CompletionItem> complete(SourceLocation position);

        const std::vector<std::string>& lines() const;
        const std::string& source_text() const;
        const std::string& file_name() const;
        const AstNode* program() const;
        Scope* scope_at(SourceLocation position) const;

        SemanticAnalyzer& analyzer();

    private:
        static std::string repaired(const std::string& text);
        std::string text_before(SourceLocation position) const;
        std::string typed_prefix(SourceLocation position) const;
        Scope* scope_at_position(SourceLocation position) const;
        std::size_t offset_of(SourceLocation position) const;
        std::size_t matching_brace(std::size_t opening) const;
        std::vector<CompletionItem> visible_items(Scope* scope) const;
        std::vector<CompletionItem> type_items(const CompletionContext& context) const;
        void score_and_filter(std::vector<CompletionItem>& items, const std::string& prefix,
                              const TypePtr& expected) const;

        std::string source_;
        std::string file_;
        std::vector<std::string> lines_;
        DiagnosticEngine diagnostics_;
        ScopeManager scopes_;
        SemanticAnalyzer analyzer_;
        AstNodePtr program_;
    };

}