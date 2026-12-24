#include "bminor/type.hpp"

#include <utility>

namespace bminor {

    namespace {

        bool parse_size(const std::string& text, std::size_t& value) {
            if (text.empty()) {
                return false;
            }
            std::size_t result = 0;
            for (const char character : text) {
                if (character < '0' || character > '9') {
                    return false;
                }
                result = result * 10 + static_cast<std::size_t>(character - '0');
            }
            value = result;
            return true;
        }

        TypeKind kind_from_name(const std::string& name) {
            if (name == "void") {
                return TypeKind::Void;
            }
            if (name == "boolean") {
                return TypeKind::Boolean;
            }
            if (name == "char") {
                return TypeKind::Character;
            }
            if (name == "integer") {
                return TypeKind::Integer;
            }
            if (name == "string") {
                return TypeKind::String;
            }
            return TypeKind::Unknown;
        }

        bool parameters_equal(const Type& left, const Type& right) {
            if (left.parameters.size() != right.parameters.size()) {
                return false;
            }
            for (std::size_t index = 0; index < left.parameters.size(); ++index) {
                const TypePtr& left_parameter = left.parameters[index].type;
                const TypePtr& right_parameter = right.parameters[index].type;
                if (!left_parameter || !right_parameter) {
                    if (left_parameter != right_parameter) {
                        return false;
                    }
                    continue;
                }
                if (!types_equal(*left_parameter, *right_parameter)) {
                    return false;
                }
            }
            return true;
        }

    }

    TypePtr make_atomic_type(TypeKind kind) {
        auto type = std::make_shared<Type>();
        type->kind = kind;
        return type;
    }

    TypePtr make_array_type(TypePtr element, std::size_t size, bool has_size) {
        auto type = std::make_shared<Type>();
        type->kind = TypeKind::Array;
        type->element = std::move(element);
        type->array_size = size;
        type->has_array_size = has_size;
        return type;
    }

    TypePtr make_function_type(TypePtr return_type, std::vector<TypeParameter> parameters) {
        auto type = std::make_shared<Type>();
        type->kind = TypeKind::Function;
        type->return_type = std::move(return_type);
        type->parameters = std::move(parameters);
        return type;
    }

    TypePtr make_unknown_type() {
        return make_atomic_type(TypeKind::Unknown);
    }

    const char* type_kind_name(TypeKind kind) {
        switch (kind) {
            case TypeKind::Void: return "void";
            case TypeKind::Boolean: return "boolean";
            case TypeKind::Character: return "char";
            case TypeKind::Integer: return "integer";
            case TypeKind::String: return "string";
            case TypeKind::Array: return "array";
            case TypeKind::Function: return "function";
            case TypeKind::Unknown: return "unknown";
        }
        return "unknown";
    }

    std::string type_to_string(const Type& type) {
        switch (type.kind) {
            case TypeKind::Array: {
                std::string text = "array[";
                if (type.has_array_size) {
                    text += std::to_string(type.array_size);
                }
                text += "] ";
                text += type.element ? type_to_string(*type.element) : "unknown";
                return text;
            }
            case TypeKind::Function: {
                std::string text = "function ";
                text += type.return_type ? type_to_string(*type.return_type) : "unknown";
                text += " (";
                for (std::size_t index = 0; index < type.parameters.size(); ++index) {
                    if (index > 0) {
                        text += ", ";
                    }
                    const TypePtr& parameter = type.parameters[index].type;
                    text += parameter ? type_to_string(*parameter) : "unknown";
                }
                text += ")";
                return text;
            }
            default:
                return type_kind_name(type.kind);
        }
    }

    std::string signature_to_string(const Type& type) {
        if (type.kind != TypeKind::Function) {
            return type_to_string(type);
        }
        std::string text = "function ";
        text += type.return_type ? type_to_string(*type.return_type) : "unknown";
        text += " (";
        for (std::size_t index = 0; index < type.parameters.size(); ++index) {
            if (index > 0) {
                text += ", ";
            }
            const TypeParameter& parameter = type.parameters[index];
            if (!parameter.name.empty()) {
                text += parameter.name;
                text += ": ";
            }
            text += parameter.type ? type_to_string(*parameter.type) : "unknown";
        }
        text += ")";
        return text;
    }

    bool types_equal(const Type& left, const Type& right) {
        if (left.kind == TypeKind::Unknown || right.kind == TypeKind::Unknown) {
            return false;
        }
        if (left.kind != right.kind) {
            return false;
        }
        switch (left.kind) {
            case TypeKind::Array: {
                if (left.has_array_size != right.has_array_size) {
                    return false;
                }
                if (left.has_array_size && left.array_size != right.array_size) {
                    return false;
                }
                if (!left.element || !right.element) {
                    return left.element == right.element;
                }
                return types_equal(*left.element, *right.element);
            }
            case TypeKind::Function: {
                const bool both_void_return = !left.return_type && !right.return_type;
                if (!both_void_return) {
                    if (!left.return_type || !right.return_type) {
                        return false;
                    }
                    if (!types_equal(*left.return_type, *right.return_type)) {
                        return false;
                    }
                }
                return parameters_equal(left, right);
            }
            default:
                return true;
        }
    }

    bool is_unknown(const Type& type) {
        return type.kind == TypeKind::Unknown;
    }

    TypePtr type_from_ast(const AstNode& node) {
        switch (node.kind) {
            case AstKind::AtomicType:
                return make_atomic_type(kind_from_name(node.value));
            case AstKind::ArrayType: {
                if (node.children.empty() || !node.children.front()) {
                    return make_unknown_type();
                }
                TypePtr element = type_from_ast(*node.children.front());
                std::size_t size = 0;
                const bool has_size = parse_size(node.value, size);
                return make_array_type(std::move(element), size, has_size);
            }
            default:
                return make_unknown_type();
        }
    }

}
