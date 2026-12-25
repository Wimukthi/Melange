// src/core/sim_c_expr.cpp - reads the expressions of a C program.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

CTreeP CMaker::expression() {
    CTreeP e = assignment();
    while (is(",")) {
        const CToken at = take();
        CTreeP b = value(assignment());
        CTreeP c = node(Is::Comma, b->what, at);
        c->a = std::move(e), c->b = std::move(b);
        e = std::move(c);
    }
    return e;
}

CTreeP CMaker::assignment() {
    CTreeP to = choice();
    if (peek().kind != Kind::Sign) return to;
    if (is("=")) {
        const CToken at = take();
        return set(std::move(to), assignment(), at);
    }
    static const std::map<std::string, COp> ops = { { "+=", COp::Add }, { "-=", COp::Sub }, { "*=", COp::Mul }, { "/=", COp::Div }, { "%=", COp::Mod },
                                                    { "&=", COp::And }, { "|=", COp::Or }, { "^=", COp::Xor }, { "<<=", COp::Shl }, { ">>=", COp::Shr } };
    const auto it = ops.find(peek().text);
    if (it == ops.end()) return to;
    const CToken at = take();
    return change(it->second, std::move(to), assignment(), at);
}

CTreeP CMaker::choice() {
    CTreeP c = binary(0);
    if (!is("?")) return c;
    const CToken at = take();
    c = truth(std::move(c));
    CTreeP a = value(expression());
    expect(":", "between the two values of ? :");
    CTreeP b = value(choice());
    const CWhat* t = a->what;
    if (a->what->is == W::Number && b->what->is == W::Number) {
        CTreeP sum = two(COp::Add, node(Is::Local, a->what, at), node(Is::Local, b->what, at), at);   // the type both become
        t = sum->what;
    } else if (a->is == Is::Int && b->what->is == W::Pointer) {
        t = b->what;
    }
    if (t->is != W::Void) a = cast(std::move(a), t, true), b = cast(std::move(b), t, true);
    if (isConstant(*c)) return (c->is == Is::Int ? c->value != 0 : c->real != 0) ? std::move(a) : std::move(b);
    CTreeP e = node(Is::Choose, t, at);
    e->a = std::move(c), e->b = std::move(a), e->c = std::move(b);
    return e;
}

CTreeP CMaker::binary(int level) {
    struct Sign {
        const char* text;
        int level;
        COp op;
        bool swap;
    };
    static const Sign signs[] = { { "||", 0, COp::Halt, false }, { "&&", 1, COp::Halt, false }, { "|", 2, COp::Or, false }, { "^", 3, COp::Xor, false }, { "&", 4, COp::And, false },
                                  { "==", 5, COp::Eq, false }, { "!=", 5, COp::Ne, false }, { "<", 6, COp::Lt, false }, { ">", 6, COp::Lt, true }, { "<=", 6, COp::Le, false }, { ">=", 6, COp::Le, true },
                                  { "<<", 7, COp::Shl, false }, { ">>", 7, COp::Shr, false }, { "+", 8, COp::Add, false }, { "-", 8, COp::Sub, false }, { "*", 9, COp::Mul, false }, { "/", 9, COp::Div, false }, { "%", 9, COp::Mod, false } };
    if (level == 10) return unary();
    CTreeP a = binary(level + 1);
    for (;;) {
        const Sign* s = nullptr;
        if (peek().kind == Kind::Sign)
            for (const Sign& k : signs)
                if (k.level == level && peek().text == k.text) s = &k;
        if (s == nullptr) return a;
        const CToken at = take();
        CTreeP b = binary(level + 1);
        if (level < 2) {
            a = truth(std::move(a)), b = truth(std::move(b));
            const auto yes = [](const CTree& e) { return e.is == Is::Int ? e.value != 0 : e.real != 0; };
            if (isConstant(*a) && (isConstant(*b) || yes(*a) == (level == 0))) {
                a = integer(yes(*a) == (level == 0) ? level == 0 : yes(*b), number(intType()), at);
                continue;
            }
            CTreeP e = node(level == 0 ? Is::Either : Is::Both, number(intType()), at);
            e->a = std::move(a), e->b = std::move(b);
            a = std::move(e);
        } else {
            a = s->swap ? two(s->op, std::move(b), std::move(a), at) : two(s->op, std::move(a), std::move(b), at);
        }
    }
}

