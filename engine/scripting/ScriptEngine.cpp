// ZenScript : langage de script interprété du moteur ZENIGH.
//
// Couvre le sous-ensemble utile pour écrire de vraies mécaniques de jeu :
// variables, nombres, chaînes, booléens, tableaux, objets, opérateurs,
// conditions, boucles while/for, fonctions définies par l'utilisateur et appels
// de fonctions natives exposées par le moteur.
//
// Pipeline : Lexer -> Parser (AST) -> Interpréteur (arbre, pas de bytecode).
// Choix assumé : un arbre est plus simple à corriger et assez rapide pour des
// scripts de gameplay (quelques milliers d'instructions par frame).
#include "scripting/ScriptEngine.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "core/Logger.h"
#include "scene/Component.h"
#include "physics/Collider.h"
#include "physics/RigidBody.h"
#include "scripting/ScriptComponent.h"

namespace zenigh {

// ---------------------------------------------------------------------------
// Valeurs
// ---------------------------------------------------------------------------
double ScriptValue::AsNumber() const noexcept {
    switch (type) {
        case Type::Number: return number;
        case Type::Bool: return boolean ? 1.0 : 0.0;
        case Type::String: {
            try { return std::stod(text); } catch (...) { return 0.0; }
        }
        default: return 0.0;
    }
}

bool ScriptValue::AsBool() const noexcept {
    switch (type) {
        case Type::Bool: return boolean;
        case Type::Number: return number != 0.0;
        case Type::String: return !text.empty();
        case Type::Array: return !array.empty();
        case Type::Object: return !fields.empty();
        case Type::Nil: return false;
        default: return true;
    }
}

std::string ScriptValue::AsString() const {
    switch (type) {
        case Type::Nil: return "nil";
        case Type::Bool: return boolean ? "true" : "false";
        case Type::String: return text;
        case Type::Number: {
            char buf[64];
            if (number == std::floor(number) && std::fabs(number) < 1e15)
                std::snprintf(buf, sizeof(buf), "%.0f", number);
            else
                std::snprintf(buf, sizeof(buf), "%g", number);
            return buf;
        }
        case Type::Array: {
            std::string out = "[";
            for (std::size_t i = 0; i < array.size(); ++i) {
                if (i) out += ", ";
                out += array[i].AsString();
            }
            return out + "]";
        }
        case Type::Object: {
            std::string out = "{";
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (i) out += ", ";
                out += fields[i].first + ": " + fields[i].second.AsString();
            }
            return out + "}";
        }
        case Type::Function: return "<function>";
        case Type::Native: return "<native " + text + ">";
    }
    return "";
}

const ScriptValue* ScriptValue::Get(const std::string& key) const {
    for (const auto& f : fields)
        if (f.first == key) return &f.second;
    return nullptr;
}

void ScriptValue::Set(const std::string& key, ScriptValue value) {
    for (auto& f : fields) {
        if (f.first == key) { f.second = std::move(value); return; }
    }
    fields.emplace_back(key, std::move(value));
}

ScriptValue* ScriptValue::Index(const ScriptValue& key) {
    if (type == Type::Array && key.type == Type::Number) {
        const auto i = static_cast<std::size_t>(key.number);
        if (i < array.size()) return &array[i];
        return nullptr;
    }
    const std::string k = key.AsString();
    for (auto& f : fields)
        if (f.first == k) return &f.second;
    return nullptr;
}

namespace {

// ---------------------------------------------------------------------------
// Lexer
// ---------------------------------------------------------------------------
enum class Tok {
    End, Number, String, Ident,
    LParen, RParen, LBrace, RBrace, LBracket, RBracket,
    Comma, Dot, Semicolon, Colon,
    Plus, Minus, Star, Slash, Percent,
    Assign, Eq, NotEq, Less, LessEq, Greater, GreaterEq,
    AndAnd, OrOr, Not,
    PlusAssign, MinusAssign, StarAssign, SlashAssign,
    KwLet, KwIf, KwElse, KwWhile, KwFor, KwFunction, KwReturn, KwTrue, KwFalse, KwNil,
    KwBreak, KwContinue
};

struct Token {
    Tok kind = Tok::End;
    std::string text;
    double number = 0.0;
    int line = 1;
    int col = 1;
};

class Lexer {
public:
    Lexer(const std::string& src, std::vector<ScriptEngine::Diagnostic>& diag)
        : m_src(src), m_diag(diag) {}

    std::vector<Token> Run() {
        std::vector<Token> out;
        for (;;) {
            Token t = Next();
            const bool end = t.kind == Tok::End;
            out.push_back(std::move(t));
            if (end) break;
        }
        return out;
    }

private:
    const std::string& m_src;
    std::vector<ScriptEngine::Diagnostic>& m_diag;
    std::size_t m_pos = 0;
    int m_line = 1;
    int m_col = 1;

    char Peek(std::size_t off = 0) const {
        const std::size_t i = m_pos + off;
        return i < m_src.size() ? m_src[i] : '\0';
    }
    char Advance() {
        const char c = Peek();
        ++m_pos;
        if (c == '\n') { ++m_line; m_col = 1; } else { ++m_col; }
        return c;
    }
    void Error(const std::string& msg) { m_diag.push_back({msg, m_line, m_col}); }

    Token Next() {
        // Espaces et commentaires (// , # , /* */)
        for (;;) {
            const char c = Peek();
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { Advance(); continue; }
            if (c == '/' && Peek(1) == '/') { while (Peek() && Peek() != '\n') Advance(); continue; }
            if (c == '#') { while (Peek() && Peek() != '\n') Advance(); continue; }
            if (c == '/' && Peek(1) == '*') {
                Advance(); Advance();
                while (Peek() && !(Peek() == '*' && Peek(1) == '/')) Advance();
                if (Peek()) { Advance(); Advance(); }
                continue;
            }
            break;
        }

        const int line = m_line, col = m_col;
        const char c = Peek();
        auto finish = [&](Token t) { t.line = line; t.col = col; return t; };
        if (c == '\0') return finish(Token{});

        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '.' && std::isdigit(static_cast<unsigned char>(Peek(1))))) {
            std::string lit;
            while (std::isdigit(static_cast<unsigned char>(Peek())) || Peek() == '.') lit += Advance();
            Token t;
            t.kind = Tok::Number;
            try { t.number = std::stod(lit); }
            catch (...) { Error("nombre invalide : " + lit); t.number = 0.0; }
            return finish(t);
        }

        if (c == '"' || c == '\'') {
            const char quote = Advance();
            std::string s;
            bool closed = false;
            while (Peek()) {
                const char ch = Advance();
                if (ch == quote) { closed = true; break; }
                if (ch == '\\') {
                    const char e = Advance();
                    switch (e) {
                        case 'n': s += '\n'; break;
                        case 't': s += '\t'; break;
                        case 'r': s += '\r'; break;
                        case '\\': s += '\\'; break;
                        case '"': s += '"'; break;
                        case '\'': s += '\''; break;
                        default: s += e; break;
                    }
                } else {
                    s += ch;
                }
            }
            if (!closed) Error("chaîne non terminée");
            Token t;
            t.kind = Tok::String;
            t.text = std::move(s);
            return finish(t);
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::string id;
            while (std::isalnum(static_cast<unsigned char>(Peek())) || Peek() == '_') id += Advance();
            static const std::unordered_map<std::string, Tok> kKeywords = {
                {"let", Tok::KwLet},           {"var", Tok::KwLet},     {"if", Tok::KwIf},
                {"else", Tok::KwElse},         {"while", Tok::KwWhile}, {"for", Tok::KwFor},
                {"function", Tok::KwFunction}, {"fn", Tok::KwFunction}, {"return", Tok::KwReturn},
                {"true", Tok::KwTrue},         {"false", Tok::KwFalse}, {"nil", Tok::KwNil},
                {"null", Tok::KwNil},          {"break", Tok::KwBreak}, {"continue", Tok::KwContinue},
            };
            const auto it = kKeywords.find(id);
            Token t;
            t.kind = it != kKeywords.end() ? it->second : Tok::Ident;
            t.text = std::move(id);
            return finish(t);
        }

