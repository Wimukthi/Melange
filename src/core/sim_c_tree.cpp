// src/core/sim_c_tree.cpp - the tree of a C expression: the types C gives its parts, and constants worked out at once.
// See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>
#include <cmath>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;

namespace {

double single(double v, CType t) { return t == CType::F32 ? static_cast<double>(static_cast<float>(v)) : v; }

bool compares(COp op) { return op == COp::Lt || op == COp::Le || op == COp::Eq || op == COp::Ne; }

COp floating(COp op) {
    switch (op) {
        case COp::Add: return COp::FAdd;
        case COp::Sub: return COp::FSub;
        case COp::Mul: return COp::FMul;
        case COp::Div: return COp::FDiv;
        case COp::Lt: return COp::FLt;
        case COp::Le: return COp::FLe;
        case COp::Eq: return COp::FEq;
        case COp::Ne: return COp::FNe;
        default: return COp::Halt;
    }
}

}  // namespace

CTreeP CMaker::node(Is is, const CWhat* what, const CToken& at) const {
    CTreeP e = std::make_unique<CTree>();
    e->is = is, e->what = what, e->token = at;
    e->token.hidden.clear();
    return e;
}

CTreeP CMaker::integer(std::int64_t v, const CWhat* t, const CToken& at) {
    CTreeP e = node(Is::Int, t, at);
    e->value = v;
    return e;
}

CTreeP CMaker::value(CTreeP e) {
    if (e->what->is == W::Array) {
        const CWhat* const p = pointer(e->what->of);
        e = addressOf(std::move(e), e->token);
        e->what = p;
        return e;
    }
    if (e->what->is == W::Function && e->is != Is::Function) return e;
    if (e->name != nullptr && e->name->known && (e->is == Is::Global || e->is == Is::Local) && e->what->is == W::Number) {
        CTreeP k = node(cFloat(e->what->number) ? Is::Real : Is::Int, e->what, e->token);
        k->value = e->name->value, k->real = e->name->real;
        return k;
    }
    return e;
}

CTreeP CMaker::cast(CTreeP e, const CWhat* t, bool asked) {
    e = value(std::move(e));
    if (t->is == W::Void) {
        CTreeP c = node(Is::Cast, t, e->token);
        c->a = std::move(e);
        return c;
    }
    if (e->what->is == W::Void) cStop(e->token, "This gives no value: the function returns void");
    if (e->what->is == W::Struct || t->is == W::Struct) {
        if (e->what == t) return e;
        cStop(e->token, "A " + named(e->what) + " cannot become a " + named(t));
    }
    if (t->is == W::Array || t->is == W::Function) cStop(e->token, "Nothing can become a " + named(t));
    if (t->is == W::String) return toText(std::move(e));
    if (e->what->is == W::String) cStop(e->token, "A String cannot become " + named(t) + " by itself: use its toInt(), toFloat() or c_str()");
    const bool toNumber = t->is == W::Number, fromNumber = e->what->is == W::Number;
    if (!asked && toNumber != fromNumber && !(e->is == Is::Int && e->value == 0) && !(toNumber && t->number == CType::Bool))
        cStop(e->token, fromNumber ? "A pointer (" + named(t) + ") is expected here, not a number" : "A number is expected here, not a pointer (" + named(e->what) + ")");
    const CType from = typeOf(e->what), to = typeOf(t);
    if (cFloat(to) && !toNumber) cStop(e->token, "A pointer cannot be a fraction");
    if (from == to) {
        e->what = t;
        return e;
    }
    if (isConstant(*e)) {
        const bool wasInt = e->is == Is::Int;
        CTreeP k = node(cFloat(to) ? Is::Real : Is::Int, t, e->token);
        if (cFloat(to)) {
            k->real = single(wasInt ? static_cast<double>(e->value) : e->real, to);
        } else if (wasInt) {
            k->value = cCut(e->value, to);
            const std::int64_t most = to == CType::U8 ? 255 : to == CType::U16 ? 65535 : 4294967295LL;
            const bool bits = !cSigned(to) && e->value < 0 && -e->value <= most;   // unsigned x = -1
            if (!asked && toNumber && to != CType::Bool && to != CType::U64 && k->value != e->value && !bits)
                warn(e->token, std::to_string(e->value) + " does not fit " + named(t) + ": it becomes " + std::to_string(k->value));
        } else {
            k->value = to == CType::Bool ? e->real != 0 : cCut(static_cast<std::int64_t>(std::clamp(e->real, -9e18, 9e18)), to);
        }
        return k;
    }
    CTreeP c = node(Is::Cast, t, e->token);
    c->a = std::move(e);
    return c;
}

