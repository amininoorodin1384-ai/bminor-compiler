#include "bminor/completion.hpp"

#include "bminor/lexer.hpp"
#include "bminor/parser.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_set>
#include <utility>

namespace bminor {

    namespace {

        bool is_identifier_char(char character) {
            return std::isalnum(static_cast<unsigned char>(character)) != 0 || character == '_';
        }

        bool is_identifier_start(char character) {
            return std::isalpha(static_cast<unsigned char>(character)) != 0 || character == '_';
        }

        std::string to_lower(std::string text) {
            for (char& character : text) {
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            }
            return text;
        }

        bool has_prefix(const std::string& name, const std::string& prefix) {
            return name.size() >= prefix.size() && name.compare(0, prefix.size(), prefix) == 0;
        }

        bool is_subsequence(const std::string& needle, const std::string& haystack) {
            std::size_t index = 0;
            for (char character : haystack) {
                if (index < needle.size() &&
                    std::tolower(static_cast<unsigned char>(character)) ==
                        std::tolower(static_cast<unsigned char>(needle[index]))) {
                    ++index;
                }
            }
            return index == needle.size();
        }

        int match_score(const std::string& name, const std::string& prefix) {
            if (prefix.empty()) {
                return 100;
            }
            if (has_prefix(name, prefix)) {
                return 100;
            }
            if (has_prefix(to_lower(name), to_lower(prefix))) {
                return 80;
            }
            if (is_subsequence(prefix, name)) {
                return 40;
            }
            return 0;
        }

        bool is_compatible(const TypePtr& from, const TypePtr& to) {
            if (!from || !to) {
                return true;
            }
            if (is_unknown(*from) || is_unknown(*to)) {
                return true;
            }
            if (from->kind == TypeKind::Array && to->kind == TypeKind::Array) {
                if (!is_compatible(from->element, to->element)) {
                    return false;
                }
                if (from->has_array_size && to->has_array_size) {
                    return from->array_size == to->array_size;
                }
                return true;
            }
            return types_equal(*from, *to);
        }

        std::string ends_with_word(const std::string& text, const std::string& word) {
            if (text.size() < word.size()) {
                return {};
            }
            if (text.compare(text.size() - word.size(), word.size(), word) != 0) {
                return {};
            }
            if (text.size() > word.size()) {
                const char before = text[text.size() - word.size() - 1];
                if (is_identifier_char(before)) {
                    return {};
                }
            }
            return word;
        }

    }

    const char* completion_context_name(CompletionContextKind kind) {
        switch (kind) {
            case CompletionContextKind::Expression: return "expression";
            case CompletionContextKind::Type: return "type";
            case CompletionContextKind::Argument: return "argument";
        }
        return "expression";
    }

    CompletionEngine::CompletionEngine(std::string source, std::string file)
        : source_(std::move(source)),
          file_(std::move(file)),
          scopes_(diagnostics_),
          analyzer_(diagnostics_, scopes_) {
        std::string current;
        for (char character : source_) {
            if (character == '\n') {
                lines_.push_back(current);
                current.clear();
            } else if (character != '\r') {
                current.push_back(character);
            }
        }
        lines_.push_back(current);

        const std::string analysis_source = repaired(source_);
        Lexer lexer(analysis_source, file_);
        Parser parser(lexer.scan_all(), diagnostics_);
        program_ = parser.parse_program();
        if (program_) {
            analyzer_.analyze(*program_);
        }
    }

    std::string CompletionEngine::repaired(const std::string& text) {
        int depth = 0;
        bool in_string = false;
        bool in_character = false;
        char last_meaningful = 0;

        for (std::size_t index = 0; index < text.size(); ++index) {
            const char character = text[index];
            if (character == '\\' && (in_string || in_character)) {
                ++index;
                continue;
            }
            if (character == '"' && !in_character) {
                in_string = !in_string;
                continue;
            }
            if (character == '\'' && !in_string) {
                in_character = !in_character;
                continue;
            }
            if (in_string || in_character) {
                continue;
            }
            if (!std::isspace(static_cast<unsigned char>(character))) {
                last_meaningful = character;
            }
            if (character == '{') {
                ++depth;
            } else if (character == '}') {
                if (depth > 0) {
                    --depth;
                }
            }
        }

        std::string result = text;
        if (!result.empty() && result.back() != '\n') {
            result.push_back('\n');
        }
        if (last_meaningful != 0 && last_meaningful != ';' && last_meaningful != '{' &&
            last_meaningful != '}' && last_meaningful != ':') {
            result += ";\n";
        }
        for (int index = 0; index < depth; ++index) {
            result += "}\n";
        }
        return result;
    }

    const std::vector<std::string>& CompletionEngine::lines() const {
        return lines_;
    }

    const std::string& CompletionEngine::source_text() const {
        return source_;
    }

    const std::string& CompletionEngine::file_name() const {
        return file_;
    }