        Token t;
        auto simple = [&](Tok k) { Advance(); t.kind = k; return finish(t); };
        switch (c) {
            case '(': return simple(Tok::LParen);
            case ')': return simple(Tok::RParen);
            case '{': return simple(Tok::LBrace);
            case '}': return simple(Tok::RBrace);
            case '[': return simple(Tok::LBracket);
            case ']': return simple(Tok::RBracket);
            case ',': return simple(Tok::Comma);
            case '.': return simple(Tok::Dot);
            case ';': return simple(Tok::Semicolon);
            case ':': return simple(Tok::Colon);
            case '%': return simple(Tok::Percent);
            case '+':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::PlusAssign; }
                else t.kind = Tok::Plus;
                return finish(t);
            case '-':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::MinusAssign; }
                else t.kind = Tok::Minus;
                return finish(t);
            case '*':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::StarAssign; }
                else t.kind = Tok::Star;
                return finish(t);
            case '/':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::SlashAssign; }
                else t.kind = Tok::Slash;
                return finish(t);
            case '=':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::Eq; }
                else t.kind = Tok::Assign;
                return finish(t);
            case '!':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::NotEq; }
                else t.kind = Tok::Not;
                return finish(t);
            case '<':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::LessEq; }
                else t.kind = Tok::Less;
                return finish(t);
            case '>':
                Advance();
                if (Peek() == '=') { Advance(); t.kind = Tok::GreaterEq; }
                else t.kind = Tok::Greater;
                return finish(t);
            case '&':
                Advance();
                if (Peek() == '&') { Advance(); t.kind = Tok::AndAnd; }
                else Error("caractère inattendu '&'");
                return finish(t);
            case '|':
                Advance();
                if (Peek() == '|') { Advance(); t.kind = Tok::OrOr; }
                else Error("caractère inattendu '|'");
                return finish(t);
            default:
                Advance();
                Error(std::string("caractère inattendu '") + c + "'");
                return finish(Token{});
        }
    }
};

// ---------------------------------------------------------------------------
// AST
// ---------------------------------------------------------------------------
struct Expr;
struct Stmt;
using ExprPtr = std::shared_ptr<Expr>;
using StmtPtr = std::shared_ptr<Stmt>;

struct Expr {
    enum class Kind {
        Number, String, Bool, Nil, Ident,
        Binary, Unary, Call, Member, Index, Array, Object, Function, Assign
    } kind = Kind::Nil;

    double number = 0.0;
    bool boolean = false;
    std::string text;
    std::vector<ExprPtr> children;
    std::vector<std::pair<std::string, ExprPtr>> fields;
    std::vector<std::string> params;
    std::vector<StmtPtr> body;
    int line = 0;
};

struct Stmt {
    enum class Kind { Expr, Let, If, While, For, Block, FunctionDecl, Return, Break, Continue };
    Kind kind = Kind::Expr;
    ExprPtr expr;
    std::string name;
    ExprPtr init;
    ExprPtr condition;
    ExprPtr step;
    std::vector<StmtPtr> body;
    std::vector<StmtPtr> elseBody;
    std::vector<std::string> params;
    int line = 0;
};

struct ProgramImpl {
    std::vector<StmtPtr> statements;
};

} // namespace

struct ScriptProgram {
    std::shared_ptr<ProgramImpl> impl;
    std::string sourceName;
    std::vector<ScriptEngine::Diagnostic> diagnostics;
};

namespace {

// ---------------------------------------------------------------------------
// Parser
// ---------------------------------------------------------------------------
class Parser {
public:
    Parser(std::vector<Token> tokens, std::vector<ScriptEngine::Diagnostic>& diag)
        : m_tokens(std::move(tokens)), m_diag(diag) {}

    std::vector<StmtPtr> ParseProgram() {
        std::vector<StmtPtr> out;
        while (!Check(Tok::End)) {
            StmtPtr s = ParseStatement();
            if (!s) { Synchronize(); continue; }
            out.push_back(std::move(s));
        }
        return out;
    }

private:
    std::vector<Token> m_tokens;
    std::vector<ScriptEngine::Diagnostic>& m_diag;
    std::size_t m_pos = 0;

    const Token& Cur() const { return m_tokens[std::min(m_pos, m_tokens.size() - 1)]; }
    const Token& Prev() const { return m_tokens[m_pos > 0 ? m_pos - 1 : 0]; }
    bool Check(Tok k) const { return Cur().kind == k; }
    bool AtEnd() const { return Check(Tok::End); }

    const Token& Advance() {
        if (!AtEnd()) ++m_pos;
        return Prev();
    }

    void Error(const std::string& msg) {
        if (m_diag.size() < 50) m_diag.push_back({msg, Cur().line, Cur().col});
    }

    bool Match(Tok k) {
        if (!Check(k)) return false;
        Advance();
        return true;
    }

    void Synchronize() {
        while (!AtEnd()) {
            if (Check(Tok::Semicolon)) { Advance(); return; }
            if (Check(Tok::RBrace) || Check(Tok::LBrace)) return;
            Advance();
        }
    }

    bool Expect(Tok k, const char* what) {
        if (Match(k)) return true;
        Error(std::string("attendu : ") + what);
        return false;
    }

    StmtPtr ParseStatement() {
        const int line = Cur().line;
        if (Match(Tok::KwLet)) return ParseLet(line);
        if (Match(Tok::KwIf)) return ParseIf(line);
        if (Match(Tok::KwWhile)) return ParseWhile(line);
        if (Match(Tok::KwFor)) return ParseFor(line);
        if (Match(Tok::KwFunction)) return ParseFunctionDecl(line);
        if (Match(Tok::KwReturn)) return ParseReturn(line);
        if (Match(Tok::KwBreak)) {
            auto s = std::make_shared<Stmt>();
            s->kind = Stmt::Kind::Break;
            s->line = line;
            Match(Tok::Semicolon);
            return s;
        }
        if (Match(Tok::KwContinue)) {
            auto s = std::make_shared<Stmt>();
            s->kind = Stmt::Kind::Continue;
            s->line = line;
            Match(Tok::Semicolon);
            return s;
        }
        if (Check(Tok::LBrace)) return ParseBlock(line);
        return ParseExprStatement(line);
    }

    StmtPtr ParseLet(int line) {
        if (!Check(Tok::Ident)) { Error("nom de variable attendu"); return nullptr; }
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::Let;
        s->line = line;
        s->name = Advance().text;
        if (Match(Tok::Assign)) s->init = ParseExpression();
        Match(Tok::Semicolon);
        return s;
    }

    StmtPtr ParseExprStatement(int line) {
        ExprPtr e = ParseExpression();
        if (!e) return nullptr;
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::Expr;
        s->expr = std::move(e);
        s->line = line;
        Match(Tok::Semicolon);
        return s;
    }

    std::vector<StmtPtr> ParseBlockStatements() {
        std::vector<StmtPtr> body;
        if (!Expect(Tok::LBrace, "'{'")) return body;
        while (!Check(Tok::RBrace) && !AtEnd()) {
            StmtPtr s = ParseStatement();
            if (!s) { Synchronize(); continue; }
            body.push_back(std::move(s));
        }
        Expect(Tok::RBrace, "'}'");
        return body;
    }

    StmtPtr ParseBlock(int line) {
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::Block;
        s->line = line;
        s->body = ParseBlockStatements();
        return s;
    }

    // Condition : avec ou sans parenthèses, pour rester proche du C et de Lua.
    ExprPtr ParseCondition() {
        if (Match(Tok::LParen)) {
            ExprPtr e = ParseExpression();
            Expect(Tok::RParen, "')'");
            return e;
        }
        return ParseExpression();
    }

    StmtPtr ParseIf(int line) {
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::If;
        s->line = line;
        s->condition = ParseCondition();
        if (!s->condition) return nullptr;
        s->body = ParseBlockStatements();
        if (Match(Tok::KwElse)) {
            if (Match(Tok::KwIf)) {
                StmtPtr nested = ParseIf(Cur().line);
                if (nested) s->elseBody.push_back(std::move(nested));
            } else {
                s->elseBody = ParseBlockStatements();
            }
        }
        return s;
    }

