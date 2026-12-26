// src/core/sim_c_class.cpp - the C++ that Arduino sketches use: classes with constructors, methods and one base,
// references, functions of one name with other parameters, default values, int(x) and for (x : list).  A method is a
// function "Class::name" whose first parameter is the address of its object.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

const CWhat* CMaker::reference(const CWhat* to, bool constant) {
    CWhat w;
    w.is = W::Pointer, w.of = to, w.ref = true, w.refConst = constant;
    whats_.push_back(w);
    return &whats_.back();
}

bool CMaker::same(const CWhat* a, const CWhat* b) const {
    if (a == b) return true;
    if (a->is != b->is) return false;
    switch (a->is) {
        case W::Number: return a->number == b->number && a->character == b->character;
        case W::Pointer: return a->ref == b->ref && same(a->of, b->of);
        case W::Array: return a->count == b->count && same(a->of, b->of);
        case W::Struct: return a->fields->name == b->fields->name && !a->fields->name.empty();
        case W::Function:
            if (a->params.size() != b->params.size() || !same(a->of, b->of)) return false;
            for (size_t k = 0; k < a->params.size(); ++k)
                if (!same(a->params[k], b->params[k])) return false;
            return true;
        default: return true;
    }
}

bool CMaker::isA(const CWhat* a, const CWhat* base) const {
    for (; a != nullptr && a->is == W::Struct; a = a->fields->base)
        if (same(a, base)) return true;
    return same(a == nullptr ? base->of : a, base);
}

size_t CMaker::later(bool comma) {
    const size_t from = p_;
    for (int depth = 0; peek().kind != Kind::End;) {
        if (depth == 0 && (is(";") || is(")") || is("}") || (comma && is(",")))) break;
        const CToken& c = take();
        if (c.kind == Kind::Sign) depth += c.text == "{" || c.text == "(" || c.text == "[" ? 1 : c.text == "}" || c.text == ")" || c.text == "]" ? -1 : 0;
    }
    return from;
}

/// Flasher led(12, 100) makes a variable, int f(int x) names a function; one with a body is a function in any case.
bool CMaker::isFunctionHere() const {
    CMaker& me = const_cast<CMaker&>(*this);
    ++me.p_;
    const bool type = is(")") || is("...") || startsType();
    --me.p_;
    if (type) return true;
    size_t k = p_;
    for (int depth = 0; k < t_.size(); ++k) {
        if (t_[k].kind != Kind::Sign) continue;
        depth += t_[k].text == "(" ? 1 : t_[k].text == ")" ? -1 : 0;
        if (depth == 0) break;
    }
    return k + 1 < t_.size() && t_[k + 1].text == "{" && t_[k + 1].kind == Kind::Sign;
}

// ------------------------------------------------------------------------------------------- classes

const CStruct* CMaker::classOf(const std::string& function) const {
    const size_t colon = function.find("::");
    if (colon == std::string::npos || tags_.empty()) return nullptr;
    const auto it = tags_[0].find(function.substr(0, colon));
    return it != tags_[0].end() ? it->second->fields : nullptr;
}

CTreeP CMaker::self(const CToken& at) {
    CTreeP e = node(Is::Local, pointer(tags_[0].at(class_->name)), at);
    return e;   // the first parameter: at 0 in the frame
}

CTreeP CMaker::member(CTreeP e, const CToken& name) {
    if (e->what->is == W::String) return textMethod(std::move(e), name);
    if (e->what->is == W::Struct && is("("))
        if (const std::vector<int> of = methods(e->what->fields, name.text); !of.empty()) {
            Args args = arguments();
            const int f = pick(of, args, name.text);
            CTreeP me = addressOf(std::move(e), name);
            return callTo(f, std::move(me), std::move(args), name, name.text);
        }
    if (e->what->is == W::Struct && is("(")) {
        bool field = false;
        for (const CStruct::Field& f : e->what->fields->fields) field = field || f.name == name.text;
        if (!field) cStop(name, named(e->what) + " has no function " + name.text);
    }
    return field(std::move(e), name);
}

CTreeP CMaker::make(const CWhat* t, const CToken& at) {
    if (t->is == W::Struct) {
        CTreeP fresh = spare(t, at);
        const std::vector<int> of = methods(t->fields, t->fields->name);
        if (of.empty()) cStop(at, named(t) + " has no constructor");
        Args args = arguments();
        const int f = pick(of, args, named(t));
        CTreeP e = node(Is::Comma, t, at);
        e->a = callTo(f, addressOf(clone(*fresh), at), std::move(args), at, named(t));
        e->b = std::move(fresh);
        return e;
    }
    Args args = arguments();
    if (t->is == W::String) {
        if (args.values.empty()) return integer(0, t, at);
        if (args.values.size() > 2) cStop(args.at[2], "String takes a value, and how to write it");
        return toText(std::move(args.values[0]), args.values.size() > 1 ? std::move(args.values[1]) : nullptr);
    }
    if (args.values.size() != 1) cStop(at, named(t) + "( ) takes one value");
    return cast(std::move(args.values[0]), t, true);
}

