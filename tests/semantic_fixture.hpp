#pragma once

#include "bminor/diagnostic.hpp"
#include "bminor/lexer.hpp"
#include "bminor/parser.hpp"
#include "bminor/semantic.hpp"
#include "bminor/symbol.hpp"
#include "bminor/type.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace fixture {

    inline void require(bool condition, const std::string& message) {
        if (!condition) {
            std::cerr << "Test failed: " << message << '\n';
            std::exit(1);
        }
    }

    struct Analysis {
        bminor::DiagnosticEngine diagnostics;
        bminor::ScopeManager scopes;
        bminor::SemanticAnalyzer analyzer;
        bminor::AstNodePtr program;

        explicit Analysis(const std::string& source)
            : scopes(diagnostics), analyzer(diagnostics, scopes) {
            bminor::Lexer lexer(source, "semantic.bm");
            bminor::Parser parser(lexer.scan_all(), diagnostics);
            program = parser.parse_program();
            if (program) {
                analyzer.analyze(*program);
            }
            diagnostics.finalize();
        }

        bminor::SymbolPtr global(const std::string& name) {
            return scopes.global_scope()->lookup_local(name);
        }

        bminor::Scope* function_scope(const std::string& name) {
            const bminor::SymbolPtr symbol = global(name);
            return symbol ? symbol->inner_scope : nullptr;
        }
    };

    inline std::string codes(const bminor::DiagnosticEngine& diagnostics) {
        std::string result;
        for (const bminor::Diagnostic& diagnostic : diagnostics.diagnostics()) {
            if (!result.empty()) {
                result += ",";
            }
            result += bminor::diagnostic_code_id(diagnostic.code);
        }
        return result;
    }

    inline const bminor::Diagnostic* find_diagnostic(const bminor::DiagnosticEngine& diagnostics,
                                                     bminor::DiagnosticCode code) {
        for (const bminor::Diagnostic& diagnostic : diagnostics.diagnostics()) {
            if (diagnostic.code == code) {
                return &diagnostic;
            }
        }
        return nullptr;
    }

    inline std::string problems(const bminor::DiagnosticEngine& diagnostics) {
        std::string result;
        for (const bminor::Diagnostic& diagnostic : diagnostics.diagnostics()) {
            if (diagnostic.severity == bminor::Severity::Info) {
                continue;
            }
            if (!result.empty()) {
                result += ",";
            }
            result += bminor::diagnostic_code_id(diagnostic.code);
        }
        return result;
    }

    inline void collect_nodes(const bminor::AstNode& node, bminor::AstKind kind,
                              const std::string& value,
                              std::vector<const bminor::AstNode*>& out) {
        if (node.kind == kind && (value.empty() || node.value == value)) {
            out.push_back(&node);
        }
        for (const bminor::AstNodePtr& child : node.children) {
            if (child) {
                collect_nodes(*child, kind, value, out);
            }
        }
    }

    inline std::vector<const bminor::AstNode*> find_all(const Analysis& analysis,
                                                        bminor::AstKind kind,
                                                        const std::string& value = {}) {
        std::vector<const bminor::AstNode*> found;
        if (analysis.program) {
            collect_nodes(*analysis.program, kind, value, found);
        }
        return found;
    }

    inline const bminor::AstNode* find_name(const Analysis& analysis, const std::string& name,
                                            std::size_t index = 0) {
        const std::vector<const bminor::AstNode*> found =
            find_all(analysis, bminor::AstKind::NameExpression, name);
        return index < found.size() ? found[index] : nullptr;
    }

    inline const bminor::AstNode* find_kind(const Analysis& analysis, bminor::AstKind kind,
                                            std::size_t index = 0) {
        const std::vector<const bminor::AstNode*> found = find_all(analysis, kind);
        return index < found.size() ? found[index] : nullptr;
    }

}