#include "parser.h"
#include <future>
#include <stdexcept>
#include <utility>

namespace {

class ParsePanic : public std::runtime_error {
public:
    ParsePanic() : std::runtime_error("Syntax synchronization") {}
};

// Parser recursivo descendente aislado para una única clase
class ClassParser {
public:
    ClassParser(const std::string& filename,
                const std::vector<Token>& tokens,
                size_t start_idx,
                size_t end_idx,
                StringPool& pool,
                ErrorReporter& reporter)
        : filename_(filename),
          tokens_(tokens),
          pos_(start_idx),
          end_(end_idx),
          pool_(pool),
          reporter_(reporter),
          object_sym_(pool.intern("Object")),
          self_sym_(pool.intern("self")),
          file_sym_(pool.intern(filename)) {}

    ClassPtr parse_class() {
        const Token& class_tok = expect(TokenType::CLASS, "Expected 'class'");
        uint32_t class_line = class_tok.line;

        const Token& name_tok = expect(TokenType::TYPEID, "Expected class name (TYPEID)");
        Symbol class_name = name_tok.lexeme;

        Symbol parent_name = object_sym_;
        if (match(TokenType::INHERITS)) {
            const Token& parent_tok = expect(TokenType::TYPEID, "Expected parent class name after 'inherits'");
            parent_name = parent_tok.lexeme;
        }

        expect(TokenType::LBRACE, "Expected '{' to open class body");

        std::vector<FeaturePtr> features;
        while (!is_at_end() && !check(TokenType::RBRACE)) {
            try {
                features.push_back(parse_feature());
                expect(TokenType::SEMI, "Expected ';' after feature declaration");
            } catch (const ParsePanic&) {
                synchronize_feature();
            }
        }

        expect(TokenType::RBRACE, "Expected '}' to close class body");
        expect(TokenType::SEMI, "Expected ';' after class declaration");

        return std::make_unique<ClassNode>(
            class_line, class_name, parent_name, file_sym_, std::move(features));
    }

private:
    std::string filename_;
    const std::vector<Token>& tokens_;
    size_t pos_;
    size_t end_;
    StringPool& pool_;
    ErrorReporter& reporter_;
    Symbol object_sym_;
    Symbol self_sym_;
    Symbol file_sym_;

    const Token& current() const {
        if (pos_ < end_) {
            return tokens_[pos_];
        }
        return tokens_.back(); // END_OF_FILE
    }

    const Token& peek_next() const {
        if (pos_ + 1 < end_) {
            return tokens_[pos_ + 1];
        }
        return tokens_.back();
    }

    bool is_at_end() const {
        return pos_ >= end_ || tokens_[pos_].type == TokenType::END_OF_FILE;
    }

    bool check(TokenType type) const {
        return !is_at_end() && current().type == type;
    }

    const Token& advance() {
        const Token& tok = current();
        if (pos_ < end_) {
            pos_++;
        }
        return tok;
    }

    bool match(TokenType type) {
        if (check(type)) {
            advance();
            return true;
        }
        return false;
    }

    void syntax_error(const Token& tok, const std::string& msg) {
        reporter_.report(filename_, tok.line, tok.column, "Syntax",
                         msg + " (found '" + *tok.lexeme + "')");
    }

    const Token& expect(TokenType type, const std::string& msg) {
        if (check(type)) {
            return advance();
        }
        syntax_error(current(), msg);
        throw ParsePanic();
    }

    void synchronize_feature() {
        int brace_depth = 0;
        while (!is_at_end()) {
            if (check(TokenType::LBRACE)) {
                brace_depth++;
                advance();
            } else if (check(TokenType::RBRACE)) {
                if (brace_depth == 0) {
                    return; // Deja '}' para que parse_class cierre la clase
                }
                brace_depth--;
                advance();
            } else if (check(TokenType::SEMI) && brace_depth == 0) {
                advance(); // Consume ';' y recupera en la siguiente característica
                return;
            } else {
                advance();
            }
        }
    }

    // ------------------------------------------------------------------------
    // Características: métodos y atributos
    // ------------------------------------------------------------------------