bool CMaker::hasConstructor(const CWhat* t) const { return t->is == W::Struct && !t->fields->name.empty() && !methods(t->fields, t->fields->name).empty(); }

bool CMaker::builds(const CWhat* t) const {
    if (t->is == W::Array) return builds(t->of);
    if (t->is != W::Struct) return false;
    if (hasConstructor(t)) return true;
    for (const CStruct::Field& f : t->fields->fields)
        if (f.init != 0 || builds(f.what)) return true;
    return false;
}

bool CMaker::holdsText(const CWhat* t) const {
    if (t->is == W::Array) return holdsText(t->of);
    if (t->is != W::Struct) return t->is == W::String;
    for (const CStruct::Field& f : t->fields->fields)
        if (holdsText(f.what)) return true;
    return false;
}

void CMaker::build(CTreeP place, bool values) {
    const CWhat* const t = place->what;
    const CToken at = place->token;
    if (t->is == W::Array) {
        for (int k = 0; builds(t) && k < t->count; ++k) build(this->at(two(COp::Add, clone(*place), integer(k, number(intType()), at), at), at), false);
        return;
    }
    if (t->is != W::Struct) return;
    if (!hasConstructor(t)) {
        if (values) cStop(at, named(t) + " has no constructor that takes values");
        return buildFields(*t->fields, *place, {});
    }
    Args args;
    args.end = at;
    if (values) args = arguments();
    const int f = pick(methods(t->fields, t->fields->name), args, named(t));
    emitDrop(callTo(f, addressOf(std::move(place), at), std::move(args), at, named(t)));
}

std::map<std::string, size_t> CMaker::fieldValues() {
    std::map<std::string, size_t> out;
    if (!accept(":")) return out;
    do {
        const CToken n = take();
        if (n.kind != Kind::Name || (!is("(") && !is("{"))) cStop(n, "After the : of a constructor the fields stand with their values: pin(p), on(false)");
        out[n.text] = p_;
        take();
        (void) later(false);
        take();
    } while (accept(","));
    return out;
}

void CMaker::buildFields(const CStruct& s, const CTree& place, const std::map<std::string, size_t>& values) {
    const size_t back = p_;
    size_t first = 0;
    if (s.base != nullptr) {
        first = s.base->fields->fields.size();
        const auto it = values.find(s.base->fields->name);
        CTreeP base = clone(place);
        base->what = s.base;
        if (it != values.end()) p_ = it->second;
        if (it != values.end() || builds(s.base)) build(std::move(base), it != values.end());
    }
    for (const auto& [name, at] : values)
        if (std::none_of(s.fields.begin(), s.fields.end(), [&, n = name](const CStruct::Field& f) { return f.name == n; }) && (s.base == nullptr || s.base->fields->name != name)) cStop(t_[at - 1], s.name + " has no field " + name);
    for (size_t k = first; k < s.fields.size(); ++k) {
        const CStruct::Field& f = s.fields[k];
        CToken at = place.token;
        at.text = f.name;
        CTreeP to = field(clone(place), at);
        const auto it = values.find(f.name);
        if (it != values.end()) {
            p_ = it->second;
            if (hasConstructor(f.what)) {
                build(std::move(to), true);
                continue;
            }
            Args args = arguments();
            if (args.values.size() > 1) cStop(args.at[1], f.name + " takes one value");
            if (args.values.empty()) args.values.push_back(integer(0, number(intType()), at));
            emitDrop(set(std::move(to), std::move(args.values[0]), at));
        } else if (f.init != 0) {
            p_ = f.init;
            emitDrop(set(std::move(to), assignment(), at));
        } else if (builds(f.what)) {
            build(std::move(to), false);
        }
    }
    p_ = back;
}