CTreeP CMaker::unary() {
    const CToken at = peek();
    if (at.kind == Kind::Sign) {
        if (accept("++") || accept("--")) return step(unary(), at.text == "++" ? 1 : -1, false, at);
        if (accept("!")) return one(COp::Not, unary(), at);
        if (accept("~")) return one(COp::Inv, unary(), at);
        if (accept("-")) return one(COp::Neg, unary(), at);
        if (accept("+")) return truth(unary());
        if (accept("*")) return this->at(unary(), at);
        if (accept("&")) {
            CTreeP e = unary();
            if (e->is == Is::Local && e->name != nullptr && e->name->known) cStop(at, e->name->name + " is a constant without an address");
            return addressOf(std::move(e), at);
        }
        if (is("(")) {
            ++p_;
            const bool type = startsType();
            --p_;
            if (type) {
                take();
                const CWhat* const t = typeName();
                expect(")", "after the type of a cast");
                return cast(unary(), t, true);
            }
        }
    } else if (word("sizeof")) {
        take();
        const bool bracket = is("(");
        if (bracket) ++p_;
        const bool type = bracket && startsType();
        if (bracket) --p_;
        const CWhat* t = nullptr;
        if (type) {
            take();
            t = typeName();
            expect(")", "after sizeof(type");
        } else {
            t = unary()->what;
        }
        return integer(size(t, at), number(uintType()), at);
    }
    return postfix();
}

CTreeP CMaker::postfix() {
    CTreeP e = primary();
    for (;;) {
        const CToken at = peek();
        if (accept("[")) {
            CTreeP i = expression();
            expect("]", "after an array's index");
            if (e->what->is == W::Array && i->is == Is::Int && (i->value < 0 || i->value >= e->what->count))
                cStop(at, "This array has " + std::to_string(e->what->count) + " elements, 0 to " + std::to_string(e->what->count - 1) + ": there is no " + std::to_string(i->value));
            if (e->what->is != W::Array && e->what->is != W::Pointer) cStop(at, "Only an array or a pointer can be followed by [ ]");
            e = this->at(two(COp::Add, std::move(e), std::move(i), at), at);
        } else if (accept(".")) {
            const CToken n = take();
            e = field(std::move(e), n);
        } else if (accept("->")) {
            const CToken n = take();
            e = field(this->at(std::move(e), at), n);
        } else if (accept("++") || accept("--")) {
            e = step(std::move(e), at.text == "++" ? 1 : -1, true, at);
        } else if (is("(")) {
            e = callOf(std::move(e), at);
        } else {
            return e;
        }
    }
}

CTreeP CMaker::callOf(CTreeP f, const CToken& at) {
    const CWhat* t = f->what;
    if (t->is == W::Pointer) t = t->of;
    if (t->is != W::Function) cStop(at, "This is not a function, so it cannot be called");
    const std::string name = f->name != nullptr ? f->name->name : "This function";
    CTreeP e = node(f->is == Is::Function ? Is::Call : Is::CallAt, t->of, f->token);
    take();
    while (!is(")")) {
        if (e->args.size() >= t->params.size()) cStop(peek(), name + " takes " + std::to_string(t->params.size()) + (t->params.size() == 1 ? " value" : " values") + ", this is one more");
        e->args.push_back(cast(assignment(), t->params[e->args.size()], false));
        if (!accept(",")) break;
    }
    if (e->args.size() < t->params.size()) cStop(peek(), name + " takes " + std::to_string(t->params.size()) + (t->params.size() == 1 ? " value" : " values") + ", not " + std::to_string(e->args.size()));
    expect(")", "after the values a function is called with");
    if (e->is == Is::Call) e->value = f->value;
    else e->a = value(std::move(f));
    return e;
}