CTreeP CMaker::truth(CTreeP e) {
    e = value(std::move(e));
    if (e->what->is == W::Void) cStop(e->token, "This gives no value: the function returns void");
    if (e->what->is == W::Struct) cStop(e->token, "A struct is neither true nor false");
    if (e->what->is == W::String) cStop(e->token, "A String is neither true nor false: use its length()");
    return e;
}

CTreeP CMaker::one(COp op, CTreeP a, const CToken& at) {
    a = truth(std::move(a));
    if (op == COp::Not) {
        const bool f = a->what->is == W::Number && cFloat(a->what->number);
        if (isConstant(*a)) return integer(f ? a->real == 0 : a->value == 0, number(intType()), at);
        CTreeP e = node(Is::One, number(intType()), at);
        e->op = f ? COp::FNot : COp::Not;
        e->a = std::move(a);
        return e;
    }
    if (a->what->is != W::Number) cStop(at, "This needs a number");
    const bool f = cFloat(a->what->number);
    if (op == COp::Inv && f) cStop(at, "~ needs a whole number");
    if (!f && cSize(a->what->number) < chip_.intSize) a = cast(std::move(a), number(intType()), true);
    if (a->is == Is::Real) return a->real = -a->real, std::move(a);
    if (a->is == Is::Int) return a->value = cCut(op == COp::Neg ? -a->value : ~a->value, a->what->number), a->token = at, std::move(a);
    CTreeP e = node(Is::One, a->what, at);
    e->op = f ? COp::FNeg : op;
    e->a = std::move(a);
    return e;
}