    StmtPtr ParseWhile(int line) {
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::While;
        s->line = line;
        s->condition = ParseCondition();
        if (!s->condition) return nullptr;
        s->body = ParseBlockStatements();
        return s;
    }

    StmtPtr ParseFor(int line) {
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::For;
        s->line = line;
        if (!Expect(Tok::LParen, "'('")) return nullptr;
        Match(Tok::KwLet);
        if (!Check(Tok::Ident)) { Error("variable de boucle attendue"); return nullptr; }
        s->name = Advance().text;
        if (Match(Tok::Assign)) s->init = ParseExpression();
        Expect(Tok::Semicolon, "';'");
        if (!Check(Tok::Semicolon)) s->condition = ParseExpression();
        Expect(Tok::Semicolon, "';'");
        if (!Check(Tok::RParen)) s->step = ParseExpression();
        Expect(Tok::RParen, "')'");
        s->body = ParseBlockStatements();
        return s;
    }

    StmtPtr ParseFunctionDecl(int line) {
        if (!Check(Tok::Ident)) { Error("nom de fonction attendu"); return nullptr; }
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::FunctionDecl;
        s->line = line;
        s->name = Advance().text;
        if (!Expect(Tok::LParen, "'('")) return nullptr;
        if (!Check(Tok::RParen)) {
            do {
                if (!Check(Tok::Ident)) { Error("paramètre attendu"); return nullptr; }
                s->params.push_back(Advance().text);
            } while (Match(Tok::Comma));
        }
        Expect(Tok::RParen, "')'");
        s->body = ParseBlockStatements();
        return s;
    }

    StmtPtr ParseReturn(int line) {
        auto s = std::make_shared<Stmt>();
        s->kind = Stmt::Kind::Return;
        s->line = line;
        if (!Check(Tok::Semicolon) && !Check(Tok::RBrace) && !AtEnd())
            s->expr = ParseExpression();
        Match(Tok::Semicolon);
        return s;
    }

    ExprPtr ParseExpression() { return ParseAssign(); }

    ExprPtr MakeBinary(const std::string& op, ExprPtr a, ExprPtr b, int line) {
        auto e = std::make_shared<Expr>();
        e->kind = Expr::Kind::Binary;
        e->text = op;
        e->children = {std::move(a), std::move(b)};
        e->line = line;
        return e;
    }

    ExprPtr ParseAssign() {
        ExprPtr left = ParseOr();
        if (!left) return nullptr;
        Tok compound = Tok::End;
        if (Match(Tok::Assign)) compound = Tok::Assign;
        else if (Check(Tok::PlusAssign)) compound = Tok::Plus;
        else if (Check(Tok::MinusAssign)) compound = Tok::Minus;
        else if (Check(Tok::StarAssign)) compound = Tok::Star;
        else if (Check(Tok::SlashAssign)) compound = Tok::Slash;
        if (compound != Tok::End && Cur().kind != Tok::End) {
            const int line = left->line;
            if (compound != Tok::Assign) Advance();
            ExprPtr right = ParseAssign();
            if (!right) return nullptr;
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Assign;
            e->line = line;
            if (compound == Tok::Assign) {
                e->children = {left, right};
            } else {
                auto bin = std::make_shared<Expr>();
                bin->kind = Expr::Kind::Binary;
                bin->text = compound == Tok::Plus ? "+" : compound == Tok::Minus ? "-"
                           : compound == Tok::Star ? "*" : "/";
                bin->children = {left, right};
                bin->line = line;
                e->children = {left, bin};
            }
            return e;
        }
        return left;
    }

    ExprPtr ParseOr() {
        ExprPtr left = ParseAnd();
        while (left && Check(Tok::OrOr)) {
            const int line = Cur().line;
            Advance();
            ExprPtr right = ParseAnd();
            if (!right) return nullptr;
            left = MakeBinary("||", left, right, line);
        }
        return left;
    }

    ExprPtr ParseAnd() {
        ExprPtr left = ParseEquality();
        while (left && Check(Tok::AndAnd)) {
            const int line = Cur().line;
            Advance();
            ExprPtr right = ParseEquality();
            if (!right) return nullptr;
            left = MakeBinary("&&", left, right, line);
        }
        return left;
    }

    ExprPtr ParseEquality() {
        ExprPtr left = ParseRelational();
        while (left && (Check(Tok::Eq) || Check(Tok::NotEq))) {
            const std::string op = Check(Tok::Eq) ? "==" : "!=";
            const int line = Cur().line;
            Advance();
            ExprPtr right = ParseRelational();
            if (!right) return nullptr;
            left = MakeBinary(op, left, right, line);
        }
        return left;
    }

    ExprPtr ParseRelational() {
        ExprPtr left = ParseAdditive();
        while (left && (Check(Tok::Less) || Check(Tok::LessEq) || Check(Tok::Greater) ||
                        Check(Tok::GreaterEq))) {
            std::string op;
            switch (Cur().kind) {
                case Tok::Less: op = "<"; break;
                case Tok::LessEq: op = "<="; break;
                case Tok::Greater: op = ">"; break;
                default: op = ">="; break;
            }
            const int line = Cur().line;
            Advance();
            ExprPtr right = ParseAdditive();
            if (!right) return nullptr;
            left = MakeBinary(op, left, right, line);
        }
        return left;
    }

    ExprPtr ParseAdditive() {
        ExprPtr left = ParseMultiplicative();
        while (left && (Check(Tok::Plus) || Check(Tok::Minus))) {
            const std::string op = Check(Tok::Plus) ? "+" : "-";
            const int line = Cur().line;
            Advance();
            ExprPtr right = ParseMultiplicative();
            if (!right) return nullptr;
            left = MakeBinary(op, left, right, line);
        }
        return left;
    }

    ExprPtr ParseMultiplicative() {
        ExprPtr left = ParseUnary();
        while (left && (Check(Tok::Star) || Check(Tok::Slash) || Check(Tok::Percent))) {
            std::string op = "*";
            if (Check(Tok::Slash)) op = "/";
            else if (Check(Tok::Percent)) op = "%";
            const int line = Cur().line;
            Advance();
            ExprPtr right = ParseUnary();
            if (!right) return nullptr;
            left = MakeBinary(op, left, right, line);
        }
        return left;
    }

    ExprPtr ParseUnary() {
        if (Check(Tok::Minus) || Check(Tok::Not)) {
            const std::string op = Check(Tok::Minus) ? "-" : "!";
            const int line = Cur().line;
            Advance();
            ExprPtr operand = ParseUnary();
            if (!operand) return nullptr;
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Unary;
            e->text = op;
            e->children = {operand};
            e->line = line;
            return e;
        }
        return ParsePostfix();
    }

    ExprPtr ParsePostfix() {
        ExprPtr e = ParsePrimary();
        if (!e) return nullptr;
        for (;;) {
            if (Match(Tok::Dot)) {
                if (!Check(Tok::Ident)) { Error("nom de membre attendu"); return nullptr; }
                auto m = std::make_shared<Expr>();
                m->kind = Expr::Kind::Member;
                m->text = Advance().text;
                m->children = {e};
                m->line = e->line;
                e = m;
            } else if (Match(Tok::LBracket)) {
                ExprPtr idx = ParseExpression();
                if (!idx) return nullptr;
                if (!Expect(Tok::RBracket, "']'")) return nullptr;
                auto m = std::make_shared<Expr>();
                m->kind = Expr::Kind::Index;
                m->children = {e, idx};
                m->line = e->line;
                e = m;
            } else if (Match(Tok::LParen)) {
                auto call = std::make_shared<Expr>();
                call->kind = Expr::Kind::Call;
                call->children.push_back(e);
                if (!Check(Tok::RParen)) {
                    do {
                        ExprPtr arg = ParseExpression();
                        if (!arg) return nullptr;
                        call->children.push_back(arg);
                    } while (Match(Tok::Comma));
                }
                if (!Expect(Tok::RParen, "')'")) return nullptr;
                call->line = e->line;
                e = call;
            } else {
                break;
            }
        }
        return e;
    }