    FeaturePtr parse_feature() {
        const Token& id_tok = expect(TokenType::OBJECTID, "Expected feature name (OBJECTID)");
        uint32_t feat_line = id_tok.line;
        Symbol feat_name = id_tok.lexeme;

        // Método: id ( [formals] ) : TYPE { expr }
        if (match(TokenType::LPAREN)) {
            std::vector<Formal> formals;
            if (!check(TokenType::RPAREN)) {
                do {
                    formals.push_back(parse_formal());
                } while (match(TokenType::COMMA));
            }
            expect(TokenType::RPAREN, "Expected ')' after formal parameters");
            expect(TokenType::COLON, "Expected ':' before method return type");
            const Token& ret_tok = expect(TokenType::TYPEID, "Expected return type (TYPEID)");
            expect(TokenType::LBRACE, "Expected '{' before method body");
            ExprPtr body = parse_expr();
            expect(TokenType::RBRACE, "Expected '}' after method body");

            return std::make_unique<MethodNode>(
                feat_line, feat_name, std::move(formals), ret_tok.lexeme, std::move(body));
        }

        // Atributo: id : TYPE [ <- expr ]
        expect(TokenType::COLON, "Expected ':' in attribute declaration");
        const Token& type_tok = expect(TokenType::TYPEID, "Expected attribute type (TYPEID)");

        ExprPtr init_expr;
        if (match(TokenType::ASSIGN)) {
            init_expr = parse_expr();
        } else {
            init_expr = std::make_unique<NoExpr>(feat_line);
        }

        return std::make_unique<AttrNode>(
            feat_line, feat_name, type_tok.lexeme, std::move(init_expr));
    }

    Formal parse_formal() {
        const Token& name_tok = expect(TokenType::OBJECTID, "Expected formal parameter name");
        expect(TokenType::COLON, "Expected ':' after formal parameter name");
        const Token& type_tok = expect(TokenType::TYPEID, "Expected formal parameter type");
        return Formal(name_tok.line, name_tok.lexeme, type_tok.lexeme);
    }

    // ------------------------------------------------------------------------
    // Expresiones (precedencia ascendente según el manual de COOL)
    // ------------------------------------------------------------------------

    ExprPtr parse_expr() {
        return parse_assignment();
    }

    // Nivel 1 (menor precedencia): Asignación derecha-asociativa (id <- expr)
    ExprPtr parse_assignment() {
        if (check(TokenType::OBJECTID) && peek_next().type == TokenType::ASSIGN) {
            const Token& id_tok = advance();
            advance(); // Consume '<-'
            ExprPtr rhs = parse_assignment();
            return std::make_unique<AssignExpr>(id_tok.line, id_tok.lexeme, std::move(rhs));
        }
        return parse_not();
    }

    // Nivel 2: Negación lógica (not expr)
    ExprPtr parse_not() {
        if (check(TokenType::NOT)) {
            const Token& not_tok = advance();
            ExprPtr operand = parse_not();
            return std::make_unique<UnaryExpr>(not_tok.line, UnaryOp::COMP, std::move(operand));
        }
        return parse_comparison();
    }

    // Nivel 3: Comparaciones no asociativas (<=, <, =)
    ExprPtr parse_comparison() {
        ExprPtr lhs = parse_additive();

        if (check(TokenType::LE) || check(TokenType::LT) || check(TokenType::EQ)) {
            const Token& op_tok = advance();
            BinaryOp op = BinaryOp::EQ;
            if (op_tok.type == TokenType::LE) op = BinaryOp::LEQ;
            else if (op_tok.type == TokenType::LT) op = BinaryOp::LT;

            ExprPtr rhs = parse_additive();

            if (check(TokenType::LE) || check(TokenType::LT) || check(TokenType::EQ)) {
                syntax_error(current(), "Comparison operators are non-associative in COOL");
                throw ParsePanic();
            }

            return std::make_unique<BinaryExpr>(op_tok.line, op, std::move(lhs), std::move(rhs));
        }

        return lhs;
    }

    // Nivel 4: Suma y resta izquierda-asociativas (+, -)
    ExprPtr parse_additive() {
        ExprPtr lhs = parse_multiplicative();

        while (check(TokenType::PLUS) || check(TokenType::MINUS)) {
            const Token& op_tok = advance();
            BinaryOp op = (op_tok.type == TokenType::PLUS) ? BinaryOp::PLUS : BinaryOp::SUB;
            ExprPtr rhs = parse_multiplicative();
            lhs = std::make_unique<BinaryExpr>(op_tok.line, op, std::move(lhs), std::move(rhs));
        }

        return lhs;
    }

