#include "bminor/type.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "Test failed: " << message << '\n';
        std::exit(1);
    }
}

bminor::TypePtr atomic(bminor::TypeKind kind) {
    return bminor::make_atomic_type(kind);
}

bminor::TypePtr array_of(bminor::TypePtr element, std::size_t size) {
    return bminor::make_array_type(std::move(element), size, true);
}

bminor::TypePtr unsized_array_of(bminor::TypePtr element) {
    return bminor::make_array_type(std::move(element), 0, false);
}

bminor::TypePtr function_of(bminor::TypePtr return_type, std::vector<bminor::TypePtr> parameters) {
    std::vector<bminor::TypeParameter> list;
    for (std::size_t index = 0; index < parameters.size(); ++index) {
        bminor::TypeParameter parameter;
        parameter.name = "p" + std::to_string(index);
        parameter.type = std::move(parameters[index]);
        list.push_back(std::move(parameter));
    }
    return bminor::make_function_type(std::move(return_type), std::move(list));
}

void test_atomic_names() {
    require(bminor::type_to_string(*atomic(bminor::TypeKind::Integer)) == "integer",
            "integer renders as integer");
    require(bminor::type_to_string(*atomic(bminor::TypeKind::Boolean)) == "boolean",
            "boolean renders as boolean");
    require(bminor::type_to_string(*atomic(bminor::TypeKind::Character)) == "char",
            "character renders as char");
    require(bminor::type_to_string(*atomic(bminor::TypeKind::String)) == "string",
            "string renders as string");
    require(bminor::type_to_string(*atomic(bminor::TypeKind::Void)) == "void",
            "void renders as void");
    require(bminor::type_to_string(*bminor::make_unknown_type()) == "unknown",
            "unknown renders as unknown");
}

void test_array_rendering() {
    require(bminor::type_to_string(*array_of(atomic(bminor::TypeKind::Integer), 3)) ==
                "array[3] integer",
            "sized array rendering");
    require(bminor::type_to_string(*unsized_array_of(atomic(bminor::TypeKind::Character))) ==
                "array[] char",
            "unsized array rendering");

    bminor::TypePtr nested = array_of(array_of(atomic(bminor::TypeKind::Integer), 2), 3);
    require(bminor::type_to_string(*nested) == "array[3] array[2] integer",
            "nested array rendering");
}

void test_function_rendering() {
    require(bminor::type_to_string(*function_of(atomic(bminor::TypeKind::Integer), {})) ==
                "function integer ()",
            "zero parameter function rendering");

    std::vector<bminor::TypePtr> parameters;
    parameters.push_back(atomic(bminor::TypeKind::Integer));
    parameters.push_back(atomic(bminor::TypeKind::Boolean));
    require(bminor::type_to_string(*function_of(atomic(bminor::TypeKind::Void),
                                                std::move(parameters))) ==
                "function void (integer, boolean)",
            "multi parameter function rendering");

    std::vector<bminor::TypePtr> named;
    named.push_back(atomic(bminor::TypeKind::Integer));
    const bminor::TypePtr function = function_of(atomic(bminor::TypeKind::Integer),
                                                 std::move(named));
    require(bminor::signature_to_string(*function) == "function integer (p0: integer)",
            "signature rendering keeps parameter names");
}

void test_structural_equality() {
    require(bminor::types_equal(*array_of(atomic(bminor::TypeKind::Integer), 3),
                               *array_of(atomic(bminor::TypeKind::Integer), 3)),
            "identical arrays are equal");
    require(!bminor::types_equal(*array_of(atomic(bminor::TypeKind::Integer), 3),
                                 *array_of(atomic(bminor::TypeKind::Integer), 4)),
            "array size is part of the type");
    require(!bminor::types_equal(*array_of(atomic(bminor::TypeKind::Integer), 3),
                                 *unsized_array_of(atomic(bminor::TypeKind::Integer))),
            "sized and unsized arrays are not equal");
    require(!bminor::types_equal(*array_of(array_of(atomic(bminor::TypeKind::Integer), 3), 2),
                                 *array_of(atomic(bminor::TypeKind::Integer), 6)),
            "nested array is not a flat array");
    require(!bminor::types_equal(*atomic(bminor::TypeKind::Integer),
                                 *atomic(bminor::TypeKind::Character)),
            "integer and char differ");
    require(!bminor::types_equal(*atomic(bminor::TypeKind::Integer),
                                 *atomic(bminor::TypeKind::String)),
            "integer and string differ");
}