    ExprPtr ParsePrimary() {
        const int line = Cur().line;
        if (Match(Tok::Number)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Number;
            e->number = Prev().number;
            e->line = line;
            return e;
        }
        if (Match(Tok::String)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::String;
            e->text = Prev().text;
            e->line = line;
            return e;
        }
        if (Match(Tok::KwTrue) || Match(Tok::KwFalse)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Bool;
            e->boolean = Prev().kind == Tok::KwTrue;
            e->line = line;
            return e;
        }
        if (Match(Tok::KwNil)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Nil;
            e->line = line;
            return e;
        }
        if (Match(Tok::Ident)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Ident;
            e->text = Prev().text;
            e->line = line;
            return e;
        }
        if (Match(Tok::LParen)) {
            ExprPtr e = ParseExpression();
            Expect(Tok::RParen, "')'");
            return e;
        }
        if (Match(Tok::LBracket)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Array;
            e->line = line;
            if (!Check(Tok::RBracket)) {
                do {
                    ExprPtr item = ParseExpression();
                    if (!item) return nullptr;
                    e->children.push_back(std::move(item));
                } while (Match(Tok::Comma));
            }
            Expect(Tok::RBracket, "']'");
            return e;
        }
        if (Match(Tok::LBrace)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Object;
            e->line = line;
            if (!Check(Tok::RBrace)) {
                do {
                    if (!Check(Tok::Ident) && !Check(Tok::String)) {
                        Error("clé d'objet attendue");
                        return nullptr;
                    }
                    const std::string key = Advance().text;
                    Expect(Tok::Colon, "':'");
                    ExprPtr val = ParseExpression();
                    if (!val) return nullptr;
                    e->fields.emplace_back(key, std::move(val));
                } while (Match(Tok::Comma));
            }
            Expect(Tok::RBrace, "'}'");
            return e;
        }
        if (Match(Tok::KwFunction)) {
            auto e = std::make_shared<Expr>();
            e->kind = Expr::Kind::Function;
            e->line = line;
            if (!Expect(Tok::LParen, "'('")) return nullptr;
            if (!Check(Tok::RParen)) {
                do {
                    if (!Check(Tok::Ident)) { Error("paramètre attendu"); return nullptr; }
                    e->params.push_back(Advance().text);
                } while (Match(Tok::Comma));
            }
            Expect(Tok::RParen, "')'");
            e->body = ParseBlockStatements();
            return e;
        }
        Error("expression attendue");
        return nullptr;
    }
};

// ---------------------------------------------------------------------------
// Interpréteur
//
// Les fonctions sont matérialisées par un nom unique (« f#3 ») stocké dans la
// valeur, ce qui évite de faire voyager des pointeurs dans la valeur elle-même.
// ---------------------------------------------------------------------------
struct Scope {
    std::unordered_map<std::string, ScriptValue> vars;
    Scope* parent = nullptr;

    ScriptValue* Find(const std::string& name) {
        for (Scope* s = this; s; s = s->parent) {
            auto it = s->vars.find(name);
            if (it != s->vars.end()) return &it->second;
        }
        return nullptr;
    }
};

struct FunctionDef {
    std::string name;
    std::vector<std::string> params;
    std::vector<StmtPtr> body;
};

enum class Flow { Normal, Break, Continue, Return };

// État persistant d'une instance de script : les fonctions déclarées au top
// niveau et la portée globale survivent d'une frame à l'autre.
struct ScriptState {
    Scope global;
    std::vector<std::unique_ptr<FunctionDef>> functions;
    std::unordered_map<std::string, std::size_t> functionByName;
    bool initialized = false;
};

struct ScriptRuntimeError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Interpreter {
public:
    Interpreter(ScriptEngine& engine, ScriptContext& ctx,
                std::vector<std::pair<std::string, NativeFn>>& natives, ScriptState& state)
        : m_engine(engine), m_ctx(ctx), m_natives(natives), m_state(state) {}

    // Exécute le programme une seule fois (déclarations, start()).
    void Initialize(const std::vector<StmtPtr>& program) {
        m_scope = &m_state.global;
        m_state.global.parent = nullptr;
        ExecBlock(program, m_state.global);
        m_state.initialized = true;
    }

    // Appelle une fonction du script si elle existe.
    bool CallScriptFunction(const std::string& name, std::vector<ScriptValue> args, ScriptValue& out) {
        auto it = m_state.functionByName.find(name);
        if (it == m_state.functionByName.end()) return false;
        out = CallFunction(*m_state.functions[it->second], args);
        return true;
    }

    bool HasFunction(const std::string& name) const {
        return m_state.functionByName.count(name) != 0;
    }

    ScriptValue EvalRoot(const ExprPtr& expr) {
        m_scope = &m_state.global;
        return Eval(expr, m_state.global);
    }

    const std::string& Error() const noexcept { return m_error; }

private:
    ScriptEngine& m_engine;
    ScriptContext& m_ctx;
    std::vector<std::pair<std::string, NativeFn>>& m_natives;
    ScriptState& m_state;
    Scope* m_scope = nullptr;
    ScriptValue m_returnValue;
    std::string m_error;
    int m_callDepth = 0;

    [[noreturn]] void Fail(const std::string& msg) {
        m_error = msg;
        throw ScriptRuntimeError(msg);
    }

    // ------------------------------------------------------------- variables
    ScriptValue* Lookup(const std::string& name, Scope& scope) { return scope.Find(name); }

    const ScriptValue* LookupNative(const std::string& name) const {
        for (const auto& [n, f] : m_natives)
            if (n == name) return &kNativeMarker;
        return nullptr;
    }

    static const ScriptValue kNativeMarker;

    // ------------------------------------------------------------ instructions
    Flow Exec(Stmt* s, Scope& scope) {
        switch (s->kind) {
            case Stmt::Kind::Expr:
                Eval(s->expr, scope);
                return Flow::Normal;
            case Stmt::Kind::Let: {
                ScriptValue v = s->init ? Eval(s->init, scope) : ScriptValue::Nil();
                scope.vars[s->name] = std::move(v);
                return Flow::Normal;
            }
            case Stmt::Kind::Block: {
                Scope inner;
                inner.parent = &scope;
                return ExecBlock(s->body, inner);
            }
            case Stmt::Kind::If: {
                Scope inner;
                inner.parent = &scope;
                if (Eval(s->condition, scope).AsBool()) return ExecBlock(s->body, inner);
                return ExecBlock(s->elseBody, inner);
            }
            case Stmt::Kind::While: {
                int guard = 0;
                while (Eval(s->condition, scope).AsBool()) {
                    if (++guard > 500000) Fail("boucle while trop longue (infinie ?)");
                    Scope inner;
                    inner.parent = &scope;
                    const Flow f = ExecBlock(s->body, inner);
                    if (f == Flow::Break) break;
                    if (f == Flow::Return) return f;
                }
                return Flow::Normal;
            }
            case Stmt::Kind::For: {
                Scope loop;
                loop.parent = &scope;
                loop.vars[s->name] = s->init ? Eval(s->init, scope) : ScriptValue::Num(0);
                int guard = 0;
                while (true) {
                    if (s->condition && !Eval(s->condition, loop).AsBool()) break;
                    if (++guard > 500000) Fail("boucle for trop longue (infinie ?)");
                    Scope body;
                    body.parent = &loop;
                    const Flow f = ExecBlock(s->body, body);
                    if (f == Flow::Break) break;
                    if (f == Flow::Return) return f;
                    if (s->step) Eval(s->step, loop);
                }
                return Flow::Normal;
            }
            case Stmt::Kind::FunctionDecl: {
                DeclareFunction(s->name, s->params, s->body, scope);
                return Flow::Normal;
            }
            case Stmt::Kind::Return:
                m_returnValue = s->expr ? Eval(s->expr, scope) : ScriptValue::Nil();
                return Flow::Return;
            case Stmt::Kind::Break: return Flow::Break;
            case Stmt::Kind::Continue: return Flow::Continue;
        }
        return Flow::Normal;
    }

