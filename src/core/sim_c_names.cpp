// src/core/sim_c_names.cpp - what a name in an expression of a C program stands for, and calls of the functions every
// program knows.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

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
        if (a->what->is == W::String) {
            if (*want == '*' && f != CLib::printf && f != CLib::sprintf && f != CLib::snprintf) a = letters(std::move(a), from);
            else cStop(from, "A String has to be handed over as its letters here: write .c_str() after it");
        }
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
                kinds += kindOf(a->what);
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
    if (it == calls.end())
        if (const CName* f = find("Serial_" + n.text); f != nullptr && f->is == CName::Is::Function) {   // of the library's Arduino.h
            CTreeP e = node(Is::Function, f->what, n);
            e->value = f->at, e->name = f;
            return callOf(std::move(e), n);
        }
    if (it == calls.end()) cStop(n, "Serial has begin, print, println, printf, write, available, read, peek and flush, not " + n.text);
    return library(it->second, n);
}

CTreeP CMaker::named(const CToken& t) {
    if (t.text == "this" && class_ != nullptr) return self(t);
    if (t.text == "static_cast" || t.text == "reinterpret_cast" || t.text == "const_cast") {
        expect("<", "before the type of a cast");
        const CWhat* const to = typeName();
        expect(">", "after the type of a cast");
        return make(to, t);
    }
    --p_;
    if (startsType()) {   // int(x), String(5)
        const size_t from = p_;
        while (peek().kind == Kind::Name) ++p_;
        const bool made = is("(");
        p_ = from;
        if (made) {
            const CWhat* const to = typeWords().what;
            return make(to, t);
        }
    }
    ++p_;
    CToken full = t;
    while (is("::") && peek(1).kind == Kind::Name) take(), full.text += "::" + take().text;   // Mode::Idle
    const CName* n = find(full.text);
    if (class_ != nullptr && (n == nullptr || n->is == CName::Is::Global || n->is == CName::Is::Function || n->is == CName::Is::Number)) {   // one of the class goes before one outside
        for (const CStruct::Field& f : class_->fields)
            if (f.name == full.text) return field(at(self(t), t), full);
        if (is("(") && !methods(class_, full.text).empty()) return member(at(self(t), t), full);
        for (const CStruct* c = class_; c != nullptr; c = c->base != nullptr ? c->base->fields : nullptr)
            if (const CName* k = find(c->name + "::" + full.text)) n = k;
    }
    if (n == nullptr) {
        if (full.text != t.text) cStop(t, full.text + " is not known");
        return nullptr;
    }
    switch (n->is) {
        case CName::Is::Number: return integer(n->value, n->what, t);
        case CName::Is::Type: cStop(t, t.text + " is a type; a value is expected here");
        case CName::Is::Function: {
            CTreeP e = node(Is::Function, n->what, t);
            e->value = n->at, e->name = n;
            return e;
        }
        default: break;
    }
    CTreeP e = node(n->is == CName::Is::Local ? Is::Local : Is::Global, n->what, t);
    e->value = n->at, e->name = n;
    return n->what->ref ? at(std::move(e), t) : std::move(e);
}

}  // namespace ohm::sim
