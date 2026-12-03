#pragma once

#include "token.h"
#include <cstdint>
#include <memory>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Clase base para todos los nodos del AST
class ASTNode {
public:
    explicit ASTNode(uint32_t line_num) : line(line_num) {}
    virtual ~ASTNode() = default;

    uint32_t line;
    virtual void dump(std::ostream& out, int indent) const = 0;
};

// ============================================================================
// EXPRESIONES (24 construcciones sintácticas de COOL)
// ============================================================================

class ExprNode : public ASTNode {
public:
    explicit ExprNode(uint32_t line_num)
        : ASTNode(line_num), inferred_type(nullptr) {}

    Symbol inferred_type; // nullptr se serializa como : _no_type

protected:
    void dump_type(std::ostream& out, int indent) const;
};

using ExprPtr = std::unique_ptr<ExprNode>;

class AssignExpr : public ExprNode {
public:
    Symbol name;
    ExprPtr expr;

    AssignExpr(uint32_t line_num, Symbol var_name, ExprPtr rhs)
        : ExprNode(line_num), name(var_name), expr(std::move(rhs)) {}

    void dump(std::ostream& out, int indent) const override;
};

class StaticDispatchExpr : public ExprNode {
public:
    ExprPtr expr;
    Symbol type_name;
    Symbol name;
    std::vector<ExprPtr> actuals;

    StaticDispatchExpr(uint32_t line_num,
                       ExprPtr receiver,
                       Symbol static_type,
                       Symbol method_name,
                       std::vector<ExprPtr> args)
        : ExprNode(line_num),
          expr(std::move(receiver)),
          type_name(static_type),
          name(method_name),
          actuals(std::move(args)) {}

    void dump(std::ostream& out, int indent) const override;
};

class DispatchExpr : public ExprNode {
public:
    ExprPtr expr;
    Symbol name;
    std::vector<ExprPtr> actuals;

    DispatchExpr(uint32_t line_num,
                 ExprPtr receiver,
                 Symbol method_name,
                 std::vector<ExprPtr> args)
        : ExprNode(line_num),
          expr(std::move(receiver)),
          name(method_name),
          actuals(std::move(args)) {}

    void dump(std::ostream& out, int indent) const override;
};

class CondExpr : public ExprNode {
public:
    ExprPtr pred;
    ExprPtr then_exp;
    ExprPtr else_exp;

    CondExpr(uint32_t line_num, ExprPtr p, ExprPtr t, ExprPtr e)
        : ExprNode(line_num),
          pred(std::move(p)),
          then_exp(std::move(t)),
          else_exp(std::move(e)) {}

    void dump(std::ostream& out, int indent) const override;
};

class LoopExpr : public ExprNode {
public:
    ExprPtr pred;
    ExprPtr body;

    LoopExpr(uint32_t line_num, ExprPtr p, ExprPtr b)
        : ExprNode(line_num), pred(std::move(p)), body(std::move(b)) {}

    void dump(std::ostream& out, int indent) const override;
};

struct CaseBranch {
    uint32_t line;
    Symbol name;
    Symbol type_decl;
    ExprPtr body;

    CaseBranch(uint32_t line_num, Symbol var_name, Symbol type_name, ExprPtr expr)
        : line(line_num),
          name(var_name),
          type_decl(type_name),
          body(std::move(expr)) {}

    void dump(std::ostream& out, int indent) const;
};

class TypeCaseExpr : public ExprNode {
public:
    ExprPtr expr;
    std::vector<CaseBranch> branches;

    TypeCaseExpr(uint32_t line_num, ExprPtr scrutinee, std::vector<CaseBranch> brs)
        : ExprNode(line_num),
          expr(std::move(scrutinee)),
          branches(std::move(brs)) {}

    void dump(std::ostream& out, int indent) const override;
};

class BlockExpr : public ExprNode {
public:
    std::vector<ExprPtr> body;

    BlockExpr(uint32_t line_num, std::vector<ExprPtr> exprs)
        : ExprNode(line_num), body(std::move(exprs)) {}

    void dump(std::ostream& out, int indent) const override;
};

class LetExpr : public ExprNode {
public:
    Symbol identifier;
    Symbol type_decl;
    ExprPtr init;
    ExprPtr body;

    LetExpr(uint32_t line_num, Symbol id, Symbol type_name, ExprPtr init_expr, ExprPtr body_expr)
        : ExprNode(line_num),
          identifier(id),
          type_decl(type_name),
          init(std::move(init_expr)),
          body(std::move(body_expr)) {}

    void dump(std::ostream& out, int indent) const override;
};

enum class BinaryOp {
    PLUS,
    SUB,
    MUL,
    DIVIDE,
    LT,
    EQ,
    LEQ
};