    // Nivel 5: Multiplicación y división izquierda-asociativas (*, /)
    ExprPtr parse_multiplicative() {
        ExprPtr lhs = parse_unary();

        while (check(TokenType::MULT) || check(TokenType::DIV)) {
            const Token& op_tok = advance();
            BinaryOp op = (op_tok.type == TokenType::MULT) ? BinaryOp::MUL : BinaryOp::DIVIDE;
            ExprPtr rhs = parse_unary();
            lhs = std::make_unique<BinaryExpr>(op_tok.line, op, std::move(lhs), std::move(rhs));
        }

        return lhs;
    }

    // Nivel 6 y 7: Operadores unarios prefijos (isvoid, ~)
    ExprPtr parse_unary() {
        if (check(TokenType::ISVOID)) {
            const Token& tok = advance();
            return std::make_unique<UnaryExpr>(tok.line, UnaryOp::ISVOID, parse_unary());
        }
        if (check(TokenType::NEG)) {
            const Token& tok = advance();
            return std::make_unique<UnaryExpr>(tok.line, UnaryOp::NEG, parse_unary());
        }
        return parse_postfix();
    }

    // Nivel 8 y 9 (mayor precedencia): Despacho estático (@) y dinámico (.)
    ExprPtr parse_postfix() {
        ExprPtr expr = parse_primary();

        while (check(TokenType::AT) || check(TokenType::DOT)) {
            if (check(TokenType::AT)) {
                const Token& at_tok = advance();
                const Token& type_tok = expect(TokenType::TYPEID, "Expected type name after '@'");
                expect(TokenType::DOT, "Expected '.' after static dispatch type");
                const Token& method_tok = expect(TokenType::OBJECTID, "Expected method name after '.'");
                std::vector<ExprPtr> actuals = parse_argument_list();
                expr = std::make_unique<StaticDispatchExpr>(
                    at_tok.line, std::move(expr), type_tok.lexeme, method_tok.lexeme, std::move(actuals));
            } else {
                const Token& dot_tok = advance();
                const Token& method_tok = expect(TokenType::OBJECTID, "Expected method name after '.'");
                std::vector<ExprPtr> actuals = parse_argument_list();
                expr = std::make_unique<DispatchExpr>(
                    dot_tok.line, std::move(expr), method_tok.lexeme, std::move(actuals));
            }
        }

        return expr;
    }

    std::vector<ExprPtr> parse_argument_list() {
        expect(TokenType::LPAREN, "Expected '(' before argument list");
        std::vector<ExprPtr> args;
        if (!check(TokenType::RPAREN)) {
            do {
                args.push_back(parse_expr());
            } while (match(TokenType::COMMA));
        }
        expect(TokenType::RPAREN, "Expected ')' after argument list");
        return args;
    }

