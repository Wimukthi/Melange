// src/core/sim_c_string.cpp - String, as sketches have it.  A String is the address of a text that never changes, 0 the
// empty one: a copy is a copy of the address, and what changes a String gives it another text.  The texts lie in a heap
// of their own (CState::heap, sim_c_heap.cpp), which forgets those that no variable names.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;

char CMaker::kindOf(const CWhat* t) const {
    if (t->is == W::String) return 's';
    if (t->is == W::Void || t->is == W::Struct) return 0;
    if (t->is != W::Number) return t->is == W::Pointer && t->of->is == W::Number && cSize(t->of->number) == 1 ? 's' : 'i';
    return cFloat(t->number) ? 'f' : t->character ? 'c' : cSigned(t->number) ? 'i' : 'u';
}

CTreeP CMaker::builtin(CLib f, const CToken& at, CTreeP a, CTreeP b, CTreeP c) {
    static const CWhat text = [] {
        CWhat w;
        w.is = W::String;
        return w;
    }();
    const char r = cLibrary(f).result;
    CTreeP e = node(Is::Library, r == 'S' ? &text : r == 'p' ? pointer(number(CType::I8, true)) : r == 'c' ? number(CType::I8, true) : r == 'l' ? number(CType::I32) : r == 'f' ? number(doubleType()) : number(intType()), at);
    e->value = static_cast<std::int64_t>(f);
    for (CTreeP* k : { &a, &b, &c })
        if (*k != nullptr) e->args.push_back(std::move(*k));
    return e;
}

CTreeP CMaker::toText(CTreeP e, CTreeP how) {
    const CToken at = e->token;
    if (e->what->is == W::String) return e;
    e = value(std::move(e));
    const char kind = kindOf(e->what);
    if (kind == 0 || (kind == 'i' && e->what->is != W::Number)) cStop(at, "This cannot become a String");
    std::string kinds(1, kind);
    if (how != nullptr) kinds += 'i', how = cast(std::move(how), number(intType()), true);
    CTreeP t = builtin(CLib::textOf, at, std::move(e), std::move(how));
    t->c = integer(static_cast<std::int64_t>(out_->kinds.size()), number(intType()), at);
    out_->kinds.push_back(kinds);
    return t;
}

CTreeP CMaker::letters(CTreeP e, const CToken& at) {
    CTreeP none = node(Is::Global, pointer(number(CType::I8, true)), at);
    none->op = COp::Lea, none->value = text("");
    return builtin(CLib::textChars, at, std::move(e), std::move(none));
}

CTreeP CMaker::textMethod(CTreeP s, const CToken& name) {
    const Args given = arguments();
    size_t next = 0;
    const auto have = [&] { return next < given.values.size(); };
    const auto one = [&]() -> CTreeP {
        if (!have()) cStop(name, "A value is missing after " + name.text);
        return clone(*given.values[next++]);
    };
    const auto str = [&] { return toText(one()); };
    const auto whole = [&](std::int64_t without) { return have() || without < 0 ? cast(one(), number(intType()), true) : integer(without, number(intType()), name); };
    const auto changed = [&](CTreeP to, CLib f, CTreeP b, CTreeP c) {
        needsPlace(*to, name);
        CTreeP from = clone(*to);
        return set(std::move(to), builtin(f, name, std::move(from), std::move(b), std::move(c)), name);
    };
    const std::string& n = name.text;
    const std::int64_t end = 32767;
    CTreeP r;
    if (n == "length") r = builtin(CLib::textLength, name, std::move(s));
    else if (n == "isEmpty") r = two(COp::Eq, builtin(CLib::textLength, name, std::move(s)), integer(0, number(intType()), name), name);
    else if (n == "charAt") r = builtin(CLib::textCharAt, name, std::move(s), whole(-1));
    else if (n == "c_str") r = letters(std::move(s), name);
    else if (n == "toInt") r = builtin(CLib::textToInt, name, std::move(s));
    else if (n == "toFloat" || n == "toDouble") r = builtin(CLib::textToFloat, name, std::move(s));
    else if (n == "compareTo") r = builtin(CLib::textCompare, name, std::move(s), str());
    else if (n == "equals") r = two(COp::Eq, std::move(s), str(), name);
    else if (n == "equalsIgnoreCase") r = builtin(CLib::textSameLetters, name, std::move(s), str());
    else if (n == "startsWith") r = builtin(CLib::textStarts, name, std::move(s), str());
    else if (n == "endsWith") r = builtin(CLib::textEnds, name, std::move(s), str());
    else if (n == "indexOf" || n == "lastIndexOf") {
        CTreeP what = str();
        r = builtin(n == "indexOf" ? CLib::textIndexOf : CLib::textLastIndexOf, name, std::move(s), std::move(what), whole(n == "indexOf" ? 0 : end));
    } else if (n == "substring") {
        CTreeP from = whole(-1);
        r = builtin(CLib::textSubstring, name, std::move(s), std::move(from), whole(end));
    } else if (n == "toCharArray" || n == "getBytes") {
        CTreeP to = value(one());
        if (to->what->is != W::Pointer) cStop(given.at[0], "An array of char is expected here");
        r = builtin(CLib::textCopy, name, std::move(s), std::move(to), whole(-1));
    } else if (n == "concat") r = changed(std::move(s), CLib::textAdd, str(), nullptr);
    else if (n == "trim") r = changed(std::move(s), CLib::textTrim, nullptr, nullptr);
    else if (n == "toUpperCase") r = changed(std::move(s), CLib::textUpper, nullptr, nullptr);
    else if (n == "toLowerCase") r = changed(std::move(s), CLib::textLower, nullptr, nullptr);
    else if (n == "clear") r = changed(std::move(s), CLib::textRemove, integer(0, number(intType()), name), integer(end, number(intType()), name));
    else if (n == "setCharAt") {
        CTreeP k = whole(-1);
        r = changed(std::move(s), CLib::textSetCharAt, std::move(k), whole(-1));
    } else if (n == "replace") {
        CTreeP a = str();
        r = changed(std::move(s), CLib::textReplace, std::move(a), str());
    } else if (n == "remove") {
        CTreeP k = whole(-1);
        r = changed(std::move(s), CLib::textRemove, std::move(k), whole(end));
    } else if (n == "reserve") {
        (void) one();
        r = builtin(CLib::textLength, name, std::move(s));
    } else {
        cStop(name, "A String has length, charAt, substring, indexOf, toInt, toFloat, startsWith, endsWith, equals, replace, remove, trim, toUpperCase, toLowerCase, concat and c_str, not " + n);
    }
    if (have()) cStop(given.at[next], "There is one value too many after " + n);
    return r;
}

}  // namespace ohm::sim
