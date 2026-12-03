#include "ast.h"
#include <cstdio>

namespace {
inline std::string pad(int indent) {
    return std::string(static_cast<size_t>(indent), ' ');
}

void dump_escaped_string(std::ostream& out, const std::string& str) {
    out << "\"";
    for (unsigned char c : str) {
        switch (c) {
            case '\\': out << "\\\\"; break;
            case '\"': out << "\\\""; break;
            case '\n': out << "\\n";  break;
            case '\t': out << "\\t";  break;
            case '\b': out << "\\b";  break;
            case '\f': out << "\\f";  break;
            default:
                if (c < 32 || c >= 127) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\%03o", c);
                    out << buf;
                } else {
                    out << static_cast<char>(c);
                }
                break;
        }
    }
    out << "\"";
}
} // namespace

void ExprNode::dump_type(std::ostream& out, int indent) const {
    out << pad(indent) << ": "
        << (inferred_type ? *inferred_type : "_no_type") << "\n";
}

void AssignExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_assign\n";
    out << pad(indent + 2) << *name << "\n";
    expr->dump(out, indent + 2);
    dump_type(out, indent);
}

void StaticDispatchExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_static_dispatch\n";
    expr->dump(out, indent + 2);
    out << pad(indent + 2) << *type_name << "\n";
    out << pad(indent + 2) << *name << "\n";
    out << pad(indent + 2) << "(\n";
    for (const auto& arg : actuals) {
        arg->dump(out, indent + 2);
    }
    out << pad(indent + 2) << ")\n";
    dump_type(out, indent);
}

void DispatchExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_dispatch\n";
    expr->dump(out, indent + 2);
    out << pad(indent + 2) << *name << "\n";
    out << pad(indent + 2) << "(\n";
    for (const auto& arg : actuals) {
        arg->dump(out, indent + 2);
    }
    out << pad(indent + 2) << ")\n";
    dump_type(out, indent);
}

void CondExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_cond\n";
    pred->dump(out, indent + 2);
    then_exp->dump(out, indent + 2);
    else_exp->dump(out, indent + 2);
    dump_type(out, indent);
}

void LoopExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_loop\n";
    pred->dump(out, indent + 2);
    body->dump(out, indent + 2);
    dump_type(out, indent);
}

void CaseBranch::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_branch\n";
    out << pad(indent + 2) << *name << "\n";
    out << pad(indent + 2) << *type_decl << "\n";
    body->dump(out, indent + 2);
}

void TypeCaseExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_typcase\n";
    expr->dump(out, indent + 2);
    for (const auto& br : branches) {
        br.dump(out, indent + 2);
    }
    dump_type(out, indent);
}

void BlockExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_block\n";
    for (const auto& e : body) {
        e->dump(out, indent + 2);
    }
    dump_type(out, indent);
}

void LetExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_let\n";
    out << pad(indent + 2) << *identifier << "\n";
    out << pad(indent + 2) << *type_decl << "\n";
    init->dump(out, indent + 2);
    body->dump(out, indent + 2);
    dump_type(out, indent);
}

void BinaryExpr::dump(std::ostream& out, int indent) const {
    const char* tag = "_plus";
    switch (op) {
        case BinaryOp::PLUS:   tag = "_plus";   break;
        case BinaryOp::SUB:    tag = "_sub";    break;
        case BinaryOp::MUL:    tag = "_mul";    break;
        case BinaryOp::DIVIDE: tag = "_divide"; break;
        case BinaryOp::LT:     tag = "_lt";     break;
        case BinaryOp::EQ:     tag = "_eq";     break;
        case BinaryOp::LEQ:    tag = "_leq";    break;
    }
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << tag << "\n";
    e1->dump(out, indent + 2);
    e2->dump(out, indent + 2);
    dump_type(out, indent);
}

void UnaryExpr::dump(std::ostream& out, int indent) const {
    const char* tag = "_neg";
    switch (op) {
        case UnaryOp::NEG:    tag = "_neg";    break;
        case UnaryOp::COMP:   tag = "_comp";   break;
        case UnaryOp::ISVOID: tag = "_isvoid"; break;
    }
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << tag << "\n";
    e1->dump(out, indent + 2);
    dump_type(out, indent);
}

void IntConstExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_int\n";
    out << pad(indent + 2) << *token << "\n";
    dump_type(out, indent);
}

void StringConstExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_string\n";
    out << pad(indent + 2);
    dump_escaped_string(out, *token);
    out << "\n";
    dump_type(out, indent);
}

void BoolConstExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_bool\n";
    out << pad(indent + 2) << (value ? "1" : "0") << "\n";
    dump_type(out, indent);
}

void NewExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_new\n";
    out << pad(indent + 2) << *type_name << "\n";
    dump_type(out, indent);
}

void NoExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_no_expr\n";
    dump_type(out, indent);
}

void ObjectExpr::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_object\n";
    out << pad(indent + 2) << *name << "\n";
    dump_type(out, indent);
}

void Formal::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_formal\n";
    out << pad(indent + 2) << *name << "\n";
    out << pad(indent + 2) << *type_decl << "\n";
}

void MethodNode::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_method\n";
    out << pad(indent + 2) << *name << "\n";
    for (const auto& f : formals) {
        f.dump(out, indent + 2);
    }
    out << pad(indent + 2) << *return_type << "\n";
    expr->dump(out, indent + 2);
}

void AttrNode::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_attr\n";
    out << pad(indent + 2) << *name << "\n";
    out << pad(indent + 2) << *type_decl << "\n";
    init->dump(out, indent + 2);
}

void ClassNode::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_class\n";
    out << pad(indent + 2) << *name << "\n";
    out << pad(indent + 2) << *parent << "\n";
    out << pad(indent + 2);
    dump_escaped_string(out, *filename);
    out << "\n";
    out << pad(indent + 2) << "(\n";
    for (const auto& feat : features) {
        feat->dump(out, indent + 2);
    }
    out << pad(indent + 2) << ")\n";
}

void ProgramNode::dump(std::ostream& out, int indent) const {
    out << pad(indent) << "#" << line << "\n";
    out << pad(indent) << "_program\n";
    for (const auto& cls : classes) {
        cls->dump(out, indent + 2);
    }
}