CTreeP CMaker::two(COp op, CTreeP a, CTreeP b, const CToken& at) {
    if (a->what->is == W::String || b->what->is == W::String) {
        if (op != COp::Add && !compares(op)) cStop(at, "Strings can be put together with + and compared, nothing else");
        CTreeP both = builtin(op == COp::Add ? CLib::textAdd : CLib::textCompare, at, toText(std::move(a)), toText(std::move(b)));
        return op == COp::Add ? std::move(both) : two(op, std::move(both), integer(0, number(intType()), at), at);
    }
    a = truth(std::move(a)), b = truth(std::move(b));
    const bool pa = a->what->is != W::Number, pb = b->what->is != W::Number;
    const CWhat* t = nullptr;
    if (pa || pb) {
        const CWhat* const whole = number(pointerType());
        if (compares(op)) {
            a = cast(std::move(a), whole, true), b = cast(std::move(b), whole, true);
            t = whole;
        } else if (op == COp::Sub && pa && pb) {
            const int each = size(a->what->of, at);
            const CWhat* const diff = number(intType());
            return two(COp::Div, cast(two(COp::Sub, cast(std::move(a), whole, true), cast(std::move(b), whole, true), at), diff, true), integer(each, diff, at), at);
        } else if ((op == COp::Add && pa != pb) || (op == COp::Sub && pa)) {
            if (pb) std::swap(a, b);
            const CWhat* const p = a->what;
            if (p->is != W::Pointer || cFloat(b->what->number)) cStop(at, "Only whole steps can be added to a pointer");
            CTreeP n = two(COp::Mul, cast(std::move(b), number(intType()), true), integer(size(p->of, at), number(intType()), at), at);
            CTreeP e = node(Is::Two, p, at);
            e->op = op;
            n = cast(std::move(n), whole, true);
            if (a->is == Is::Global && n->is == Is::Int && a->op == COp::Lea) {   // &table[2]
                a->value += op == COp::Add ? cCut(n->value, chip_.pointerSize == 2 ? CType::I16 : CType::I32) : -n->value;
                return a;
            }
            e->a = std::move(a), e->b = std::move(n);
            return e;
        } else {
            cStop(at, "This cannot be done with a pointer");
        }
    } else {
        const auto promoted = [&](CType k) { return !cFloat(k) && cSize(k) < chip_.intSize ? intType() : k; };
        const CType x = promoted(a->what->number), y = promoted(b->what->number);
        CType r = x;
        if (op == COp::Shl || op == COp::Shr) {
            if (cFloat(x) || cFloat(y)) cStop(at, "A shift needs whole numbers");
            b = cast(std::move(b), number(intType()), true);
            if (b->is == Is::Int && (b->value < 0 || b->value >= 8 * cSize(x)))
                warn(at, "A shift by " + std::to_string(b->value) + " pushes every bit out of the " + std::to_string(8 * cSize(x)) + " bits of " + named(number(x)));
        } else {
            if (cFloat(x) || cFloat(y)) r = x == CType::F64 || y == CType::F64 ? CType::F64 : CType::F32;
            else if (cSize(x) != cSize(y)) r = cSize(x) > cSize(y) ? x : y;
            else r = cSigned(x) ? y : x;
            b = cast(std::move(b), number(r), true);
        }
        a = cast(std::move(a), number(r), true);
        t = number(r);
    }
    const CType r = typeOf(t);
    const COp real = cFloat(r) ? floating(op) : op;
    if (real == COp::Halt) cStop(at, "This needs whole numbers, not fractions");
    if ((op == COp::Div || op == COp::Mod) && b->is == Is::Int && b->value == 0) cStop(at, "This divides by 0");
    const CWhat* const result = compares(op) ? number(intType()) : t;
    if (isConstant(*a) && isConstant(*b)) {
        if (cFloat(r)) {
            const double p = a->real, q = b->real;
            if (compares(op)) return integer(op == COp::Lt ? p < q : op == COp::Le ? p <= q : op == COp::Eq ? p == q : p != q, result, at);
            CTreeP e = node(Is::Real, t, at);
            e->real = single(op == COp::Add ? p + q : op == COp::Sub ? p - q : op == COp::Mul ? p * q : p / q, r);
            return e;
        }
        const std::int64_t p = a->value, q = b->value;
        const std::uint64_t up = static_cast<std::uint64_t>(p), uq = static_cast<std::uint64_t>(q);
        std::int64_t v = 0;
        switch (op) {
            case COp::Add: v = static_cast<std::int64_t>(up + uq); break;
            case COp::Sub: v = static_cast<std::int64_t>(up - uq); break;
            case COp::Mul: v = static_cast<std::int64_t>(up * uq); break;
            case COp::Div: v = r == CType::U64 ? static_cast<std::int64_t>(up / uq) : q == -1 ? static_cast<std::int64_t>(0 - up) : p / q; break;
            case COp::Mod: v = r == CType::U64 ? static_cast<std::int64_t>(up % uq) : q == -1 ? 0 : p % q; break;
            case COp::And: v = p & q; break;
            case COp::Or: v = p | q; break;
            case COp::Xor: v = p ^ q; break;
            case COp::Shl: v = q < 0 || q > 63 ? 0 : static_cast<std::int64_t>(up << q); break;
            case COp::Shr: v = q < 0 || q > 63 ? 0 : r == CType::U64 ? static_cast<std::int64_t>(up >> q) : p >> q; break;
            case COp::Lt: v = r == CType::U64 ? up < uq : p < q; break;
            case COp::Le: v = r == CType::U64 ? up <= uq : p <= q; break;
            case COp::Eq: v = p == q; break;
            default: v = p != q; break;
        }
        const std::int64_t cut = cCut(v, r);
        if (cut != v && cSigned(r) && (op == COp::Mul || op == COp::Add || op == COp::Sub))
            warn(at, "This gives " + std::to_string(v) + ", too much for " + named(t) + " (" + std::to_string(8 * cSize(r)) + " bits): it becomes " + std::to_string(cut) + ". Write an L after a number for a long");
        return integer(cut, result, at);
    }
    CTreeP e = node(Is::Two, result, at);
    e->op = real;
    e->value = static_cast<std::int64_t>(r);
    e->a = std::move(a), e->b = std::move(b);
    return e;
}