CTreeP CMaker::library(CLib f, const CToken& at) {
    const CLibrary& l = cLibrary(f);
    const CWhat* const text = pointer(number(CType::I8, true));
    whats_.push_back(CWhat());
    const CWhat* const nothing = &whats_.back();
    const CWhat* result = nullptr;
    switch (l.result) {
        case 'v': result = nothing; break;
        case 'l': result = number(CType::I32); break;
        case 'u': result = number(CType::U32); break;
        case 'f': result = number(doubleType()); break;
        case 'p': result = text; break;
        default: result = number(intType()); break;
    }
    CTreeP e = node(Is::Library, result, at);
    e->value = static_cast<std::int64_t>(f);
    expect("(", "after a function's name");
    const char* want = l.args;
    std::string kinds;
    while (!is(")")) {
        const CToken from = peek();
        if (*want == 0) cStop(from, std::string("There is one value too many: ") + l.shape);
        CTreeP a = value(assignment());
        const bool numeric = a->what->is == W::Number;
        switch (*want) {
            case 'i': a = cast(std::move(a), number(intType()), a->what->is == W::Number); break;
            case 'l': a = cast(std::move(a), number(CType::I32), numeric); break;
            case 'u': a = cast(std::move(a), number(CType::U32), numeric); break;
            case 'f': a = cast(std::move(a), number(doubleType()), false); break;
            case 'p': case 's':
                if (a->what->is != W::Pointer) cStop(from, std::string(*want == 's' ? "A text" : "An array or a pointer") + " is expected here: " + l.shape);
                break;
            case 'h': {
                const CWhat* h = a->what->is == W::Pointer ? a->what->of : a->what;
                if (h->is != W::Function || !h->params.empty() || h->of->is != W::Void) cStop(from, std::string("A void function without parameters is expected here, by its name without brackets: ") + l.shape);
                break;
            }
            default: {
                if (a->what->is == W::Void || a->what->is == W::Struct) cStop(from, "This cannot be printed");
                const bool isText = a->what->is == W::Pointer && a->what->of->is == W::Number && cSize(a->what->of->number) == 1;
                const bool f1 = numeric && cFloat(a->what->number);
                kinds += isText ? 's' : f1 ? 'f' : numeric && a->what->character ? 'c' : numeric && !cSigned(a->what->number) ? 'u' : 'i';
                break;
            }
        }
        if (*want != '*') ++want;
        e->args.push_back(std::move(a));
        if (!accept(",")) break;
    }
    const bool optional = f == CLib::tone || f == CLib::pulseIn || f == CLib::serialBegin;
    if (*want != 0 && *want != '*' && !(optional && want[1] == 0 && want != l.args)) cStop(at, std::string("A value is missing: ") + l.shape);
    if ((f == CLib::serialPrint || f == CLib::serialWrite) && e->args.empty()) cStop(at, std::string("A value is missing: ") + l.shape);
    expect(")", "after the values a function is called with");
    if (std::string(l.args).find('*') != std::string::npos) {
        e->c = integer(static_cast<std::int64_t>(out_->kinds.size()), number(intType()), at);
        out_->kinds.push_back(kinds);
    }
    return e;
}

CTreeP CMaker::serial(const CToken& at) {
    static const std::map<std::string, CLib> calls = {
        { "begin", CLib::serialBegin }, { "print", CLib::serialPrint }, { "println", CLib::serialPrintln }, { "write", CLib::serialWrite }, { "printf", CLib::printf },
        { "available", CLib::serialAvailable }, { "read", CLib::serialRead }, { "peek", CLib::serialPeek }, { "flush", CLib::serialFlush } };
    if (!accept(".")) return integer(1, number(intType()), at);   // while (!Serial);
    const CToken n = take();
    const auto it = calls.find(n.text);
    if (it == calls.end()) cStop(n, "Serial has begin, print, println, printf, write, available, read, peek and flush, not " + n.text);
    return library(it->second, n);
}

