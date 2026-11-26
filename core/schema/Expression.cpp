#include "core/schema/Expression.h"

#include <cctype>
#include <cmath>
#include <optional>

namespace grimoire {

struct ExprNode {
    enum class Kind {
        Number,
        Dice,
        DiceOf,
        Variable,
        Unary,
        Binary,
        Call,
    };
    Kind kind = Kind::Number;
    double number = 0;                       // Number
    int count = 1, sides = 0;                // Dice; DiceOf keeps its count as args[0]
    std::string name;                        // Variable, Call
    char op = 0;                             // Unary, Binary
    std::vector<std::shared_ptr<const ExprNode>> args;   // operands, or call arguments
};

namespace {

using NodePtr = std::shared_ptr<const ExprNode>;

struct Parser {
    const std::string& s;
    size_t i = 0;
    int depth = 0;
    std::string error;
    size_t errorAt = 0;

    bool fail(const std::string& message) {
        if (error.empty()) {
            error = message;
            errorAt = i;
        }
        return false;
    }
    void skip() {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    }
    bool done() {
        skip();
        return i >= s.size();
    }
    char peek() {
        skip();
        return i < s.size() ? s[i] : '\0';
    }

    static bool identStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
    static bool identPart(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

    NodePtr expr() {
        if (++depth > Expression::kMaxDepth) {
            fail("the expression is nested too deeply");
            return nullptr;
        }
        NodePtr left = term();
        while (left) {
            const char c = peek();
            if (c != '+' && c != '-') break;
            ++i;
            NodePtr right = term();
            if (!right) return nullptr;
            auto node = std::make_shared<ExprNode>();
            node->kind = ExprNode::Kind::Binary;
            node->op = c;
            node->args = {left, right};
            left = node;
        }
        --depth;
        return left;
    }

    NodePtr term() {
        NodePtr left = unary();
        while (left) {
            const char c = peek();
            if (c != '*' && c != '/') break;
            ++i;
            NodePtr right = unary();
            if (!right) return nullptr;
            auto node = std::make_shared<ExprNode>();
            node->kind = ExprNode::Kind::Binary;
            node->op = c;
            node->args = {left, right};
            left = node;
        }
        return left;
    }

    NodePtr unary() {
        if (peek() == '-') {
            ++i;
            if (++depth > Expression::kMaxDepth) {
                fail("the expression is nested too deeply");
                return nullptr;
            }
            NodePtr operand = unary();
            --depth;
            if (!operand) return nullptr;
            auto node = std::make_shared<ExprNode>();
            node->kind = ExprNode::Kind::Unary;
            node->op = '-';
            node->args = {operand};
            return node;
        }
        return primary();
    }

    NodePtr primary() {
        const char c = peek();
        if (c == '\0') {
            fail("the expression ends where a value was expected");
            return nullptr;
        }
        if (c == '(') {
            ++i;
            NodePtr inner = expr();
            if (!inner) return nullptr;
            if (peek() != ')') {
                fail("a closing ) is missing");
                return nullptr;
            }
            ++i;
            // (level)d6: a parenthesised count straight in front of a die
            if (i + 1 < s.size() && (s[i] == 'd' || s[i] == 'D') && std::isdigit(static_cast<unsigned char>(s[i + 1]))) {
                ++i;
                const size_t sidesAt = i;
                while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
                if (i < s.size() && identPart(s[i])) {
                    fail("a dice term is written like (level)d6");
                    return nullptr;
                }
                const int sides = std::stoi(s.substr(sidesAt, i - sidesAt));
                if (sides < 1 || sides > 1000) {
                    fail("a die needs between 1 and 1000 sides");
                    return nullptr;
                }
                auto node = std::make_shared<ExprNode>();
                node->kind = ExprNode::Kind::DiceOf;
                node->sides = sides;
                node->args = {inner};
                return node;
            }
            return inner;
        }
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') return numberOrDice();
        if (identStart(c)) return identOrCall();
        fail(std::string("unexpected '") + c + "'");
        return nullptr;
    }

    NodePtr numberOrDice() {
        const size_t start = i;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
        // 2d6: digits, a d, digits
        if (i < s.size() && (s[i] == 'd' || s[i] == 'D') && i + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1])) && i > start) {
            const int count = std::stoi(s.substr(start, i - start));
            ++i;
            const size_t sidesAt = i;
            while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
            if (i < s.size() && identPart(s[i])) {
                fail("a dice term is written like 2d6");
                return nullptr;
            }
            return dice(count, std::stoi(s.substr(sidesAt, i - sidesAt)));
        }
        if (i < s.size() && s[i] == '.') {
            ++i;
            while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
        }
        if (i < s.size() && identPart(s[i])) {
            fail("a number cannot run into letters");
            return nullptr;
        }
        const std::string text = s.substr(start, i - start);
        if (text == ".") {
            fail("a lone . is not a number");
            return nullptr;
        }
        auto node = std::make_shared<ExprNode>();
        node->kind = ExprNode::Kind::Number;
        node->number = std::stod(text);
        return node;
    }