void test_parameter_names_are_not_part_of_the_type() {
    std::vector<bminor::TypePtr> first;
    first.push_back(atomic(bminor::TypeKind::Integer));
    bminor::TypePtr left = function_of(atomic(bminor::TypeKind::Integer), std::move(first));

    std::vector<bminor::TypeParameter> list;
    bminor::TypeParameter parameter;
    parameter.name = "other_name";
    parameter.type = atomic(bminor::TypeKind::Integer);
    list.push_back(parameter);
    bminor::TypePtr right = bminor::make_function_type(atomic(bminor::TypeKind::Integer),
                                                       std::move(list));

    require(bminor::types_equal(*left, *right),
            "parameter names do not change the function type");
}

void test_function_equality() {
    std::vector<bminor::TypePtr> one;
    one.push_back(atomic(bminor::TypeKind::Integer));
    std::vector<bminor::TypePtr> two;
    two.push_back(atomic(bminor::TypeKind::Integer));
    two.push_back(atomic(bminor::TypeKind::Integer));

    require(!bminor::types_equal(*function_of(atomic(bminor::TypeKind::Integer), std::move(one)),
                                 *function_of(atomic(bminor::TypeKind::Integer), std::move(two))),
            "different parameter counts are not equal");

    require(bminor::types_equal(*function_of(atomic(bminor::TypeKind::Void), {}),
                               *function_of(atomic(bminor::TypeKind::Void), {})),
            "identical void functions are equal");
}

void test_unknown_never_matches() {
    const bminor::TypePtr unknown = bminor::make_unknown_type();
    require(!bminor::types_equal(*unknown, *atomic(bminor::TypeKind::Integer)),
            "unknown is not equal to integer");
    require(!bminor::types_equal(*unknown, *bminor::make_unknown_type()),
            "unknown is not equal to unknown");
    require(bminor::is_unknown(*unknown), "unknown type is detected");
    require(!bminor::is_unknown(*atomic(bminor::TypeKind::Integer)),
            "integer is not unknown");
}

void test_type_from_ast() {
    const bminor::SourceLocation location{"test.bm", 1, 1};

    bminor::AstNode atomic_node(bminor::AstKind::AtomicType, location, "integer");
    require(bminor::type_to_string(*bminor::type_from_ast(atomic_node)) == "integer",
            "atomic AST node converts to integer");

    bminor::AstNode void_node(bminor::AstKind::AtomicType, location, "void");
    require(bminor::type_to_string(*bminor::type_from_ast(void_node)) == "void",
            "void AST node converts to void");

    bminor::AstNode array_node(bminor::AstKind::ArrayType, location, "5");
    array_node.children.push_back(
        std::make_unique<bminor::AstNode>(bminor::AstKind::AtomicType, location, "char"));
    require(bminor::type_to_string(*bminor::type_from_ast(array_node)) == "array[5] char",
            "array AST node converts with its size");

    bminor::AstNode parameter_array(bminor::AstKind::ArrayType, location, "");
    parameter_array.children.push_back(
        std::make_unique<bminor::AstNode>(bminor::AstKind::AtomicType, location, "integer"));
    require(bminor::type_to_string(*bminor::type_from_ast(parameter_array)) == "array[] integer",
            "unsized parameter array converts without a size");
}

}

int main() {
    test_atomic_names();
    test_array_rendering();
    test_function_rendering();
    test_structural_equality();
    test_parameter_names_are_not_part_of_the_type();
    test_function_equality();
    test_unknown_never_matches();
    test_type_from_ast();

    std::cout << "Type tests passed.\n";
    return 0;
}