CTreeP CMaker::at(CTreeP p, const CToken& where) {
    p = value(std::move(p));
    if (p->what->is == W::Function) return p;
    if (p->what->is != W::Pointer) cStop(where, "Only a pointer or an array has something to look up behind it");
    const CWhat* const to = p->what->of;
    if (to->is == W::Function) return p;
    if (to->is == W::Void) cStop(where, "A void* has to be cast before it is read: *(int*) p");
    if (p->op == COp::Lea && (p->is == Is::Global || p->is == Is::Local)) {   // the address of a variable: the variable itself
        p->op = COp::Halt;
        p->what = to;
        p->name = nullptr;
        return p;
    }
    CTreeP e = node(Is::At, to, where);
    e->a = std::move(p);
    return e;
}

CTreeP CMaker::field(CTreeP e, const CToken& name) {
    if (e->what->is != W::Struct) cStop(name, "Only a struct has fields; this is " + named(e->what));
    for (const CStruct::Field& f : e->what->fields->fields) {
        if (f.name != name.text) continue;
        if (e->is == Is::Global || e->is == Is::Local) {
            e->value += f.at;
            e->what = f.what;
            e->name = nullptr;
            return e;
        }
        CTreeP a = addressOf(std::move(e), name);
        CTreeP sum = node(Is::Two, pointer(f.what), name);
        sum->op = COp::Add;
        sum->a = std::move(a);
        sum->b = integer(f.at, number(pointerType()), name);
        return at(std::move(sum), name);
    }
    cStop(name, named(e->what) + " has no field " + name.text);
}

CTreeP CMaker::addressOf(CTreeP e, const CToken& at) {
    const CWhat* const p = pointer(e->what);
    if (e->is == Is::Function) return e;
    if (e->is == Is::Register) cStop(at, "A register has no address here; read or write it by its name");
    if (e->is == Is::At) {
        CTreeP a = std::move(e->a);
        a->what = p;
        return a;
    }
    if (e->is != Is::Global && e->is != Is::Local) cStop(at, "Only a variable has an address");
    e->op = COp::Lea;
    e->what = p;
    return e;
}

void CMaker::needsPlace(const CTree& e, const CToken& at) const {
    const bool place = (e.is == Is::Global || e.is == Is::Local) ? e.op != COp::Lea : e.is == Is::At || e.is == Is::Register;
    if (!place || e.what->is == W::Array) cStop(at, e.what->is == W::Array ? "An array cannot be set as a whole; set its elements" : "Only a variable can be set");
    if (e.name != nullptr && e.name->constant) cStop(at, e.name->name + " is const: it cannot change");
}

CTreeP CMaker::set(CTreeP to, CTreeP v, const CToken& at) {
    needsPlace(*to, at);
    CTreeP e = node(Is::Assign, to->what, at);
    e->b = cast(std::move(v), to->what, false);
    e->a = std::move(to);
    return e;
}

CTreeP CMaker::change(COp op, CTreeP to, CTreeP v, const CToken& at) {
    needsPlace(*to, at);
    if (to->what->is == W::String) {
        CTreeP old = clone(*to);
        return set(std::move(to), two(op, std::move(old), std::move(v), at), at);
    }
    const CWhat* const t = to->what;
    // What C gives to `to op v`, seen on a stand-in for it.
    CTreeP stand = node(Is::Local, t, at), sum;
    sum = two(op, std::move(stand), std::move(v), at);
    CTreeP e = node(Is::Change, t, at);
    if (sum->is != Is::Two) {   // a constant in spite of it cannot be: nothing in it is one
        cStop(at, "This cannot be worked out");
    }
    e->op = sum->op;
    e->value = t->is == W::Pointer ? static_cast<std::int64_t>(pointerType()) : sum->value;
    e->b = std::move(sum->b);
    e->a = std::move(to);
    return e;
}

CTreeP CMaker::step(CTreeP e, int by, bool after, const CToken& at) {
    needsPlace(*e, at);
    if (e->what->is != W::Number && e->what->is != W::Pointer) cStop(at, "This cannot be counted up or down");
    CTreeP s = node(Is::Step, e->what, at);
    s->value = e->what->is == W::Pointer ? by * size(e->what->of, at) : by;
    s->after = after;
    s->a = std::move(e);
    return s;
}

}  // namespace ohm::sim