    NodePtr dice(int count, int sides) {
        if (count < 1 || count > 1000) {
            fail("a dice term needs between 1 and 1000 dice");
            return nullptr;
        }
        if (sides < 1 || sides > 1000) {
            fail("a die needs between 1 and 1000 sides");
            return nullptr;
        }
        auto node = std::make_shared<ExprNode>();
        node->kind = ExprNode::Kind::Dice;
        node->count = count;
        node->sides = sides;
        return node;
    }

    NodePtr identOrCall() {
        const size_t start = i;
        // d8 on its own is a die, not a name
        if ((s[i] == 'd' || s[i] == 'D') && i + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1]))) {
            size_t j = i + 1;
            while (j < s.size() && std::isdigit(static_cast<unsigned char>(s[j]))) ++j;
            if (j >= s.size() || !identPart(s[j])) {
                const int sides = std::stoi(s.substr(i + 1, j - i - 1));
                i = j;
                return dice(1, sides);
            }
        }
        while (i < s.size() && (identPart(s[i]) || (s[i] == '.' && i + 1 < s.size() && identStart(s[i + 1])))) ++i;
        const std::string name = s.substr(start, i - start);
        if (peek() != '(') {
            auto node = std::make_shared<ExprNode>();
            node->kind = ExprNode::Kind::Variable;
            node->name = name;
            return node;
        }
        ++i;
        auto node = std::make_shared<ExprNode>();
        node->kind = ExprNode::Kind::Call;
        node->name = name;
        if (peek() == ')') {
            ++i;
            return node;
        }
        while (true) {
            NodePtr arg = expr();
            if (!arg) return nullptr;
            node->args.push_back(arg);
            const char c = peek();
            if (c == ',') {
                ++i;
                continue;
            }
            if (c == ')') {
                ++i;
                break;
            }
            fail("a , or a closing ) was expected");
            return nullptr;
        }
        return node;
    }
};

std::string numberText(double n) {
    if (std::isfinite(n) && n == std::floor(n) && std::fabs(n) < 1e15) return std::to_string(static_cast<long long>(n));
    std::string t = std::to_string(n);
    while (!t.empty() && t.back() == '0') t.pop_back();
    if (!t.empty() && t.back() == '.') t.pop_back();
    return t;
}

int precedence(const ExprNode& n) {
    if (n.kind == ExprNode::Kind::Binary) return (n.op == '+' || n.op == '-') ? 1 : 2;
    if (n.kind == ExprNode::Kind::Unary) return 3;
    return 4;
}

std::string write(const ExprNode& n) {
    switch (n.kind) {
    case ExprNode::Kind::Number: return numberText(n.number);
    case ExprNode::Kind::Dice: return (n.count == 1 ? std::string() : std::to_string(n.count)) + "d" + std::to_string(n.sides);
    case ExprNode::Kind::DiceOf: return "(" + write(*n.args[0]) + ")d" + std::to_string(n.sides);
    case ExprNode::Kind::Variable: return n.name;
    case ExprNode::Kind::Unary: {
        const ExprNode& a = *n.args[0];
        return "-" + (precedence(a) < 3 ? "(" + write(a) + ")" : write(a));
    }
    case ExprNode::Kind::Binary: {
        const ExprNode& l = *n.args[0];
        const ExprNode& r = *n.args[1];
        const int p = precedence(n);
            // the right side of - and / keeps its brackets at equal precedence, so a - (b - c) is not read back as a - b - c
        const bool rightTight = n.op == '-' || n.op == '/';
        std::string left = precedence(l) < p ? "(" + write(l) + ")" : write(l);
        std::string right = (precedence(r) < p || (rightTight && precedence(r) == p)) ? "(" + write(r) + ")" : write(r);
        return left + " " + n.op + " " + right;
    }
    case ExprNode::Kind::Call: {
        std::string out = n.name + "(";
        for (size_t k = 0; k < n.args.size(); ++k) out += (k ? ", " : "") + write(*n.args[k]);
        return out + ")";
    }
    }
    return std::string();
}

void collectVariables(const ExprNode& n, std::set<std::string>& into) {
    if (n.kind == ExprNode::Kind::Variable) into.insert(n.name);
    for (const auto& a : n.args) collectVariables(*a, into);
}

