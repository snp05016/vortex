#pragma once
#include "../ast/ast_walker.h"
#include "frontend/diagnostics/diagnostic_listener.h"
#include <cstdint>
#include <deque>
#include <llvm/ADT/SmallVector.h>
#include <utility>
#include <variant>

enum class TypeKind : std::uint8_t {
    PRIMITIVE,
    STRUCT,
    ARRAY,
    REFERENCE,
    ERROR
};

class ResolvedType;
class ScopeResolver; // NOLINT(cppcoreguidelines-virtual-class-destructor)

struct StructTypeData {
    const StructDecl *struct_declaration_;
};

struct ArrayTypeData {
    const ResolvedType *element;
    llvm::SmallVector<std::uint64_t, 2> dimensions;
};

// Data representation of a reference type.
struct ReferenceTypeData {
    // Indicates if the reference is mutable.
    bool Is_mutable;
    const ResolvedType *referenced;
};

struct ErrorTypeData {
    std::string message;
};

// Data representation of a type. Nested type pointers are non-owning.
class ResolvedType {
  public:
    explicit ResolvedType(ErrorTypeData error) : data_(error) {
    }

    explicit ResolvedType(PrimitiveTypeKind primTypeKind)
        : data_(primTypeKind) {
    }

    explicit ResolvedType(StructTypeData type) : data_(type) {
    }

    explicit ResolvedType(ArrayTypeData type) : data_(std::move(type)) {
    }

    explicit ResolvedType(ReferenceTypeData type) : data_(type) {
    }

    [[nodiscard]] TypeKind kind() const {
        if (std::holds_alternative<PrimitiveTypeKind>(data_)) {
            return TypeKind::PRIMITIVE;
        }
        if (std::holds_alternative<StructTypeData>(data_)) {
            return TypeKind::STRUCT;
        }
        if (std::holds_alternative<ArrayTypeData>(data_)) {
            return TypeKind::ARRAY;
        }
        if (std::holds_alternative<ReferenceTypeData>(data_)) {
            return TypeKind::REFERENCE;
        }
        return TypeKind::ERROR;
    }

    // check if two types are teh same
    [[nodiscard]] bool same_type(const ResolvedType &other) const {
        const TypeKind type_kind = kind();
        if (type_kind != other.kind()) {
            return false;
        }

        switch (type_kind) {
        case TypeKind::PRIMITIVE:
            return getPrimitiveTypeKind() == other.getPrimitiveTypeKind();
        case TypeKind::STRUCT:
            return std::get<StructTypeData>(data_).struct_declaration_ ==
                   std::get<StructTypeData>(other.data_).struct_declaration_;
        case TypeKind::ARRAY: {
            const auto &array = std::get<ArrayTypeData>(data_);
            const auto &other_array = std::get<ArrayTypeData>(other.data_);
            return array.dimensions == other_array.dimensions &&
                   array.element->same_type(*other_array.element);
        }
        case TypeKind::REFERENCE: {
            const auto &reference = std::get<ReferenceTypeData>(data_);
            const auto &other_reference =
                std::get<ReferenceTypeData>(other.data_);
            return reference.Is_mutable == other_reference.Is_mutable &&
                   reference.referenced->same_type(*other_reference.referenced);
        }
        case TypeKind::ERROR:
            break;
        }
        return false;
    }

    static bool is_integer(const ResolvedType &type) {
        if (type.kind() != TypeKind::PRIMITIVE) {
            return false;
        }
        const auto prim_type = type.getPrimitiveTypeKind();
        return prim_type == PrimitiveTypeKind::i32 ||
               prim_type == PrimitiveTypeKind::u32 ||
               prim_type == PrimitiveTypeKind::usize;
    }

    static bool is_float(const ResolvedType &type) {
        if (type.kind() != TypeKind::PRIMITIVE) {
            return false;
        }
        const auto prim_type = type.getPrimitiveTypeKind();
        return prim_type == PrimitiveTypeKind::f32 ||
               prim_type == PrimitiveTypeKind::f64;
    }

    static bool is_numeric(const ResolvedType &type) {
        return is_integer(type) || is_float(type);
    }

    static bool is_boolean(const ResolvedType &type) {
        if (type.kind() != TypeKind::PRIMITIVE) {
            return false;
        }
        const auto prim_type = type.getPrimitiveTypeKind();
        return prim_type == PrimitiveTypeKind::Bool;
    }

    static bool is_error(const ResolvedType &type) {
        return type.kind() == TypeKind::ERROR;
    }

    [[nodiscard]] PrimitiveTypeKind getPrimitiveTypeKind() const {
        return std::get<PrimitiveTypeKind>(data_);
    }

  private:
    std::variant<StructTypeData, PrimitiveTypeKind, ArrayTypeData,
                 ReferenceTypeData, ErrorTypeData>
        data_;
};

class TypeChecker : private AstWalker {
  public:
    virtual ~TypeChecker() = default;

    TypeChecker(DiagnosticListener *listener, const ScopeResolver &resolver)
        : listener_(listener), resolver_(resolver) {
    }

    void check(const Program &program);

    [[nodiscard]] bool had_errors() const {
        return error_count_ > 0;
    }

  private:
    void visit(const Decl &decl) override;
    void visit(const FunctionDecl &function) override;
    void visit(const ParamDecl &param) override;
    void visit(const StructFieldDecl &field) override;

    void visit(const Stmt &stmt) override;
    void visit(const VarDeclStmt &stmt) override;
    void visit(const AssignmentStatement &stmt) override;
    void visit(const RetStmt &stmt) override;
    void visit(const ExprStmt &stmt) override;
    void visit(const IfStmt &stmt) override;
    void visit(const WhileStmt &stmt) override;
    void visit(const ForStmt &stmt) override;
    void visit(const BreakStmt &stmt) override;
    void visit(const ContinueStmt &stmt) override;

    void visit(const Expr &expr) override;
    void visit(const Literal &expr) override;
    void visit(const Identifier &expr) override;
    void visit(const Grp &expr) override;
    void visit(const Unary &expr) override;
    void visit(const BinaryExpr &expr) override;
    void visit(const RangeExpr &expr) override;
    void visit(const CallCastExpr &expr) override;
    void visit(const CastExpr &expr) override;
    void visit(const IndexExpr &expr) override;
    void visit(const FieldAccessExpr &expr) override;
    void visit(const ArrayExpr &expr) override;
    void visit(const RepeatArrayExpr &expr) override;
    void visit(const StructConstructionExpr &expr) override;

    ResolvedType check_type(const Type &type);
    ResolvedType resolve_type(const Type &type);
    ResolvedType resolve_type(const PrimitiveType &type);
    ResolvedType resolve_type(const StructType &type);
    ResolvedType resolve_type(const ArrayType &array);
    ResolvedType resolve_type(const ReferenceType &reference);
    ResolvedType type_error(const Node &node, const char *message);
    DiagnosticListener *listener_;
    const ScopeResolver &resolver_;
    // Inserting at the end keeps pointers to existing nested types valid.
    std::deque<ResolvedType> nested_types_;
    std::uint32_t error_count_ = 0;
};