    Flow ExecBlock(const std::vector<StmtPtr>& body, Scope& scope) {
        for (const StmtPtr& s : body) {
            if (!s) continue;
            const Flow f = Exec(s.get(), scope);
            if (f != Flow::Normal) return f;
        }
        return Flow::Normal;
    }

    void DeclareFunction(const std::string& name, const std::vector<std::string>& params,
                         const std::vector<StmtPtr>& body, Scope& scope) {
        auto def = std::make_unique<FunctionDef>();
        def->name = name;
        def->params = params;
        def->body = body;
        const std::size_t index = m_state.functions.size();
        m_state.functions.push_back(std::move(def));
        m_state.functionByName[name] = index;
        ScriptValue v;
        v.type = ScriptValue::Type::Function;
        v.text = name;
        v.functionId = static_cast<int>(index);
        scope.vars[name] = v;
        m_state.global.vars[name] = v;
    }

    // ------------------------------------------------------------ expressions
    ScriptValue Eval(const ExprPtr& expr, Scope& scope) {
        if (!expr) return ScriptValue::Nil();
        switch (expr->kind) {
            case Expr::Kind::Number: return ScriptValue::Num(expr->number);
            case Expr::Kind::String: return ScriptValue::Str(expr->text);
            case Expr::Kind::Bool: return ScriptValue::Bool(expr->boolean);
            case Expr::Kind::Nil: return ScriptValue::Nil();
            case Expr::Kind::Ident: {
                if (ScriptValue* v = Lookup(expr->text, scope)) return *v;
                if (LookupNative(expr->text)) return ScriptValue::Native(expr->text);
                return ScriptValue::Nil();
            }
            case Expr::Kind::Array: {
                ScriptValue v;
                v.type = ScriptValue::Type::Array;
                for (const ExprPtr& item : expr->children) v.array.push_back(Eval(item, scope));
                return v;
            }
            case Expr::Kind::Object: {
                ScriptValue v;
                v.type = ScriptValue::Type::Object;
                for (const auto& [key, val] : expr->fields) v.Set(key, Eval(val, scope));
                return v;
            }
            case Expr::Kind::Unary: {
                const ScriptValue a = Eval(expr->children[0], scope);
                if (expr->text == "-") return ScriptValue::Num(-a.AsNumber());
                return ScriptValue::Bool(!a.AsBool());
            }
            case Expr::Kind::Binary: return EvalBinary(*expr, scope);
            case Expr::Kind::Assign: return EvalAssign(*expr, scope);
            case Expr::Kind::Member: {
                const ScriptValue base = Eval(expr->children[0], scope);
                if (const ScriptValue* m = base.Get(expr->text)) return *m;
                // Méthode d'objet exposée par le moteur ? On renvoie une valeur
                // « native liée » que EvalCall sait résoudre.
                ScriptValue bound = ScriptValue::Native("method:" + expr->text);
                bound.Set("__self", base);
                return bound;
            }
            case Expr::Kind::Index: {
                const ScriptValue base = Eval(expr->children[0], scope);
                const ScriptValue key = Eval(expr->children[1], scope);
                if (ScriptValue copy = base; true) {
                    if (ScriptValue* p = copy.Index(key)) return *p;
                }
                return ScriptValue::Nil();
            }
            case Expr::Kind::Function: {
                const std::string lambda = "lambda#" + std::to_string(m_state.functions.size());
                DeclareFunction(lambda, expr->params, expr->body, scope);
                return scope.vars[lambda];
            }
            case Expr::Kind::Call: return EvalCall(*expr, scope);
        }
        return ScriptValue::Nil();
    }

    ScriptValue EvalBinary(Expr& e, Scope& scope) {
        const std::string& op = e.text;
        if (op == "&&") {
            if (!Eval(e.children[0], scope).AsBool()) return ScriptValue::Bool(false);
            return ScriptValue::Bool(Eval(e.children[1], scope).AsBool());
        }
        if (op == "||") {
            if (Eval(e.children[0], scope).AsBool()) return ScriptValue::Bool(true);
            return ScriptValue::Bool(Eval(e.children[1], scope).AsBool());
        }
        const ScriptValue a = Eval(e.children[0], scope);
        const ScriptValue b = Eval(e.children[1], scope);

        const bool aStr = a.type == ScriptValue::Type::String;
        const bool bStr = b.type == ScriptValue::Type::String;
        if (op == "==") {
            if (aStr || bStr) return ScriptValue::Bool(a.AsString() == b.AsString());
            if (a.IsNil() || b.IsNil()) return ScriptValue::Bool(a.IsNil() && b.IsNil());
            return ScriptValue::Bool(std::fabs(a.AsNumber() - b.AsNumber()) < 1e-9);
        }
        if (op == "!=") {
            if (aStr || bStr) return ScriptValue::Bool(a.AsString() != b.AsString());
            if (a.IsNil() || b.IsNil()) return ScriptValue::Bool(!(a.IsNil() && b.IsNil()));
            return ScriptValue::Bool(std::fabs(a.AsNumber() - b.AsNumber()) >= 1e-9);
        }
        if (op == "+") {
            if (aStr || bStr) return ScriptValue::Str(a.AsString() + b.AsString());
            return ScriptValue::Num(a.AsNumber() + b.AsNumber());
        }
        if (op == "-") return ScriptValue::Num(a.AsNumber() - b.AsNumber());
        if (op == "*") return ScriptValue::Num(a.AsNumber() * b.AsNumber());
        if (op == "/") {
            const double d = b.AsNumber();
            if (std::fabs(d) < 1e-12) return ScriptValue::Num(0.0);
            return ScriptValue::Num(a.AsNumber() / d);
        }
        if (op == "%") {
            const double d = b.AsNumber();
            if (std::fabs(d) < 1e-12) return ScriptValue::Num(0.0);
            return ScriptValue::Num(std::fmod(a.AsNumber(), d));
        }
        if (op == "<") return ScriptValue::Bool(a.AsNumber() < b.AsNumber());
        if (op == "<=") return ScriptValue::Bool(a.AsNumber() <= b.AsNumber());
        if (op == ">") return ScriptValue::Bool(a.AsNumber() > b.AsNumber());
        if (op == ">=") return ScriptValue::Bool(a.AsNumber() >= b.AsNumber());
        return ScriptValue::Nil();
    }

    // Écrit une valeur dans une cible (identifiant, membre ou index).
    void Store(Expr& target, ScriptValue value, Scope& scope) {
        if (target.kind == Expr::Kind::Ident) {
            if (ScriptValue* v = Lookup(target.text, scope)) { *v = std::move(value); return; }
            m_state.global.vars[target.text] = std::move(value);
            return;
        }
        if (target.kind == Expr::Kind::Member) {
            ScriptValue* base = RootRef(target.children[0], scope);
            if (!base) Fail("membre assigné sur une valeur temporaire");
            base->Set(target.text, std::move(value));
            return;
        }
        if (target.kind == Expr::Kind::Index) {
            ScriptValue* base = RootRef(target.children[0], scope);
            if (!base) Fail("index assigné sur une valeur temporaire");
            const ScriptValue key = Eval(target.children[1], scope);
            if (base->type == ScriptValue::Type::Array && key.type == ScriptValue::Type::Number) {
                const auto i = static_cast<std::size_t>(std::max(0.0, key.number));
                while (base->array.size() <= i) base->array.push_back(ScriptValue::Nil());
                base->array[i] = std::move(value);
                return;
            }
            base->Set(key.AsString(), std::move(value));
            return;
        }
        Fail("cible d'assignation invalide");
    }

