#pragma once

#include "bminor/diagnostic.hpp"
#include "bminor/type.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace bminor {

    enum class SymbolKind {
        Variable,
        Function,
        Parameter
    };

    enum class ScopeKind {
        Global,
        Function,
        Block
    };

    const char* symbol_kind_name(SymbolKind kind);
    const char* scope_kind_name(ScopeKind kind);

    class Scope;
    struct Symbol;

    using SymbolPtr = std::shared_ptr<Symbol>;
    using ScopePtr = std::shared_ptr<Scope>;

    struct Symbol {
        std::string name;
        SymbolKind kind = SymbolKind::Variable;
        TypePtr type;
        Scope* scope = nullptr;
        SourceLocation definition_loc;
        std::vector<SourceLocation> references;
        bool is_initialized = false;
        bool is_used = false;
        bool has_body = false;
        std::size_t ordinal = 0;
        Scope* inner_scope = nullptr;
    };

    class Scope {
    public:
        Scope(ScopeKind kind, Scope* parent, SourceLocation location, std::string label);

        ScopeKind kind() const;
        Scope* parent() const;
        const SourceLocation& location() const;
        const std::string& label() const;
        std::size_t depth() const;
        const std::unordered_map<std::string, SymbolPtr>& symbols() const;
        const std::vector<std::string>& declaration_order() const;
        const std::vector<ScopePtr>& children() const;

        SymbolPtr lookup_local(const std::string& name) const;
        SymbolPtr find_upward(const std::string& name) const;

        ScopePtr add_child(ScopeKind child_kind, SourceLocation child_location, std::string child_label);
        SymbolPtr insert(SymbolPtr symbol);

    private:
        ScopeKind kind_;
        Scope* parent_;
        SourceLocation location_;
        std::string label_;
        std::unordered_map<std::string, SymbolPtr> symbols_;
        std::vector<std::string> declaration_order_;
        std::vector<ScopePtr> children_;
    };

    class ScopeManager {
    public:
        explicit ScopeManager(DiagnosticEngine& diagnostics);

        void enter_scope(ScopeKind kind, SourceLocation location, std::string label = {});
        void enter_existing_scope(Scope* scope);
        void leave_scope();

        Scope* current() const;
        Scope* global_scope() const;
        std::size_t level() const;

        SymbolPtr bind(std::string name,
                       SymbolKind kind,
                       TypePtr type,
                       SourceLocation location,
                       bool has_body = false);

        SymbolPtr lookup(const std::string& name) const;
        SymbolPtr lookup_current(const std::string& name) const;

        void add_reference(const SymbolPtr& symbol, SourceLocation location);

        const std::vector<SymbolPtr>& all_symbols() const;

    private:
        DiagnosticEngine& diagnostics_;
        ScopePtr global_;
        Scope* current_;
        std::vector<SymbolPtr> symbols_;
    };

}