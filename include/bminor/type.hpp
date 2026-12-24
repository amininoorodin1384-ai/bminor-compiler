#pragma once

#include "bminor/ast.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace bminor {

    enum class TypeKind {
        Void,
        Boolean,
        Character,
        Integer,
        String,
        Array,
        Function,
        Unknown
    };

    struct Type;
    using TypePtr = std::shared_ptr<const Type>;

    struct TypeParameter {
        std::string name;
        TypePtr type;
        SourceLocation location;
    };

    struct Type {
        TypeKind kind = TypeKind::Unknown;
        TypePtr element;
        std::size_t array_size = 0;
        bool has_array_size = false;
        TypePtr return_type;
        std::vector<TypeParameter> parameters;
    };

    TypePtr make_atomic_type(TypeKind kind);
    TypePtr make_array_type(TypePtr element, std::size_t size, bool has_size);
    TypePtr make_function_type(TypePtr return_type, std::vector<TypeParameter> parameters);
    TypePtr make_unknown_type();

    const char* type_kind_name(TypeKind kind);
    std::string type_to_string(const Type& type);
    std::string signature_to_string(const Type& type);

    bool types_equal(const Type& left, const Type& right);
    bool is_unknown(const Type& type);

    TypePtr type_from_ast(const AstNode& node);

}