bool containsDice(const ExprNode& n) {
    if (n.kind == ExprNode::Kind::Dice || n.kind == ExprNode::Kind::DiceOf) return true;
    for (const auto& a : n.args)
        if (containsDice(*a)) return true;
    return false;
}

// The value of a subtree that holds no variables and no dice, or nothing.
std::optional<double> constantOf(const ExprNode& n) {
    switch (n.kind) {
    case ExprNode::Kind::Number: return n.number;
    case ExprNode::Kind::Dice:
    case ExprNode::Kind::DiceOf:
    case ExprNode::Kind::Variable: return std::nullopt;
    case ExprNode::Kind::Unary: {
        auto a = constantOf(*n.args[0]);
        return a ? std::optional<double>(-*a) : std::nullopt;
    }
    case ExprNode::Kind::Binary: {
        auto a = constantOf(*n.args[0]);
        auto b = constantOf(*n.args[1]);
        if (!a || !b) return std::nullopt;
        if (n.op == '+') return *a + *b;
        if (n.op == '-') return *a - *b;
        if (n.op == '*') return *a * *b;
        return *b == 0 ? std::nullopt : std::optional<double>(*a / *b);
    }
    case ExprNode::Kind::Call: {
        std::vector<double> v;
        for (const auto& a : n.args) {
            auto c = constantOf(*a);
            if (!c) return std::nullopt;
            v.push_back(*c);
        }
        if ((n.name == "floor" || n.name == "ceil") && v.size() == 1) return n.name == "floor" ? std::floor(v[0]) : std::ceil(v[0]);
        if ((n.name == "min" || n.name == "max") && v.size() >= 2) {
            double r = v[0];
            for (double x : v) r = n.name == "min" ? std::min(r, x) : std::max(r, x);
            return r;
        }
        return std::nullopt;
    }
    }
    return std::nullopt;
}

void checkNode(const ExprNode& n, const std::set<std::string>* known, bool allowDice, ValidationReport& report) {
    auto problem = [&](const std::string& message) {
        report.push_back(makeIssue(Severity::Error, ValidationCategory::Semantic, ErrorCode::InvalidSchema, message));
    };
    if (n.kind == ExprNode::Kind::Variable && known && !known->count(n.name)) problem("unknown variable '" + n.name + "'");
    if ((n.kind == ExprNode::Kind::Dice || n.kind == ExprNode::Kind::DiceOf) && !allowDice) problem("dice are not allowed here (" + write(n) + ")");
    if (n.kind == ExprNode::Kind::DiceOf && containsDice(*n.args[0])) problem("the number of dice cannot itself be rolled (" + write(n) + ")");
    if (n.kind == ExprNode::Kind::Binary && n.op == '/') {
        auto divisor = constantOf(*n.args[1]);
        if (divisor && *divisor == 0) problem("division by zero");
    }
    if (n.kind == ExprNode::Kind::Call) {
        if (n.name == "floor" || n.name == "ceil") {
            if (n.args.size() != 1) problem("'" + n.name + "' takes exactly 1 argument");
        } else if (n.name == "min" || n.name == "max") {
            if (n.args.size() < 2) problem("'" + n.name + "' takes at least 2 arguments");
        } else {
            problem("unknown function '" + n.name + "'");
        }
    }
    for (const auto& a : n.args) checkNode(*a, known, allowDice, report);
}

struct Value {
    double flat = 0;
    std::vector<DiceTerm> dice;
};

struct Evaluator {
    const VariableLookup& lookup;
    std::string error;

    bool bad(const std::string& message) {
        if (error.empty()) error = message;
        return false;
    }

    // a number, with no dice in it
    bool pure(const Value& v, const char* what) {
        if (!v.dice.empty()) return bad(std::string("dice can only be added or subtracted, not used in ") + what);
        return true;
    }