    // Référence vers la variable racine d'une expression `a`, `a.b`, `a[i].b`.
    ScriptValue* RootRef(const ExprPtr& e, Scope& scope) {
        if (e->kind == Expr::Kind::Ident) return Lookup(e->text, scope);
        if (e->kind == Expr::Kind::Member) {
            ScriptValue* base = RootRef(e->children[0], scope);
            if (!base) return nullptr;
            if (ScriptValue* m = base->Index(ScriptValue::Str(e->text))) return m;
            base->Set(e->text, ScriptValue::Nil());
            return base->Index(ScriptValue::Str(e->text));
        }
        if (e->kind == Expr::Kind::Index) {
            ScriptValue* base = RootRef(e->children[0], scope);
            if (!base) return nullptr;
            const ScriptValue key = Eval(e->children[1], scope);
            if (ScriptValue* m = base->Index(key)) return m;
            if (base->type != ScriptValue::Type::Array) {
                base->Set(key.AsString(), ScriptValue::Nil());
                return base->Index(key);
            }
            return nullptr;
        }
        return nullptr;
    }

    ScriptValue EvalAssign(Expr& e, Scope& scope) {
        ScriptValue value = Eval(e.children[1], scope);
        Store(*e.children[0], value, scope);
        return value;
    }

    ScriptValue CallValue(const ScriptValue& fn, std::vector<ScriptValue> args) {
        if (fn.type == ScriptValue::Type::Native) {
            for (auto& [name, native] : m_natives)
                if (name == fn.text) return native(m_engine, m_ctx, args);
            return ScriptValue::Nil();
        }
        if (fn.type == ScriptValue::Type::Function) {
            if (!fn.text.empty() && fn.text.compare(0, 7, "method:") == 0) return ScriptValue::Nil();
            auto it = m_state.functionByName.find(fn.text);
            if (it == m_state.functionByName.end()) return ScriptValue::Nil();
            return CallFunction(*m_state.functions[it->second], args);
        }
        return ScriptValue::Nil();
    }

    ScriptValue CallFunction(FunctionDef& def, std::vector<ScriptValue>& args) {
        if (++m_callDepth > 64) Fail("récursion trop profonde");
        Scope call;
        call.parent = &m_state.global;
        for (std::size_t i = 0; i < def.params.size(); ++i)
            call.vars[def.params[i]] = i < args.size() ? args[i] : ScriptValue::Nil();
        const Flow f = ExecBlock(def.body, call);
        --m_callDepth;
        if (f == Flow::Return) return m_returnValue;
        return ScriptValue::Nil();
    }

    ScriptValue EvalCall(Expr& e, Scope& scope) {
        std::vector<ScriptValue> args;
        for (std::size_t i = 1; i < e.children.size(); ++i) args.push_back(Eval(e.children[i], scope));

        Expr& callee = *e.children[0];
        // obj.method(args) : on cherche un natif nommé "method:<nom>" et on passe
        // l'objet en premier argument.
        if (callee.kind == Expr::Kind::Member) {
            const ScriptValue base = Eval(callee.children[0], scope);
            const std::string method = "method:" + callee.text;
            for (auto& [name, native] : m_natives) {
                if (name == method) {
                    std::vector<ScriptValue> all;
                    all.reserve(args.size() + 1);
                    all.push_back(base);
                    all.insert(all.end(), args.begin(), args.end());
                    return native(m_engine, m_ctx, all);
                }
            }
            if (const ScriptValue* m = base.Get(callee.text)) return CallValue(*m, std::move(args));
            return ScriptValue::Nil();
        }
        const ScriptValue fn = Eval(e.children[0], scope);
        return CallValue(fn, std::move(args));
    }
};

const ScriptValue Interpreter::kNativeMarker = ScriptValue::Native("");

// ---------------------------------------------------------------------------
// Compilation
// ---------------------------------------------------------------------------
std::shared_ptr<ScriptProgram> Compile(const std::string& source, const std::string& name) {
    auto program = std::make_shared<ScriptProgram>();
    program->sourceName = name;
    program->impl = std::make_shared<ProgramImpl>();

    std::vector<ScriptEngine::Diagnostic> diag;
    Lexer lexer(source, diag);
    std::vector<Token> tokens = lexer.Run();
    if (!diag.empty()) {
        program->diagnostics = diag;
        return program;
    }
    Parser parser(std::move(tokens), diag);
    program->impl->statements = parser.ParseProgram();
    program->diagnostics = diag;
    return program;
}

// ---------------------------------------------------------------------------
// Fonctions natives
// ---------------------------------------------------------------------------
ScriptValue NativeMath(std::vector<ScriptValue>& args, const std::string& fn) {
    auto arg = [&](std::size_t i) { return i < args.size() ? args[i].AsNumber() : 0.0; };
    if (fn == "sin") return ScriptValue::Num(std::sin(arg(0)));
    if (fn == "cos") return ScriptValue::Num(std::cos(arg(0)));
    if (fn == "tan") return ScriptValue::Num(std::tan(arg(0)));
    if (fn == "sqrt") return ScriptValue::Num(std::sqrt(std::max(0.0, arg(0))));
    if (fn == "abs") return ScriptValue::Num(std::fabs(arg(0)));
    if (fn == "floor") return ScriptValue::Num(std::floor(arg(0)));
    if (fn == "ceil") return ScriptValue::Num(std::ceil(arg(0)));
    if (fn == "round") return ScriptValue::Num(std::round(arg(0)));
    if (fn == "pow") return ScriptValue::Num(std::pow(arg(0), arg(1)));
    if (fn == "min") return ScriptValue::Num(std::min(arg(0), arg(1)));
    if (fn == "max") return ScriptValue::Num(std::max(arg(0), arg(1)));
    if (fn == "atan2") return ScriptValue::Num(std::atan2(arg(0), arg(1)));
    if (fn == "clamp") return ScriptValue::Num(std::min(std::max(arg(0), arg(1)), arg(2)));
    if (fn == "lerp") return ScriptValue::Num(arg(0) + (arg(1) - arg(0)) * arg(2));
    if (fn == "random") {
        static thread_local std::uint32_t state = 0x2545F491u;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return ScriptValue::Num(static_cast<double>(state) / 4294967296.0);
    }
    return ScriptValue::Nil();
}

} // namespace

// ---------------------------------------------------------------------------
// ScriptEngine
// ---------------------------------------------------------------------------
struct ScriptEngineState {
    std::unordered_map<EntityId, ScriptState> states;
};

ScriptEngine::ScriptEngine() = default;
ScriptEngine::~ScriptEngine() = default;