    // Expresiones primarias y estructuras de control
    ExprPtr parse_primary() {
        // if pred then e1 else e2 fi
        if (check(TokenType::IF)) {
            const Token& if_tok = advance();
            ExprPtr pred = parse_expr();
            expect(TokenType::THEN, "Expected 'then' in 'if' expression");
            ExprPtr then_exp = parse_expr();
            expect(TokenType::ELSE, "Expected 'else' in 'if' expression");
            ExprPtr else_exp = parse_expr();
            expect(TokenType::FI, "Expected 'fi' to close 'if' expression");
            return std::make_unique<CondExpr>(
                if_tok.line, std::move(pred), std::move(then_exp), std::move(else_exp));
        }

        // while pred loop body pool
        if (check(TokenType::WHILE)) {
            const Token& while_tok = advance();
            ExprPtr pred = parse_expr();
            expect(TokenType::LOOP, "Expected 'loop' in 'while' expression");
            ExprPtr body = parse_expr();
            expect(TokenType::POOL, "Expected 'pool' to close 'while' expression");
            return std::make_unique<LoopExpr>(while_tok.line, std::move(pred), std::move(body));
        }

        // { e1; e2; ... }
        if (check(TokenType::LBRACE)) {
            const Token& lbrace_tok = advance();
            std::vector<ExprPtr> exprs;
            if (check(TokenType::RBRACE)) {
                syntax_error(current(), "Empty block expression '{}' is not allowed in COOL");
                throw ParsePanic();
            }
            while (!is_at_end() && !check(TokenType::RBRACE)) {
                exprs.push_back(parse_expr());
                expect(TokenType::SEMI, "Expected ';' after expression in block");
            }
            expect(TokenType::RBRACE, "Expected '}' to close block expression");
            return std::make_unique<BlockExpr>(lbrace_tok.line, std::move(exprs));
        }

        // let x : T [<- init] (, y : T2 ...)* in body
        if (check(TokenType::LET)) {
            const Token& let_tok = advance();
            return parse_let_bindings(let_tok.line);
        }

        // case e0 of (x : T => e ;)+ esac
        if (check(TokenType::CASE)) {
            const Token& case_tok = advance();
            ExprPtr scrutinee = parse_expr();
            expect(TokenType::OF, "Expected 'of' after 'case' expression");

            std::vector<CaseBranch> branches;
            if (check(TokenType::ESAC)) {
                syntax_error(current(), "Expected at least one branch in 'case' expression");
                throw ParsePanic();
            }
            while (!is_at_end() && !check(TokenType::ESAC)) {
                const Token& var_tok = expect(TokenType::OBJECTID, "Expected identifier in 'case' branch");
                expect(TokenType::COLON, "Expected ':' in 'case' branch");
                const Token& type_tok = expect(TokenType::TYPEID, "Expected type in 'case' branch");
                expect(TokenType::DARROW, "Expected '=>' in 'case' branch");
                ExprPtr branch_expr = parse_expr();
                expect(TokenType::SEMI, "Expected ';' after 'case' branch");
                branches.emplace_back(var_tok.line, var_tok.lexeme, type_tok.lexeme, std::move(branch_expr));
            }
            expect(TokenType::ESAC, "Expected 'esac' to close 'case' expression");
            return std::make_unique<TypeCaseExpr>(case_tok.line, std::move(scrutinee), std::move(branches));
        }

        // new TYPE
        if (check(TokenType::NEW)) {
            const Token& new_tok = advance();
            const Token& type_tok = expect(TokenType::TYPEID, "Expected type name after 'new'");
            return std::make_unique<NewExpr>(new_tok.line, type_tok.lexeme);
        }

        // ( expr )
        if (check(TokenType::LPAREN)) {
            advance();
            ExprPtr inner = parse_expr();
            expect(TokenType::RPAREN, "Expected ')' after parenthesized expression");
            return inner;
        }

        // Literales
        if (check(TokenType::INT_CONST)) {
            const Token& tok = advance();
            return std::make_unique<IntConstExpr>(tok.line, tok.lexeme);
        }
        if (check(TokenType::STR_CONST)) {
            const Token& tok = advance();
            return std::make_unique<StringConstExpr>(tok.line, tok.lexeme);
        }
        if (check(TokenType::BOOL_CONST)) {
            const Token& tok = advance();
            return std::make_unique<BoolConstExpr>(tok.line, tok.bool_val);
        }

        // Identificador o despacho abreviado sobre self: f(arg1, arg2)
        if (check(TokenType::OBJECTID)) {
            const Token& id_tok = advance();
            if (check(TokenType::LPAREN)) {
                std::vector<ExprPtr> actuals = parse_argument_list();
                auto self_receiver = std::make_unique<ObjectExpr>(id_tok.line, self_sym_);
                return std::make_unique<DispatchExpr>(
                    id_tok.line, std::move(self_receiver), id_tok.lexeme, std::move(actuals));
            }
            return std::make_unique<ObjectExpr>(id_tok.line, id_tok.lexeme);
        }

        syntax_error(current(), "Unexpected token in expression");
        throw ParsePanic();
    }

    ExprPtr parse_let_bindings(uint32_t let_line) {
        const Token& id_tok = expect(TokenType::OBJECTID, "Expected identifier in 'let' binding");
        expect(TokenType::COLON, "Expected ':' in 'let' binding");
        const Token& type_tok = expect(TokenType::TYPEID, "Expected type in 'let' binding");

        ExprPtr init_expr;
        if (match(TokenType::ASSIGN)) {
            init_expr = parse_expr();
        } else {
            init_expr = std::make_unique<NoExpr>(id_tok.line);
        }

        ExprPtr body_expr;
        if (match(TokenType::COMMA)) {
            body_expr = parse_let_bindings(let_line);
        } else {
            expect(TokenType::IN, "Expected 'in' after 'let' bindings");
            body_expr = parse_expr();
        }

        return std::make_unique<LetExpr>(
            let_line, id_tok.lexeme, type_tok.lexeme, std::move(init_expr), std::move(body_expr));
    }
};

} // namespace

