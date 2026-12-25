#include "bminor/symbol.hpp"

#include <utility>

namespace bminor {

    const char* symbol_kind_name(SymbolKind kind) {
        switch (kind) {
            case SymbolKind::Variable: return "variable";
            case SymbolKind::Function: return "function";
            case SymbolKind::Parameter: return "parameter";
        }
        return "variable";
    }

    const char* scope_kind_name(ScopeKind kind) {
        switch (kind) {
            case ScopeKind::Global: return "global";
            case ScopeKind::Function: return "function";
            case ScopeKind::Block: return "block";
        }
        return "block";
    }

    Scope::Scope(ScopeKind kind, Scope* parent, SourceLocation location, std::string label)
        : kind_(kind),
          parent_(parent),
          location_(std::move(location)),
          label_(std::move(label)) {}

    ScopeKind Scope::kind() const {
        return kind_;
    }

    Scope* Scope::parent() const {
        return parent_;
    }

    const SourceLocation& Scope::location() const {
        return location_;
    }

    const std::string& Scope::label() const {
        return label_;
    }

    std::size_t Scope::depth() const {
        std::size_t result = 0;
        const Scope* walker = parent_;
        while (walker != nullptr) {
            ++result;
            walker = walker->parent_;
        }
        return result;
    }

    const std::unordered_map<std::string, SymbolPtr>& Scope::symbols() const {
        return symbols_;
    }

    const std::vector<std::string>& Scope::declaration_order() const {
        return declaration_order_;
    }

    const std::vector<ScopePtr>& Scope::children() const {
        return children_;
    }

    SymbolPtr Scope::lookup_local(const std::string& name) const {
        const auto found = symbols_.find(name);
        return found == symbols_.end() ? nullptr : found->second;
    }

    SymbolPtr Scope::find_upward(const std::string& name) const {
        const Scope* walker = this;
        while (walker != nullptr) {
            const SymbolPtr found = walker->lookup_local(name);
            if (found) {
                return found;
            }
            walker = walker->parent_;
        }
        return nullptr;
    }

    ScopePtr Scope::add_child(ScopeKind child_kind, SourceLocation child_location, std::string child_label) {
        ScopePtr child = std::make_shared<Scope>(child_kind, this, std::move(child_location),
                                                 std::move(child_label));
        children_.push_back(child);
        return child;
    }

    SymbolPtr Scope::insert(SymbolPtr symbol) {
        if (!symbol) {
            return nullptr;
        }
        const SymbolPtr existing = lookup_local(symbol->name);
        if (existing) {
            return existing;
        }
        symbol->scope = this;
        symbol->ordinal = declaration_order_.size();
        declaration_order_.push_back(symbol->name);
        symbols_.emplace(symbol->name, symbol);
        return symbol;
    }

    ScopeManager::ScopeManager(DiagnosticEngine& diagnostics)
        : diagnostics_(diagnostics) {
        global_ = std::make_shared<Scope>(ScopeKind::Global, nullptr, SourceLocation{}, std::string{});
        current_ = global_.get();
    }

    void ScopeManager::enter_scope(ScopeKind kind, SourceLocation location, std::string label) {
        ScopePtr child = current_->add_child(kind, std::move(location), std::move(label));
        current_ = child.get();
    }

    void ScopeManager::enter_existing_scope(Scope* scope) {
        if (scope == nullptr) {
            return;
        }
        current_ = scope;
    }

    void ScopeManager::leave_scope() {
        if (current_ != nullptr && current_->parent() != nullptr) {
            current_ = current_->parent();
        }
    }

    Scope* ScopeManager::current() const {
        return current_;
    }

    Scope* ScopeManager::global_scope() const {
        return global_.get();
    }

    std::size_t ScopeManager::level() const {
        return current_ == nullptr ? 0 : current_->depth();
    }

    SymbolPtr ScopeManager::bind(std::string name,
                                 SymbolKind kind,
                                 TypePtr type,
                                 SourceLocation location,
                                 bool has_body) {
        const SymbolPtr existing = lookup_current(name);
        if (existing) {
            diagnostics_.report(DiagnosticCode::DuplicateDeclaration, location,
                                name.empty() ? 1 : name.size(),
                                "redeclaration of '" + name + "' in the same scope");
            return existing;
        }

        const SymbolPtr outer = lookup(name);
        if (outer) {
            diagnostics_.report(DiagnosticCode::ShadowedDeclaration, location,
                                name.empty() ? 1 : name.size(),
                                "'" + name + "' shadows a declaration in an enclosing scope");
        }

        auto symbol = std::make_shared<Symbol>();
        symbol->name = std::move(name);
        symbol->kind = kind;
        symbol->type = std::move(type);
        symbol->definition_loc = std::move(location);
        symbol->has_body = has_body;

        SymbolPtr inserted = current_->insert(symbol);
        symbols_.push_back(inserted);
        return inserted;
    }

    SymbolPtr ScopeManager::lookup(const std::string& name) const {
        return current_ == nullptr ? nullptr : current_->find_upward(name);
    }

    SymbolPtr ScopeManager::lookup_current(const std::string& name) const {
        return current_ == nullptr ? nullptr : current_->lookup_local(name);
    }

    void ScopeManager::add_reference(const SymbolPtr& symbol, SourceLocation location) {
        if (!symbol) {
            return;
        }
        symbol->references.push_back(std::move(location));
    }

    const std::vector<SymbolPtr>& ScopeManager::all_symbols() const {
        return symbols_;
    }

}