    const AstNode* CompletionEngine::program() const {
        return program_.get();
    }

    Scope* CompletionEngine::scope_at(SourceLocation position) const {
        return scope_at_position(position);
    }

    SemanticAnalyzer& CompletionEngine::analyzer() {
        return analyzer_;
    }

    std::string CompletionEngine::text_before(SourceLocation position) const {
        std::string text;
        for (std::size_t index = 0; index + 1 < position.line && index < lines_.size(); ++index) {
            text += lines_[index];
            text.push_back('\n');
        }
        if (position.line >= 1 && position.line <= lines_.size()) {
            const std::string& line = lines_[position.line - 1];
            const std::size_t limit =
                position.column > line.size() + 1 ? line.size() : position.column - 1;
            text += line.substr(0, limit);
        }
        return text;
    }

    std::string CompletionEngine::typed_prefix(SourceLocation position) const {
        if (position.line < 1 || position.line > lines_.size()) {
            return {};
        }
        const std::string& line = lines_[position.line - 1];
        std::size_t limit =
            position.column > line.size() + 1 ? line.size() : position.column - 1;
        if (limit > line.size()) {
            limit = line.size();
        }

        std::size_t start = limit;
        while (start > 0 && is_identifier_char(line[start - 1])) {
            --start;
        }
        if (start < limit && !is_identifier_start(line[start])) {
            return {};
        }
        return line.substr(start, limit - start);
    }

    std::size_t CompletionEngine::offset_of(SourceLocation position) const {
        std::size_t offset = 0;
        for (std::size_t line = 1; line < position.line && line <= lines_.size(); ++line) {
            offset += lines_[line - 1].size() + 1;
        }
        if (position.line >= 1 && position.line <= lines_.size()) {
            const std::size_t column = position.column < 1 ? 1 : position.column;
            const std::size_t within = column - 1;
            offset += within > lines_[position.line - 1].size() ? lines_[position.line - 1].size()
                                                                : within;
        }
        return offset > source_.size() ? source_.size() : offset;
    }

    std::size_t CompletionEngine::matching_brace(std::size_t opening) const {
        if (opening >= source_.size() || source_[opening] != '{') {
            return source_.size();
        }
        int depth = 0;
        bool in_string = false;
        bool in_character = false;

        for (std::size_t index = opening; index < source_.size(); ++index) {
            const char character = source_[index];
            if (character == '\\' && (in_string || in_character)) {
                ++index;
                continue;
            }
            if (character == '"' && !in_character) {
                in_string = !in_string;
                continue;
            }
            if (character == '\'' && !in_string) {
                in_character = !in_character;
                continue;
            }
            if (in_string || in_character) {
                continue;
            }
            if (character == '{') {
                ++depth;
            } else if (character == '}') {
                --depth;
                if (depth == 0) {
                    return index;
                }
            }
        }
        return source_.size();
    }

    Scope* CompletionEngine::scope_at_position(SourceLocation position) const {
        const std::size_t cursor = offset_of(position);
        Scope* best_scope = nullptr;
        std::size_t best_start = 0;

        std::vector<const AstNode*> pending;
        if (program_) {
            pending.push_back(program_.get());
        }

        while (!pending.empty()) {
            const AstNode* node = pending.back();
            pending.pop_back();
            if (node == nullptr) {
                continue;
            }
            for (const AstNodePtr& child : node->children) {
                if (child) {
                    pending.push_back(child.get());
                }
            }
            if (node->kind != AstKind::BlockStatement) {
                continue;
            }
            Scope* scope = analyzer_.scope_at(node);
            if (scope == nullptr) {
                continue;
            }
            const std::size_t start = offset_of(node->location);
            const std::size_t end = matching_brace(start);
            if (start > cursor || cursor > end) {
                continue;
            }
            if (best_scope == nullptr || start > best_start) {
                best_scope = scope;
                best_start = start;
            }
        }

        return best_scope != nullptr ? best_scope : scopes_.global_scope();
    }

    std::vector<CompletionItem> CompletionEngine::visible_items(Scope* scope) const {
        std::vector<CompletionItem> items;
        std::unordered_set<std::string> seen;

        int distance = 0;
        for (Scope* current = scope; current != nullptr; current = current->parent()) {
            for (const std::string& name : current->declaration_order()) {
                if (!seen.insert(name).second) {
                    continue;
                }
                const SymbolPtr symbol = current->lookup_local(name);
                if (!symbol) {
                    continue;
                }
                CompletionItem item;
                item.name = symbol->name;
                item.kind = symbol->kind;
                item.type = symbol->type;
                item.scope_distance = distance;
                if (symbol->type && symbol->type->kind == TypeKind::Function) {
                    item.detail = signature_to_string(*symbol->type);
                } else if (symbol->type) {
                    item.detail = type_to_string(*symbol->type);
                }
                items.push_back(std::move(item));
            }
            ++distance;
        }
        return items;
    }