// ============================================================================
// Implementación de Parser (segmentación y orquestación)
// ============================================================================

Parser::Parser(const std::string& filename,
               const std::vector<Token>& tokens,
               StringPool& string_pool,
               ErrorReporter& error_reporter)
    : filename_(filename),
      tokens_(tokens),
      pool_(string_pool),
      reporter_(error_reporter) {}

std::vector<ClassTokenSlice> Parser::segment_classes() const {
    std::vector<ClassTokenSlice> slices;
    const size_t n = tokens_.size();
    size_t i = 0;
    size_t class_idx = 0;

    while (i < n && tokens_[i].type != TokenType::END_OF_FILE) {
        if (tokens_[i].type != TokenType::CLASS) {
            reporter_.report(filename_, tokens_[i].line, tokens_[i].column, "Syntax",
                             "Expected 'class' at top level (found '" + *tokens_[i].lexeme + "')");
            while (i < n && tokens_[i].type != TokenType::END_OF_FILE &&
                   tokens_[i].type != TokenType::CLASS) {
                i++;
            }
            continue;
        }

        size_t start = i;
        int brace_depth = 0;
        bool saw_lbrace = false;
        i++; // Avanza más allá de 'class'

        while (i < n && tokens_[i].type != TokenType::END_OF_FILE) {
            TokenType t = tokens_[i].type;
            if (t == TokenType::LBRACE) {
                brace_depth++;
                saw_lbrace = true;
                i++;
            } else if (t == TokenType::RBRACE) {
                if (brace_depth > 0) {
                    brace_depth--;
                }
                i++;
            } else if (t == TokenType::SEMI && brace_depth == 0 && saw_lbrace) {
                i++; // Incluye el ';' final de la clase
                break;
            } else if (t == TokenType::CLASS && brace_depth == 0) {
                // Recuperación si la clase anterior omitió '}' o ';'
                break;
            } else {
                i++;
            }
        }

        slices.push_back({class_idx++, start, i});
    }

    if (slices.empty() && !reporter_.has_errors()) {
        reporter_.report(filename_, 1, 1, "Syntax", "Program must contain at least one class");
    }

    return slices;
}

ClassPtr Parser::parse_class_slice(const ClassTokenSlice& slice) const {
    ClassParser worker(filename_, tokens_, slice.start_idx, slice.end_idx, pool_, reporter_);
    try {
        return worker.parse_class();
    } catch (const ParsePanic&) {
        return nullptr;
    }
}

std::unique_ptr<ProgramNode> Parser::parse_sequential() const {
    std::vector<ClassTokenSlice> slices = segment_classes();
    std::vector<ClassPtr> classes;
    classes.reserve(slices.size());

    for (const auto& slice : slices) {
        ClassPtr cls = parse_class_slice(slice);
        if (cls) {
            classes.push_back(std::move(cls));
        }
    }

    uint32_t prog_line = tokens_.empty() ? 1 : tokens_.front().line;
    return std::make_unique<ProgramNode>(prog_line, std::move(classes));
}

std::unique_ptr<ProgramNode> Parser::parse_parallel(ThreadPool& pool) const {
    std::vector<ClassTokenSlice> slices = segment_classes();
    std::vector<std::future<ClassPtr>> futures;
    futures.reserve(slices.size());

    for (const auto& slice : slices) {
        futures.push_back(pool.submit([this, slice]() {
            return parse_class_slice(slice);
        }));
    }

    // Recolección determinista respetando el orden original del código fuente
    std::vector<ClassPtr> classes;
    classes.reserve(slices.size());
    for (auto& fut : futures) {
        ClassPtr cls = fut.get();
        if (cls) {
            classes.push_back(std::move(cls));
        }
    }

    uint32_t prog_line = tokens_.empty() ? 1 : tokens_.front().line;
    return std::make_unique<ProgramNode>(prog_line, std::move(classes));
}