CTreeP CMaker::primary() {
    const CToken t = take();
    switch (t.kind) {
        case Kind::Int: {
            CType k = t.isLong ? CType::I32 : intType();
            if (t.isUnsigned) k = t.isLong ? CType::U32 : uintType();
            const bool hex = t.text.empty() || t.value > 0;
            for (const CType wider : { k, t.isLong ? CType::U32 : uintType(), CType::I32, CType::U32, CType::I64 }) {
                if (cSize(wider) < cSize(k) || cCut(t.value, wider) != t.value) continue;
                if (t.isUnsigned && cSigned(wider) && wider != CType::I64) continue;
                k = wider;
                break;
            }
            (void) hex;
            return integer(t.value, number(k), t);
        }
        case Kind::Char: return integer(t.value, number(CType::I8, true), t);
        case Kind::Float: {
            const CType k = t.isSingle ? CType::F32 : doubleType();
            CTreeP e = node(Is::Real, number(k), t);
            e->real = k == CType::F32 ? static_cast<double>(static_cast<float>(t.real)) : t.real;
            return e;
        }
        case Kind::Text: {
            std::string s = t.text;
            while (peek().kind == Kind::Text) s += take().text;
            CTreeP e = node(Is::Global, pointer(number(CType::I8, true)), t);
            e->op = COp::Lea;
            e->value = text(s);
            return e;
        }
        case Kind::Sign: {
            if (t.text == "(") {
                CTreeP e = expression();
                expect(")", "after an expression in brackets");
                return e;
            }
            cStop(t, t.text == "{" ? "{ } gives values only where a variable is declared" : t.text == ";" || t.text == ")" || t.text == "}" ? "Something is missing before " + t.text : t.text + " is not expected here");
        }
        case Kind::End: cStop(t, "The program ends in the middle of something");
        case Kind::Name: break;
    }
    if (const CName* n = find(t.text)) {
        switch (n->is) {
            case CName::Is::Number: return integer(n->value, n->what, t);
            case CName::Is::Type: cStop(t, t.text + " is a type; a value is expected here");
            case CName::Is::Function: {
                CTreeP e = node(Is::Function, n->what, t);
                e->value = n->at, e->name = n;
                return e;
            }
            default: {
                CTreeP e = node(n->is == CName::Is::Local ? Is::Local : Is::Global, n->what, t);
                e->value = n->at, e->name = n;
                return e;
            }
        }
    }
    std::string reg = t.text;
    size_t more = 0;
    if ((is(".") || is("->")) && peek(1).kind == Kind::Name && chip_.registerAt.count(t.text + peek().text + peek(1).text) != 0) {   // GPIOA->ODR, LATBbits.LATB0
        reg += peek().text + peek(1).text;
        more = 2;
    }
    if (const auto it = chip_.registerAt.find(reg); it != chip_.registerAt.end()) {
        p_ += more;
        const CChip::Register& r = chip_.registers[static_cast<size_t>(it->second)];
        CTreeP e = node(Is::Register, number(r.size == 1 ? CType::U8 : r.size == 2 ? CType::U16 : CType::U32), t);
        e->value = it->second;
        return e;
    }
    if (t.text == "Serial") return serial(t);
    if (is("("))
        for (int k = 0; k < static_cast<int>(CLib::serialBegin); ++k)
            if (t.text == cLibrary(static_cast<CLib>(k)).name) return library(static_cast<CLib>(k), t);
    if (startsType() || (--p_, startsType())) cStop(t, "A value is expected here, not a type");
    ++p_;
    static const std::set<std::string> later = { "TCCR", "TIMSK", "OCR", "ADMUX", "ADCSR", "SPCR", "TWCR", "UBRR", "UCSR", "EIMSK", "EICRA", "PCICR", "PCMSK", "WDTCSR", "GIMSK", "INTCON", "T1CON", "T2CON", "TIM", "ADC1", "USART", "RCC", "NVIC", "SysTick", "CCP", "ANSEL", "ADCON", "OPTION_REG" };
    for (const std::string& k : later)
        if (t.text.compare(0, k.size(), k) == 0)
            cStop(t, t.text + " is a register that is not simulated; of the registers only the ports are. Use analogRead(), analogWrite(), tone(), everyMicros(), attachInterrupt() or Serial");
    cStop(t, is("(") ? "There is no function " + t.text : t.text + " is not declared: its type is missing, as in int " + t.text + ";");
}

std::int64_t CMaker::constant(const char* what) {
    const CToken at = peek();
    CTreeP e = value(choice());
    if (e->is != Is::Int) cStop(at, std::string(what) + " has to be a whole number known before the program runs");
    return e->value;
}

}  // namespace ohm::sim