/// The part of a class in its { }, which has been opened.  The functions in it are made when all fields are known.
void CMaker::classBody(CStruct& s, const CToken& name) {
    struct Body {
        CToken name;
        const CWhat* what;
        std::vector<CToken> params;
        size_t at;
    };
    std::vector<Body> bodies;
    const auto past = [&] {   // to the end of a function's body
        (void) fieldValues();
        if (is("{")) skipBody();
        else expect(";", "after a function of a class");
    };
    while (!is("}")) {
        if (accept(";")) continue;
        if ((word("public") || word("private") || word("protected")) && is(":", 1)) {
            p_ += 2;
            continue;
        }
        for (const char* k : { "virtual", "friend", "template", "operator" })
            if (word(k)) cStop(peek(), std::string(k) + " is C++ that Melange does not know");
        if (accept("~")) {   // nothing here ever ends
            take(), take(), take();
            past();
            continue;
        }
        const bool makes = word(s.name.c_str()) && is("(", 1);
        Said said;
        if (makes) {
            whats_.push_back(CWhat());
            said.what = &whats_.back();
        } else {
            said = typeWords();
        }
        do {
            CToken n;
            std::vector<CToken> params;
            const CWhat* t = declarator(said.what, n, &params, said.constant);
            if (is(":") && t->is != W::Function) cStop(peek(), "Bit fields are not supported; use masks: flags & 0x01");
            if (n.text.empty()) cStop(peek(), "A field needs a name");
            if (t->is == W::Function) {
                if (tags_.size() > 1) cStop(n, "A class with functions stands outside of functions");
                if (s.name.empty()) cStop(n, "A class with functions needs a name");
                n.text = s.name + "::" + n.text;
                bodies.push_back({ n, t, params, p_ });
                past();
                break;
            }
            if (said.isStatic) {   // static const int steps = 200;
                if (!said.constant || !accept("=")) cStop(n, "Only constants can be static in a class; let it be a variable outside");
                CTreeP v = cast(assignment(), t, false);
                if (!isConstant(*v)) cStop(n, "The value of a constant has to be known before the program runs");
                CToken full = n;
                full.text = s.name + "::" + n.text;
                CName& k = add(full, CName::Is::Global, t);
                k.known = k.constant = true, k.value = v->value, k.real = v->real;
                k.at = place(size(t, n), n);
                putConstant(t, k.at, std::move(v), false);
                continue;
            }
            if (t->ref) cStop(n, "A reference cannot be a field; use a pointer");
            const int bytes = size(t, n), align = std::min(chip_.word, bytes);
            while (align > 1 && s.size % align != 0) ++s.size;
            s.fields.push_back({ n.text, t, s.size });
            s.size += bytes;
            if (accept("=")) {
                if (is("{")) cStop(peek(), "Set the elements of an array in the constructor");
                s.fields.back().init = later(true);
            }
        } while (accept(","));
        if (t_[p_ - 1].text != "}" && t_[p_ - 1].text != ";") expect(";", "after a field");
    }
    take();
    while (s.size % chip_.word != 0 && s.size > 1) ++s.size;
    s.complete = true;
    (void) name;
    const size_t end = p_;
    for (const Body& b : bodies) {
        p_ = b.at;
        function(b.name, b.what, b.params, first_);
    }
    p_ = end;
}

void CMaker::atStart(size_t from) {
    Late l;
    l.steps.assign(out_->steps.begin() + static_cast<std::ptrdiff_t>(from), out_->steps.end());
    l.lines.assign(out_->lines.begin() + static_cast<std::ptrdiff_t>(from), out_->lines.end());
    out_->steps.resize(from), out_->lines.resize(from);
    late_.push_back(l);
}

/// for (int x : list), from after its (.
void CMaker::rangeFor() {
    const CToken at = peek();
    const Said said = typeWords();
    CToken name;
    const CWhat* t = declarator(said.what, name, nullptr, said.constant);
    expect(":", "after the variable of for");
    const CTreeP list = expression();
    expect(")", "after the list of for");
    if (list->what->is != W::Array) cStop(at, "for (x : list) needs an array");
    const CWhat* const each = list->what->of;
    if (said.isAuto) t = t->ref ? reference(each, said.constant) : each;
    CTreeP k = spare(number(intType()), at);
    const auto here = [&] { return static_cast<int>(out_->steps.size()); };
    emitDrop(set(clone(*k), integer(0, number(intType()), at), at));
    const int top = here();
    emitValue(*two(COp::Lt, clone(*k), integer(list->what->count, number(intType()), at), at));
    breaks_.back()->push_back(emitJump(COp::IfNot));
    CName& n = add(name, CName::Is::Local, t);
    n.at = placeLocal(t->ref ? chip_.pointerSize : size(t, name));
    CTreeP to = node(Is::Local, t, name), one = this->at(two(COp::Add, clone(*list), clone(*k), at), at);
    to->value = n.at;
    emitDrop(set(std::move(to), t->ref ? bind(std::move(one), t, at) : std::move(one), at));
    statement();
    patch(*continues_.back(), here());
    line_ = at.line;
    emitDrop(step(std::move(k), 1, false, at));
    const int j = emitJump(COp::Jump);
    out_->steps[static_cast<size_t>(j)].n = top - j;
}

}  // namespace ohm::sim