bool ScriptEngine::Initialize() {
    if (m_initialized) return true;
    m_impl = std::make_unique<ScriptEngineState>();
    m_initialized = true;
    m_diagnostics.clear();
    m_lastError.clear();


    // --- sortie console -------------------------------------------------------
    RegisterNative("print", [](ScriptEngine&, ScriptContext&, std::vector<ScriptValue>& args) {
        std::string line;
        for (std::size_t i = 0; i < args.size(); ++i) {
            if (i) line += ' ';
            line += args[i].AsString();
        }
        Logger::Info("[script] " + line);
        return ScriptValue::Nil();
    });

    // --- mathématiques -------------------------------------------------------
    static const char* kMathFns[] = {"sin",  "cos",  "tan",   "sqrt",  "abs",  "floor",
                                     "ceil", "round", "pow",  "min",   "max",  "atan2",
                                     "clamp", "lerp", "random"};
    for (const char* fn : kMathFns) {
        const std::string name = fn;
        RegisterNative(name, [name](ScriptEngine&, ScriptContext&,
                                    std::vector<ScriptValue>& args) {
            return NativeMath(args, name);
        });
    }

    // --- temps --------------------------------------------------------------
    RegisterNative("deltaTime", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        return ScriptValue::Num(ctx.dt);
    });
    RegisterNative("elapsedTime", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        return ScriptValue::Num(ctx.time);
    });
    RegisterNative("frameCount", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        return ScriptValue::Num(static_cast<double>(ctx.frame));
    });

    // --- transform de l'entité courante -------------------------------------
    RegisterNative("position", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        if (!ctx.world) return ScriptValue::Nil();
        const Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        ScriptValue v;
        v.type = ScriptValue::Type::Object;
        v.Set("x", ScriptValue::Num(t->position.x));
        v.Set("y", ScriptValue::Num(t->position.y));
        v.Set("z", ScriptValue::Num(t->position.z));
        return v;
    });
    RegisterNative("setPosition", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        t->position = {static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 0.0),
                       static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 0.0),
                       static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 0.0)};
        return ScriptValue::Nil();
    });
    RegisterNative("move", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        t->position.x += static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 0.0);
        t->position.y += static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 0.0);
        t->position.z += static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 0.0);
        return ScriptValue::Nil();
    });
    RegisterNative("rotation", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        if (!ctx.world) return ScriptValue::Nil();
        const Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        ScriptValue v;
        v.type = ScriptValue::Type::Object;
        v.Set("x", ScriptValue::Num(t->rotation.x));
        v.Set("y", ScriptValue::Num(t->rotation.y));
        v.Set("z", ScriptValue::Num(t->rotation.z));
        return v;
    });
    RegisterNative("setRotation", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        t->rotation = {static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 0.0),
                       static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 0.0),
                       static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 0.0)};
        return ScriptValue::Nil();
    });
    RegisterNative("rotate", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        t->rotation.x += static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 0.0);
        t->rotation.y += static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 0.0);
        t->rotation.z += static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 0.0);
        return ScriptValue::Nil();
    });
    RegisterNative("scale", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        if (!ctx.world) return ScriptValue::Nil();
        const Transform* t = ctx.world->Get<Transform>(ctx.self);
        return t ? ScriptValue::Num(t->scale.x) : ScriptValue::Nil();
    });
    RegisterNative("setScale", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        Transform* t = ctx.world->Get<Transform>(ctx.self);
        if (!t) return ScriptValue::Nil();
        t->scale = {static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 1.0),
                    static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 1.0),
                    static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 1.0)};
        return ScriptValue::Nil();
    });

    // --- entrées -------------------------------------------------------------
    RegisterNative("isKeyDown", [](ScriptEngine& engine, ScriptContext&,
                                   std::vector<ScriptValue>& a) {
        if (!engine.m_keyProvider) return ScriptValue::Bool(false);
        return ScriptValue::Bool(engine.m_keyProvider(static_cast<int>(a.empty() ? 0 : a[0].AsNumber())));
    });

    // --- physique : raycast --------------------------------------------------
    RegisterNative("raycast", [](ScriptEngine& engine, ScriptContext& ctx,
                                 std::vector<ScriptValue>& a) {
        PhysicsWorld* physics = ctx.physics ? ctx.physics : engine.m_physics;
        if (!physics || !ctx.world || a.size() < 6) return ScriptValue::Nil();
        Ray ray;
        ray.origin = {static_cast<float>(a[0].AsNumber()), static_cast<float>(a[1].AsNumber()),
                      static_cast<float>(a[2].AsNumber())};
        ray.direction = Normalized(Vec3{static_cast<float>(a[3].AsNumber()),
                                        static_cast<float>(a[4].AsNumber()),
                                        static_cast<float>(a[5].AsNumber())});
        const float maxDistance = a.size() > 6 ? static_cast<float>(a[6].AsNumber()) : 1000.0f;
        RaycastHit hit;
        if (!physics->Raycast(*ctx.world, ray, maxDistance, hit, ctx.self)) return ScriptValue::Nil();
        ScriptValue v;
        v.type = ScriptValue::Type::Object;
        v.Set("entity", ScriptValue::Num(static_cast<double>(hit.entity.index)));
        v.Set("distance", ScriptValue::Num(hit.distance));
        v.Set("x", ScriptValue::Num(hit.point.x));
        v.Set("y", ScriptValue::Num(hit.point.y));
        v.Set("z", ScriptValue::Num(hit.point.z));
        v.Set("nx", ScriptValue::Num(hit.normal.x));
        v.Set("ny", ScriptValue::Num(hit.normal.y));
        v.Set("nz", ScriptValue::Num(hit.normal.z));
        return v;
    });

    // --- physique : vitesse --------------------------------------------------
    RegisterNative("velocity", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        if (!ctx.world) return ScriptValue::Nil();
        const RigidBody* rb = ctx.world->Get<RigidBody>(ctx.self);
        if (!rb) return ScriptValue::Nil();
        ScriptValue v;
        v.type = ScriptValue::Type::Object;
        v.Set("x", ScriptValue::Num(rb->velocity.x));
        v.Set("y", ScriptValue::Num(rb->velocity.y));
        v.Set("z", ScriptValue::Num(rb->velocity.z));
        return v;
    });
    RegisterNative("setVelocity", [](ScriptEngine&, ScriptContext& ctx,
                                     std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        RigidBody* rb = ctx.world->Get<RigidBody>(ctx.self);
        if (!rb) return ScriptValue::Nil();
        rb->velocity = {static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 0.0),
                        static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 0.0),
                        static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 0.0)};
        return ScriptValue::Nil();
    });
    RegisterNative("addForce", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world) return ScriptValue::Nil();
        RigidBody* rb = ctx.world->Get<RigidBody>(ctx.self);
        if (!rb || rb->isStatic) return ScriptValue::Nil();
        const float m = rb->mass > 0.0f ? rb->mass : 1.0f;
        const float inv = static_cast<float>(ctx.dt > 0.0 ? 1.0 / ctx.dt : 0.0);
        rb->velocity.x += static_cast<float>(a.size() > 0 ? a[0].AsNumber() : 0.0) / m * inv;
        rb->velocity.y += static_cast<float>(a.size() > 1 ? a[1].AsNumber() : 0.0) / m * inv;
        rb->velocity.z += static_cast<float>(a.size() > 2 ? a[2].AsNumber() : 0.0) / m * inv;
        return ScriptValue::Nil();
    });
    RegisterNative("inContact", [](ScriptEngine& engine, ScriptContext& ctx,
                                   std::vector<ScriptValue>& a) {
        PhysicsWorld* physics = ctx.physics ? ctx.physics : engine.m_physics;
        if (!physics || !ctx.world || a.empty()) return ScriptValue::Bool(false);
        const EntityId other{a.empty() ? 0u : static_cast<std::uint32_t>(a[0].AsNumber()), 0u};
        // On compare uniquement l'indice : les scripts ne manipulent que ça.
        for (const CollisionPair& p : physics->Collisions()) {
            const bool selfA = p.a.index == ctx.self.index, selfB = p.b.index == ctx.self.index;
            if (!selfA && !selfB) continue;
            const std::uint32_t otherIndex = selfA ? p.b.index : p.a.index;
            if (otherIndex == other.index) return ScriptValue::Bool(true);
        }
        return ScriptValue::Bool(false);
    });

    // --- divers --------------------------------------------------------------
    RegisterNative("entityId", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>&) {
        return ScriptValue::Num(static_cast<double>(ctx.self.index));
    });
    RegisterNative("hasComponent", [](ScriptEngine&, ScriptContext& ctx, std::vector<ScriptValue>& a) {
        if (!ctx.world || a.empty()) return ScriptValue::Bool(false);
        const std::string name = a[0].AsString();
        if (name == "Transform") return ScriptValue::Bool(ctx.world->Has<Transform>(ctx.self));
        if (name == "Light") return ScriptValue::Bool(ctx.world->Has<LightComponent>(ctx.self));
        if (name == "Camera") return ScriptValue::Bool(ctx.world->Has<CameraComponent>(ctx.self));
        if (name == "RigidBody") return ScriptValue::Bool(ctx.world->Has<RigidBody>(ctx.self));
        if (name == "BoxCollider") return ScriptValue::Bool(ctx.world->Has<BoxCollider>(ctx.self));
        if (name == "SphereCollider") return ScriptValue::Bool(ctx.world->Has<SphereCollider>(ctx.self));
        return ScriptValue::Bool(false);
    });

    Logger::Info("ScriptEngine : prêt (ZenScript, " + std::to_string(m_natives.size()) + " natifs)");
    return true;
}

void ScriptEngine::Shutdown() {
    m_instances.clear();
    m_natives.clear();
    if (m_impl) m_impl->states.clear();
    m_impl.reset();
    m_initialized = false;
}

