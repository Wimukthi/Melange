// src/core/sim_c_call.cpp - calls in a C program: which of the functions of one name is meant, and how each value is
// handed over, with references and default values.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

CMaker::Args CMaker::arguments() {
    Args a;
    const bool curly = is("{");
    const char* const end = curly ? "}" : ")";
    expect(curly ? "{" : "(", "after a function's name");
    while (!is(end)) {
        a.at.push_back(peek());
        a.values.push_back(assignment());
        if (!accept(",")) break;
    }
    a.end = peek();
    expect(end, "after the values a function is called with");
    return a;
}

std::vector<int> CMaker::methods(const CStruct* s, const std::string& name) const {
    for (; s != nullptr; s = s->base != nullptr ? s->base->fields : nullptr) {
        std::vector<int> out;
        const std::string full = s->name + "::" + name;
        for (size_t k = 0; k < out_->functions.size(); ++k)
            if (out_->functions[k].name == full) out.push_back(static_cast<int>(k));
        if (!out.empty()) return out;
    }
    return {};
}

/// Which of the functions of one name these values fit best.
int CMaker::pick(const std::vector<int>& of, const Args& args, const std::string& name) const {
    if (of.size() == 1) return of[0];
    const auto distance = [&](const CTree& v, const CWhat* to) {   // -1: it does not fit
        const CWhat* t = v.what;
        if (to->ref) {
            if (!to->refConst && !same(t, to->of) && !isA(t, to->of)) return -1;
            to = to->of;
        }
        if (same(t, to)) return 0;
        if (t->is == W::Struct || to->is == W::Struct) return isA(t, to) ? 1 : -1;
        const bool letters = (t->is == W::Pointer || t->is == W::Array) && kindOf(t->is == W::Array ? t->of : t) != 0 && t->of->is == W::Number && cSize(t->of->number) == 1;
        if (to->is == W::String) return letters ? 1 : t->is == W::Number ? (t->character ? 2 : 6) : -1;
        if (t->is == W::String) return -1;
        if (to->is == W::Number && t->is == W::Number) {
            const bool a = cFloat(t->number), b = cFloat(to->number);
            if (a != b) return b ? 4 : 5;
            return to->number == CType::Bool ? 4 : cSize(to->number) < cSize(t->number) ? 3 : cSigned(to->number) == cSigned(t->number) ? 1 : 2;
        }
        if (to->is == W::Number) return -1;
        if (t->is == W::Number) return v.is == Is::Int && v.value == 0 ? 5 : -1;
        return t->is == W::Array && to->is == W::Pointer && same(t->of, to->of) ? 0 : 3;
    };
    int best = -1, least = 0;
    for (const int k : of) {
        const Function& f = functions_[static_cast<size_t>(k)];
        if (args.values.size() > f.what->params.size()) continue;
        int sum = 0;
        bool fits = true;
        for (size_t a = 0; a < f.what->params.size() && fits; ++a) {
            const int d = a < args.values.size() ? distance(*args.values[a], f.what->params[a]) : a < f.defaults.size() && f.defaults[a] != 0 ? 0 : -1;
            fits = d >= 0;
            sum += d;
        }
        if (fits && (best < 0 || sum < least)) best = k, least = sum;
    }
    if (best < 0) cStop(args.end, "No " + name + " fits these " + std::to_string(args.values.size()) + " values; there are " + std::to_string(of.size()) + " functions of this name");
    return best;
}

CTreeP CMaker::callTo(int function, CTreeP self, Args args, const CToken& at, const std::string& name) {
    const Function& f = functions_[static_cast<size_t>(function)];
    const size_t takes = f.what->params.size();
    const std::string many = std::to_string(takes) + (takes == 1 ? " value" : " values");
    if (args.values.size() > takes) cStop(args.at[takes], name + " takes " + many + ", this is one more");
    CTreeP e = node(Is::Call, f.what->of, at);
    e->value = function;
    if (self != nullptr) e->args.push_back(std::move(self));
    for (size_t k = 0; k < takes; ++k) {
        CTreeP v;
        CToken where = args.end;
        if (k < args.values.size()) {
            v = std::move(args.values[k]), where = args.at[k];
        } else {
            if (k >= f.defaults.size() || f.defaults[k] == 0) cStop(args.end, name + " takes " + many + ", not " + std::to_string(args.values.size()));
            const size_t back = p_;
            p_ = f.defaults[k];
            v = assignment();
            p_ = back;
        }
        e->args.push_back(handOver(std::move(v), f.what->params[k], where));
    }
    return e;
}

CTreeP CMaker::handOver(CTreeP v, const CWhat* t, const CToken& at) {
    if (t->ref) return bind(std::move(v), t, at);
    if (t->is != W::Struct) return cast(std::move(v), t, false);
    if (!isA(v->what, t)) cStop(at, "A " + named(t) + " is expected here, not a " + named(v->what));
    CTreeP copy = spare(v->what, at), where = addressOf(clone(*copy), at);   // the function gets a copy
    CTreeP e = node(Is::Comma, where->what, at);
    e->a = set(std::move(copy), std::move(v), at);
    e->b = std::move(where);
    return e;
}

CTreeP CMaker::bind(CTreeP v, const CWhat* ref, const CToken& at) {
    const CWhat* const t = ref->of;
    const bool place = (v->is == Is::Global || v->is == Is::Local) ? v->op != COp::Lea && !(v->name != nullptr && v->name->known) : v->is == Is::At;
    if (place && isA(v->what, t)) {
        if (!ref->refConst && v->name != nullptr && v->name->constant) cStop(at, v->name->name + " is const, and this function may change what it gets");
        CTreeP a = addressOf(std::move(v), at);
        a->what = ref;
        return a;
    }
    if (!ref->refConst) cStop(at, "A variable of type " + named(t) + " is expected here: the function may change it");
    CTreeP keep = spare(t, at), where = addressOf(clone(*keep), at);
    where->what = ref;
    CTreeP e = node(Is::Comma, ref, at);
    e->a = set(std::move(keep), std::move(v), at);
    e->b = std::move(where);
    return e;
}

CTreeP CMaker::spare(const CWhat* t, const CToken& at) {
    CTreeP e = node(function_ >= 0 ? Is::Local : Is::Global, t, at);
    e->value = function_ >= 0 ? placeLocal(size(t, at)) : place(size(t, at), at);
    return e;
}

CTreeP CMaker::clone(const CTree& e) const {
    CTreeP c = node(e.is, e.what, e.token);
    c->value = e.value, c->real = e.real, c->op = e.op, c->after = e.after, c->name = e.name;
    if (e.is == Is::Step || e.is == Is::Assign || e.is == Is::Change) cStop(e.token, "This would be done twice here; give it a line of its own before");
    if (e.a != nullptr) c->a = clone(*e.a);
    if (e.b != nullptr) c->b = clone(*e.b);
    if (e.c != nullptr) c->c = clone(*e.c);
    for (const CTreeP& k : e.args) c->args.push_back(clone(*k));
    return c;
}

}  // namespace ohm::sim