    bool eval(const ExprNode& n, Value& out) {
        switch (n.kind) {
        case ExprNode::Kind::Number: out.flat = n.number; return true;
        case ExprNode::Kind::Variable: {
            const auto v = lookup ? lookup(n.name) : std::nullopt;
            if (!v) return bad("unknown variable '" + n.name + "'");
            out.flat = *v;
            return true;
        }
        case ExprNode::Kind::Dice: out.dice.push_back(DiceTerm{n.count, n.sides, 1}); return true;
        case ExprNode::Kind::DiceOf: {
            Value count;
            if (!eval(*n.args[0], count) || !pure(count, "the number of dice")) return false;
            const double c = std::round(count.flat);
            if (!std::isfinite(c) || c < 0 || c > 1000) return bad("the number of dice must be between 0 and 1000 (it came to " + numberText(count.flat) + ")");
            if (c > 0) out.dice.push_back(DiceTerm{static_cast<int>(c), n.sides, 1});
            return true;
        }
        case ExprNode::Kind::Unary: {
            if (!eval(*n.args[0], out)) return false;
            out.flat = -out.flat;
            for (auto& d : out.dice) d.sign = -d.sign;
            return true;
        }
        case ExprNode::Kind::Binary: {
            Value a, b;
            if (!eval(*n.args[0], a) || !eval(*n.args[1], b)) return false;
            if (n.op == '+' || n.op == '-') {
                const int sign = n.op == '+' ? 1 : -1;
                out.flat = a.flat + sign * b.flat;
                out.dice = a.dice;
                for (auto d : b.dice) {
                    d.sign *= sign;
                    out.dice.push_back(d);
                }
                return true;
            }
            if (!pure(a, n.op == '*' ? "a product" : "a quotient") || !pure(b, n.op == '*' ? "a product" : "a quotient")) return false;
            if (n.op == '*') {
                out.flat = a.flat * b.flat;
                return true;
            }
            if (b.flat == 0) return bad("division by zero in " + write(n));
            out.flat = a.flat / b.flat;
            return true;
        }
        case ExprNode::Kind::Call: {
            std::vector<double> v;
            for (const auto& arg : n.args) {
                Value a;
                if (!eval(*arg, a) || !pure(a, "a function")) return false;
                v.push_back(a.flat);
            }
            if ((n.name == "floor" || n.name == "ceil") && v.size() == 1) {
                out.flat = n.name == "floor" ? std::floor(v[0]) : std::ceil(v[0]);
                return true;
            }
            if ((n.name == "min" || n.name == "max") && v.size() >= 2) {
                out.flat = v[0];
                for (double x : v) out.flat = n.name == "min" ? std::min(out.flat, x) : std::max(out.flat, x);
                return true;
            }
            return bad("'" + n.name + "' is not used the way it should be");
        }
        }
        return bad("the expression cannot be computed");
    }
};

} // namespace

std::string FormulaValue::text() const {
    // like terms merged, in the order they first appear
    std::vector<DiceTerm> merged;
    for (const auto& d : dice) {
        bool found = false;
        for (auto& m : merged) {
            if (m.sides == d.sides && m.sign == d.sign) {
                m.count += d.count;
                found = true;
                break;
            }
        }
        if (!found) merged.push_back(d);
    }
    std::string out;
    for (const auto& d : merged) {
        if (d.sign < 0) out += "-";
        else if (!out.empty()) out += "+";
        out += std::to_string(d.count) + "d" + std::to_string(d.sides);
    }
    if (merged.empty()) return numberText(flat);
    if (flat > 0) out += "+" + numberText(flat);
    else if (flat < 0) out += numberText(flat);
    return out;
}

Result<FormulaValue> Expression::evaluate(const VariableLookup& variables) const {
    if (!root_) return fail(ErrorCode::InvalidSchema, "there is no expression");
    Evaluator ev{variables, {}};
    Value v;
    if (!ev.eval(*root_, v)) return fail(ErrorCode::InvalidOperation, ev.error + " (in " + canonical() + ")");
    if (!std::isfinite(v.flat)) return fail(ErrorCode::InvalidOperation, "the result is not a finite number (in " + canonical() + ")");
    FormulaValue out;
    out.flat = v.flat;
    out.dice = std::move(v.dice);
    return out;
}

Result<Expression> Expression::parse(const std::string& text) {
    if (text.size() > kMaxLength) return fail(ErrorCode::InvalidSchema, "the expression is longer than " + std::to_string(kMaxLength) + " characters");
    Parser p{text};
    NodePtr root;
    try {
        root = p.expr();
    } catch (const std::exception&) {
        // a run of digits too long to be a number (std::stoi / std::stod throw); a formula is typed by a person, so this must not end the program
        p.fail("a number is too large");
        root = nullptr;
    }
    if (root && !p.done()) {
        p.fail(std::string("unexpected '") + text[p.i] + "'");
        root = nullptr;
    }
    if (!root) {
        const std::string where = p.error.empty() ? "the expression is not valid" : p.error;
        return fail(ErrorCode::InvalidSchema, where + " (at position " + std::to_string(p.errorAt + 1) + ")");
    }
    Expression e;
    e.root_ = root;
    return e;
}

std::string Expression::canonical() const { return root_ ? write(*root_) : std::string(); }

std::set<std::string> Expression::variables() const {
    std::set<std::string> out;
    if (root_) collectVariables(*root_, out);
    return out;
}

bool Expression::hasDice() const { return root_ && containsDice(*root_); }

ValidationReport Expression::check(const std::set<std::string>* knownVariables, bool allowDice) const {
    ValidationReport report;
    if (root_) checkNode(*root_, knownVariables, allowDice, report);
    return report;
}

} // namespace grimoire