    std::vector<CompletionItem> CompletionEngine::type_items(const CompletionContext& context) const {
        std::vector<std::string> names = {"integer", "boolean", "char", "string", "array"};
        if (context.modifier == "function") {
            names.push_back("void");
        }

        std::vector<CompletionItem> items;
        for (const std::string& name : names) {
            const int base = match_score(name, context.prefix);
            if (base == 0) {
                continue;
            }
            CompletionItem item;
            item.name = name;
            item.kind = SymbolKind::Variable;
            item.detail = "type";
            item.score = base;
            items.push_back(std::move(item));
        }

        std::stable_sort(items.begin(), items.end(),
                         [](const CompletionItem& left, const CompletionItem& right) {
                             if (left.score != right.score) {
                                 return left.score > right.score;
                             }
                             return left.name < right.name;
                         });
        return items;
    }

    void CompletionEngine::score_and_filter(std::vector<CompletionItem>& items,
                                            const std::string& prefix,
                                            const TypePtr& expected) const {
        std::vector<CompletionItem> kept;
        kept.reserve(items.size());

        for (CompletionItem& item : items) {
            const int base = match_score(item.name, prefix);
            if (base == 0) {
                continue;
            }
            if (expected && !is_compatible(item.type, expected)) {
                continue;
            }

            int bonus = 10 - (item.scope_distance > 10 ? 10 : item.scope_distance);
            if (item.kind == SymbolKind::Variable || item.kind == SymbolKind::Parameter) {
                bonus += 2;
            }
            if (expected) {
                bonus += 20;
            }
            item.score = base + bonus;
            kept.push_back(std::move(item));
        }

        std::stable_sort(kept.begin(), kept.end(),
                         [](const CompletionItem& left, const CompletionItem& right) {
                             if (left.score != right.score) {
                                 return left.score > right.score;
                             }
                             return left.name < right.name;
                         });
        items = std::move(kept);
    }

    CompletionContext CompletionEngine::context_at(SourceLocation position) {
        CompletionContext context;
        context.position = position;
        context.prefix = typed_prefix(position);
        context.scope = scope_at_position(position);

        std::string text = text_before(position);
        if (!context.prefix.empty() && text.size() >= context.prefix.size()) {
            text.erase(text.size() - context.prefix.size());
        }
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
            text.pop_back();
        }

        if (!text.empty() && text.back() == ':') {
            context.kind = CompletionContextKind::Type;
            text.pop_back();
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
                text.pop_back();
            }
            if (!ends_with_word(text, "function").empty()) {
                context.modifier = "function";
            }
            return context;
        }

        if (!ends_with_word(text, "function").empty()) {
            context.kind = CompletionContextKind::Type;
            context.modifier = "function";
            return context;
        }

        if (!ends_with_word(text, "array").empty()) {
            context.kind = CompletionContextKind::Type;
            context.modifier = "array";
            return context;
        }

        std::vector<std::pair<std::string, std::size_t>> calls;
        std::string word;
        bool in_string = false;
        bool in_character = false;

        for (std::size_t index = 0; index < text.size(); ++index) {
            const char character = text[index];
            if (character == '\\' && (in_string || in_character)) {
                ++index;
                continue;
            }
            if (character == '"' && !in_character) {
                in_string = !in_string;
                word.clear();
                continue;
            }
            if (character == '\'' && !in_string) {
                in_character = !in_character;
                word.clear();
                continue;
            }
            if (in_string || in_character) {
                continue;
            }

            if (is_identifier_char(character)) {
                word.push_back(character);
                continue;
            }

            if (character == '(') {
                calls.emplace_back(word, 1);
            } else if (character == ')') {
                if (!calls.empty()) {
                    calls.pop_back();
                }
            } else if (character == ',' && !calls.empty()) {
                ++calls.back().second;
            }
            word.clear();
        }

        if (!calls.empty()) {
            context.kind = CompletionContextKind::Argument;
            context.callee = calls.back().first;
            context.argument_index = calls.back().second;

            if (context.scope != nullptr && !context.callee.empty()) {
                const SymbolPtr callee = context.scope->find_upward(context.callee);
                if (callee && callee->type && callee->type->kind == TypeKind::Function &&
                    context.argument_index >= 1 &&
                    context.argument_index <= callee->type->parameters.size()) {
                    context.expected_type =
                        callee->type->parameters[context.argument_index - 1].type;
                }
            }
            return context;
        }

        context.kind = CompletionContextKind::Expression;
        return context;
    }

    std::vector<CompletionItem> CompletionEngine::complete(SourceLocation position) {
        const CompletionContext context = context_at(position);

        if (context.kind == CompletionContextKind::Type) {
            return type_items(context);
        }

        std::vector<CompletionItem> items = visible_items(context.scope);
        score_and_filter(items, context.prefix,
                         context.kind == CompletionContextKind::Argument ? context.expected_type
                                                                        : nullptr);
        return items;
    }

}