class BinaryExpr : public ExprNode {
public:
    BinaryOp op;
    ExprPtr e1;
    ExprPtr e2;

    BinaryExpr(uint32_t line_num, BinaryOp operation, ExprPtr lhs, ExprPtr rhs)
        : ExprNode(line_num), op(operation), e1(std::move(lhs)), e2(std::move(rhs)) {}

    void dump(std::ostream& out, int indent) const override;
};

enum class UnaryOp {
    NEG,    // ~
    COMP,   // not
    ISVOID  // isvoid
};

class UnaryExpr : public ExprNode {
public:
    UnaryOp op;
    ExprPtr e1;

    UnaryExpr(uint32_t line_num, UnaryOp operation, ExprPtr operand)
        : ExprNode(line_num), op(operation), e1(std::move(operand)) {}

    void dump(std::ostream& out, int indent) const override;
};

class IntConstExpr : public ExprNode {
public:
    Symbol token;

    IntConstExpr(uint32_t line_num, Symbol val)
        : ExprNode(line_num), token(val) {}

    void dump(std::ostream& out, int indent) const override;
};

class StringConstExpr : public ExprNode {
public:
    Symbol token;

    StringConstExpr(uint32_t line_num, Symbol val)
        : ExprNode(line_num), token(val) {}

    void dump(std::ostream& out, int indent) const override;
};

class BoolConstExpr : public ExprNode {
public:
    bool value;

    BoolConstExpr(uint32_t line_num, bool val)
        : ExprNode(line_num), value(val) {}

    void dump(std::ostream& out, int indent) const override;
};

class NewExpr : public ExprNode {
public:
    Symbol type_name;

    NewExpr(uint32_t line_num, Symbol type_sym)
        : ExprNode(line_num), type_name(type_sym) {}

    void dump(std::ostream& out, int indent) const override;
};

class NoExpr : public ExprNode {
public:
    explicit NoExpr(uint32_t line_num) : ExprNode(line_num) {}

    void dump(std::ostream& out, int indent) const override;
};

class ObjectExpr : public ExprNode {
public:
    Symbol name;

    ObjectExpr(uint32_t line_num, Symbol obj_name)
        : ExprNode(line_num), name(obj_name) {}

    void dump(std::ostream& out, int indent) const override;
};

// ============================================================================
// CARACTERÍSTICAS DE CLASE, CLASES Y PROGRAMA
// ============================================================================

struct Formal {
    uint32_t line;
    Symbol name;
    Symbol type_decl;

    Formal(uint32_t line_num, Symbol param_name, Symbol param_type)
        : line(line_num), name(param_name), type_decl(param_type) {}

    void dump(std::ostream& out, int indent) const;
};

class FeatureNode : public ASTNode {
public:
    explicit FeatureNode(uint32_t line_num) : ASTNode(line_num) {}
};

using FeaturePtr = std::unique_ptr<FeatureNode>;

class MethodNode : public FeatureNode {
public:
    Symbol name;
    std::vector<Formal> formals;
    Symbol return_type;
    ExprPtr expr;

    MethodNode(uint32_t line_num,
               Symbol method_name,
               std::vector<Formal> params,
               Symbol ret_type,
               ExprPtr body_expr)
        : FeatureNode(line_num),
          name(method_name),
          formals(std::move(params)),
          return_type(ret_type),
          expr(std::move(body_expr)) {}

    void dump(std::ostream& out, int indent) const override;
};

class AttrNode : public FeatureNode {
public:
    Symbol name;
    Symbol type_decl;
    ExprPtr init;

    AttrNode(uint32_t line_num, Symbol attr_name, Symbol attr_type, ExprPtr init_expr)
        : FeatureNode(line_num),
          name(attr_name),
          type_decl(attr_type),
          init(std::move(init_expr)) {}

    void dump(std::ostream& out, int indent) const override;
};

class ClassNode : public ASTNode {
public:
    Symbol name;
    Symbol parent;
    Symbol filename;
    std::vector<FeaturePtr> features;

    ClassNode(uint32_t line_num,
              Symbol class_name,
              Symbol parent_name,
              Symbol file_sym,
              std::vector<FeaturePtr> class_features)
        : ASTNode(line_num),
          name(class_name),
          parent(parent_name),
          filename(file_sym),
          features(std::move(class_features)) {}

    void dump(std::ostream& out, int indent) const override;
};

using ClassPtr = std::unique_ptr<ClassNode>;

class ProgramNode : public ASTNode {
public:
    std::vector<ClassPtr> classes;

    ProgramNode(uint32_t line_num, std::vector<ClassPtr> class_list)
        : ASTNode(line_num), classes(std::move(class_list)) {}

    void dump(std::ostream& out, int indent = 0) const override;
};