void ScriptEngine::RegisterNative(const std::string& name, NativeFn fn) {
    for (auto& [n, f] : m_natives) {
        if (n == name) { f = std::move(fn); return; }
    }
    m_natives.emplace_back(name, std::move(fn));
}

bool ScriptEngine::CompileCheck(const std::string& source) {
    m_diagnostics.clear();
    auto program = Compile(source, "<check>");
    m_diagnostics = program->diagnostics;
    return m_diagnostics.empty();
}

bool ScriptEngine::AttachProgram(World& world, EntityId entity, const std::string& source,
                                 const std::string& debugName) {
    if (!m_initialized) Initialize();
    if (!world.IsAlive(entity)) {
        m_lastError = "entité inexistante";
        return false;
    }
    m_diagnostics.clear();
    auto program = Compile(source, debugName);
    if (!program->diagnostics.empty()) {
        m_diagnostics = program->diagnostics;
        m_lastError = program->diagnostics.front().message + " (ligne " +
                      std::to_string(program->diagnostics.front().line) + ")";
        return false;
    }
    if (!world.Has<ScriptComponent>(entity)) {
        ScriptComponent fresh;
        fresh.scriptPath = debugName;
        fresh.className = "script";
        world.Add(entity, fresh);
    } else if (ScriptComponent* comp = world.Get<ScriptComponent>(entity)) {
        comp->scriptPath = debugName;
    }

    ScriptInstance inst;
    inst.entity = entity;
    inst.path = debugName;
    inst.source = source;
    inst.program = std::move(program);
    m_instances.push_back(std::move(inst));
    return true;
}

bool ScriptEngine::Attach(World& world, EntityId entity, const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        m_lastError = "script introuvable : " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return AttachSource(world, entity, ss.str(), path);
}

bool ScriptEngine::AttachSource(World& world, EntityId entity, const std::string& source,
                                const std::string& debugName) {
    return AttachProgram(world, entity, source, debugName);
}

// Construit (ou récupère) l'état persistant d'une instance.
static ScriptState& StateOf(ScriptEngineState* impl, EntityId id) {
    return impl->states[id];
}

void ScriptEngine::StartAll(World& world, double time, std::uint64_t frame) {
    if (!m_initialized) Initialize();
    if (!m_impl) m_impl = std::make_unique<ScriptEngineState>();
    ScriptContext ctx;
    ctx.world = &world;
    ctx.time = time;
    ctx.frame = frame;
    for (ScriptInstance& inst : m_instances) {
        if (!inst.running || inst.error) continue;
        if (StateOf(m_impl.get(), inst.entity).initialized) continue;
        ctx.self = inst.entity;
        try {
            ScriptState& state = StateOf(m_impl.get(), inst.entity);
            Interpreter interp(*this, ctx, m_natives, state);
            interp.Initialize(inst.program->impl->statements);
            ScriptValue out;
            inst.startCalled = true;
            if (interp.CallScriptFunction("start", {}, out)) {
                // start() exécuté.
            }
        } catch (const std::exception& e) {
            inst.error = true;
            inst.lastError = e.what();
            m_lastError = inst.lastError;
            Logger::Error("script " + inst.path + " (start) : " + inst.lastError);
        }
    }
}

void ScriptEngine::DispatchCollisions(World& world, const std::vector<CollisionEvent>& events,
                                      PhysicsWorld* physics) {
    if (!m_initialized) Initialize();
    if (!m_impl) m_impl = std::make_unique<ScriptEngineState>();
    if (events.empty()) return;

    ScriptContext ctx;
    ctx.world = &world;
    ctx.events = &events;
    ctx.physics = physics ? physics : m_physics;

    for (ScriptInstance& inst : m_instances) {
        if (!inst.running || inst.error) continue;
        ctx.self = inst.entity;
        // Seuls les événements concernant cette entité sont transmis.
        std::vector<CollisionEvent> relevant;
        for (const CollisionEvent& ev : events) {
            if (ev.a.index == inst.entity.index || ev.b.index == inst.entity.index)
                relevant.push_back(ev);
        }
        if (relevant.empty()) continue;
        ctx.events = &relevant;
        try {
            ScriptState& state = StateOf(m_impl.get(), inst.entity);
            Interpreter interp(*this, ctx, m_natives, state);
            for (const CollisionEvent& ev : relevant) {
                const char* fn = ev.phase == CollisionPhase::Enter ? "onCollisionEnter"
                               : ev.phase == CollisionPhase::Stay ? "onCollisionStay"
                                                                  : "onCollisionExit";
                ScriptValue info;
                info.type = ScriptValue::Type::Object;
                const EntityId other = ev.a.index == inst.entity.index ? ev.b : ev.a;
                info.Set("other", ScriptValue::Num(static_cast<double>(other.index)));
                info.Set("trigger", ScriptValue::Bool(ev.trigger));
                info.Set("x", ScriptValue::Num(ev.point.x));
                info.Set("y", ScriptValue::Num(ev.point.y));
                info.Set("z", ScriptValue::Num(ev.point.z));
                info.Set("nx", ScriptValue::Num(ev.normal.x));
                info.Set("ny", ScriptValue::Num(ev.normal.y));
                info.Set("nz", ScriptValue::Num(ev.normal.z));
                info.Set("penetration", ScriptValue::Num(ev.penetration));
                info.Set("speed", ScriptValue::Num(ev.relativeSpeed));
                ScriptValue out;
                interp.CallScriptFunction(fn, {info}, out);
            }
        } catch (const std::exception& e) {
            inst.error = true;
            inst.lastError = e.what();
            m_lastError = inst.lastError;
            Logger::Error("script " + inst.path + " (collision) : " + inst.lastError);
        }
    }
}

void ScriptEngine::UpdateAll(World& world, double dt, double time, std::uint64_t frame) {
    if (!m_initialized) Initialize();
    if (!m_impl) m_impl = std::make_unique<ScriptEngineState>();
    ScriptContext ctx;
    ctx.world = &world;
    ctx.dt = dt;
    ctx.time = time;
    ctx.frame = frame;
    ctx.physics = m_physics;
    for (ScriptInstance& inst : m_instances) {
        if (!inst.running || inst.error) continue;
        ctx.self = inst.entity;
        try {
            ScriptState& state = StateOf(m_impl.get(), inst.entity);
            Interpreter interp(*this, ctx, m_natives, state);
            if (!state.initialized) {
                interp.Initialize(inst.program->impl->statements);
                ScriptValue out;
                inst.startCalled = true;
                interp.CallScriptFunction("start", {}, out);
            }
            ScriptValue out;
            interp.CallScriptFunction("update", {ScriptValue::Num(dt)}, out);
        } catch (const std::exception& e) {
            inst.error = true;
            inst.lastError = e.what();
            m_lastError = inst.lastError;
            Logger::Error("script " + inst.path + " : " + inst.lastError);
        }
    }
}

std::size_t ScriptEngine::ErrorCount() const noexcept {
    std::size_t n = 0;
    for (const ScriptInstance& i : m_instances)
        if (i.error) ++n;
    return n;
}

ScriptValue ScriptEngine::Evaluate(const std::string& expression, World* world, EntityId self,
                                  PhysicsWorld* physics) {
    if (!m_initialized) Initialize();
    auto program = Compile(expression, "<eval>");
    if (!program->diagnostics.empty()) {
        m_lastError = program->diagnostics.front().message;
        return ScriptValue::Nil();
    }
    ScriptContext ctx;
    ctx.world = world;
    ctx.self = self;
    ctx.physics = physics ? physics : m_physics;
    ScriptState temp;
    try {
        Interpreter interp(*this, ctx, m_natives, temp);
        ScriptValue last;
        for (const StmtPtr& s : program->impl->statements) {
            if (s->kind == Stmt::Kind::Expr) {
                last = interp.EvalRoot(s->expr);
            } else {
                interp.Initialize({s});
            }
        }
        return last;
    } catch (const std::exception& e) {
        m_lastError = e.what();
        return ScriptValue::Nil();
    }
}

} // namespace zenigh
