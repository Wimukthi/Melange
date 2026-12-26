// src/core/sim_c_types.cpp - the types and names of a C program, and what declares them.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CWhat::Is;

int cSize(CType t) {
    static const int sizes[] = { 1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 1 };
    return sizes[static_cast<int>(t)];
}

std::int64_t cCut(std::int64_t v, CType t) {
    switch (t) {
        case CType::I8: return static_cast<std::int8_t>(v);
        case CType::U8: return static_cast<std::uint8_t>(v);
        case CType::I16: return static_cast<std::int16_t>(v);
        case CType::U16: return static_cast<std::uint16_t>(v);
        case CType::I32: return static_cast<std::int32_t>(v);
        case CType::U32: return static_cast<std::uint32_t>(v);
        case CType::Bool: return v != 0 ? 1 : 0;
        default: return v;
    }
}

const CWhat* CMaker::number(CType t, bool character) {
    for (const CWhat& w : whats_)
        if (w.is == Is::Number && w.number == t && w.character == character) return &w;
    CWhat w;
    w.is = Is::Number, w.number = t, w.character = character;
    whats_.push_back(w);
    return &whats_.back();
}

const CWhat* CMaker::pointer(const CWhat* to) {
    for (const CWhat& w : whats_)
        if (w.is == Is::Pointer && w.of == to && !w.ref) return &w;
    CWhat w;
    w.is = Is::Pointer, w.of = to;
    whats_.push_back(w);
    return &whats_.back();
}

const CWhat* CMaker::array(const CWhat* of, int count) {
    CWhat w;
    w.is = Is::Array, w.of = of, w.count = count;
    whats_.push_back(w);
    return &whats_.back();
}

int CMaker::size(const CWhat* t, const CToken& at) const {
    switch (t->is) {
        case Is::Number: return cSize(t->number);
        case Is::Pointer: case Is::String: return chip_.pointerSize;
        case Is::Array: return std::max(t->count, 0) * size(t->of, at);
        case Is::Struct:
            if (!t->fields->complete) cStop(at, "struct " + t->fields->name + " is not described yet");
            return t->fields->size;
        default: return 1;
    }
}

std::string CMaker::named(const CWhat* t) const {
    switch (t->is) {
        case Is::Void: return "void";
        case Is::String: return "String";
        case Is::Pointer: return named(t->of) + (t->ref ? "&" : "*");
        case Is::Array: return named(t->of) + "[]";
        case Is::Struct: return t->fields->name.empty() ? "struct" : t->fields->name;
        case Is::Function: return "function";
        default: break;
    }
    if (t->character) return "char";
    if (t->number == intType()) return "int";
    if (t->number == uintType()) return "unsigned int";
    static const char* const names[] = { "int8_t", "uint8_t", "short", "unsigned short", "long", "unsigned long", "long long", "unsigned long long", "float", "double", "bool" };
    return names[static_cast<int>(t->number)];
}

CType CMaker::typeOf(const CWhat* t) const { return t->is == Is::Number ? t->number : pointerType(); }

CName* CMaker::find(const std::string& name) {
    for (size_t k = scopes_.size(); k-- > 0;)
        if (const auto it = scopes_[k].find(name); it != scopes_[k].end()) return it->second;
    return nullptr;
}

CName& CMaker::add(const CToken& at, CName::Is is, const CWhat* what) {
    if (const auto it = scopes_.back().find(at.text); it != scopes_.back().end() && is != CName::Is::Type)
        cStop(at, at.text + " exists already, from line " + std::to_string(it->second->line));
    CName n;
    n.name = at.text, n.is = is, n.what = what, n.line = at.line;
    names_.push_back(n);
    scopes_.back()[at.text] = &names_.back();
    return names_.back();
}

int CMaker::place(int bytes, const CToken& at) {
    std::vector<std::uint8_t>& d = out_->data;
    while (d.size() % static_cast<size_t>(chip_.word) != 0) d.push_back(0);
    const size_t start = d.size();
    if (static_cast<long>(start) + bytes > chip_.ram)
        cStop(at, "The variables up to here need " + std::to_string(start + static_cast<size_t>(bytes)) + " bytes; the " + chip_.name + " has " + std::to_string(chip_.ram) + " bytes of RAM");
    d.resize(start + static_cast<size_t>(bytes), 0);
    return kRam + static_cast<int>(start);
}

int CMaker::placeLocal(int bytes) {
    while (frame_ % chip_.word != 0) ++frame_;
    const int at = frame_;
    frame_ += bytes;
    CFunction& f = out_->functions[static_cast<size_t>(function_)];
    f.frame = std::max(f.frame, frame_);
    return at;
}

int CMaker::text(const std::string& s) {
    const auto [it, fresh] = texts_.try_emplace(s, 0);
    if (fresh) {
        it->second = kFlash(chip_) + static_cast<int>(out_->fixed.size());
        out_->fixed.insert(out_->fixed.end(), s.begin(), s.end());
        out_->fixed.push_back(0);
    }
    return it->second;
}

// ------------------------------------------------------------------------------------------- reading types

namespace {

const std::set<std::string> kQualifiers = { "const", "volatile", "static", "extern", "register", "inline", "typedef", "IRAM_ATTR", "ICACHE_RAM_ATTR", "__flash", "__interrupt", "constexpr", "explicit" };
const std::set<std::string> kNumbers = { "void", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "bool", "_Bool" };
const std::map<std::string, CType> kSized = {
    { "int8_t", CType::I8 }, { "uint8_t", CType::U8 }, { "int16_t", CType::I16 }, { "uint16_t", CType::U16 }, { "int32_t", CType::I32 }, { "uint32_t", CType::U32 },
    { "int64_t", CType::I64 }, { "uint64_t", CType::U64 }, { "byte", CType::U8 }, { "boolean", CType::Bool }, { "int_fast8_t", CType::I8 }, { "uint_fast8_t", CType::U8 }, { "uint_least8_t", CType::U8 }, { "uint_least16_t", CType::U16 }, { "u8", CType::U8 }, { "u16", CType::U16 }, { "u32", CType::U32 } };

}  // namespace

const std::vector<std::string>& cWords() {
    static const std::vector<std::string> words = [] {
        std::vector<std::string> w = { "if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "return", "goto", "struct", "class", "public", "private", "this", "auto", "String", "enum", "sizeof", "word", "size_t", "ISR" };
        w.insert(w.end(), kQualifiers.begin(), kQualifiers.end());
        w.insert(w.end(), kNumbers.begin(), kNumbers.end());
        for (const auto& [name, t] : kSized) w.push_back(name);
        return w;
    }();
    return words;
}

bool CMaker::startsType() const {
    if (peek().kind != CToken::Kind::Name) return false;
    const std::string& w = peek().text;
    for (size_t k = scopes_.size(); k-- > 0;)
        if (const auto it = scopes_[k].find(w); it != scopes_[k].end()) return it->second->is == CName::Is::Type;
    return kQualifiers.count(w) != 0 || kNumbers.count(w) != 0 || kSized.count(w) != 0 || w == "struct" || w == "enum" || w == "union" || w == "class" || w == "auto" || w == "__FlashStringHelper" || w == "word" || w == "size_t" || w == "String";
}

CMaker::Said CMaker::typeWords() {
    Said s;
    int longs = 0;
    bool isUnsigned = false, isSigned = false, isShort = false, any = false;
    std::string base;
    const CToken first = peek();
    while (peek().kind == CToken::Kind::Name) {
        const std::string w = peek().text;
        if (kQualifiers.count(w) != 0) {
            if (w == "__interrupt") {   // of a PIC, __interrupt() or __interrupt(low_priority), or an MSP430
                neverCalled(peek());
                if (is("(", 1))
                    while (!is(")") && peek().kind != CToken::Kind::End) take();
            }
            s.constant = s.constant || w == "const" || w == "constexpr";
            s.isTypedef = s.isTypedef || w == "typedef";
            s.isStatic = s.isStatic || w == "static";
            s.isExtern = s.isExtern || w == "extern";
        } else if (s.what != nullptr) {
            break;
        } else if (w == "String") {
            CWhat text;
            text.is = Is::String;
            whats_.push_back(text);
            s.what = &whats_.back();
        } else if (w == "auto" && !any) {
            s.isAuto = true;
            s.what = number(intType());
        } else if (w == "__FlashStringHelper") {
            s.what = number(CType::I8, true);
        } else if (w == "union") {
            cStop(peek(), "union is not supported");
        } else if (kNumbers.count(w) != 0) {
            any = true;
            if (w == "long") ++longs;
            else if (w == "short") isShort = true;
            else if (w == "unsigned") isUnsigned = true;
            else if (w == "signed") isSigned = true;
            else if (w != "int" || base.empty()) base = w;
        } else if (any) {
            break;
        } else if (w == "struct" || w == "class" || w == "enum") {
            s.what = structOrEnum();
            continue;
        } else if (const CName* n = find(w); n != nullptr) {
            if (n->is != CName::Is::Type) break;
            s.what = n->what;
        } else if (const auto it = kSized.find(w); it != kSized.end()) {
            s.what = number(it->second);
        } else if (w == "word" || w == "size_t") {
            s.what = number(uintType());
        } else {
            break;
        }
        take();
    }
    if (s.what != nullptr) return s;
    if (!any) {
        if (!s.constant && !s.isStatic) cStop(first, "A type is expected here, such as int");
        base = "int";
    }
    if (base == "void") {
        whats_.push_back(CWhat());
        s.what = &whats_.back();
    } else if (base == "float") {
        s.what = number(CType::F32);
    } else if (base == "double") {
        s.what = number(doubleType());
    } else if (base == "bool" || base == "_Bool") {
        s.what = number(CType::Bool);
    } else if (base == "char") {
        s.what = isUnsigned ? number(CType::U8) : isSigned ? number(CType::I8) : number(CType::I8, true);
    } else if (longs > 1) {
        s.what = number(isUnsigned ? CType::U64 : CType::I64);
    } else if (longs == 1) {
        s.what = number(isUnsigned ? CType::U32 : CType::I32);
    } else if (isShort) {
        s.what = number(isUnsigned ? CType::U16 : CType::I16);
    } else {
        s.what = number(isUnsigned ? uintType() : intType());
    }
    return s;
}

const CWhat* CMaker::structOrEnum() {
    const bool isEnum = take().text == "enum";
    bool scoped = false;
    if (isEnum && (word("class") || word("struct"))) take(), scoped = true;
    CToken name;
    if (peek().kind == CToken::Kind::Name) name = take();
    if (isEnum) {
        if (is(":") && !name.text.empty()) take(), (void) typeWords();   // : uint8_t
        if (accept("{")) {
            std::int64_t next = 0;
            while (!is("}")) {
                const CToken n = take();
                if (n.kind != CToken::Kind::Name) cStop(n, "An enum is a list of names");
                if (accept("=")) next = constant("An enum's value");
                if (!scoped) add(n, CName::Is::Number, number(intType())).value = next;
                if (!name.text.empty()) {
                    CToken full = n;
                    full.text = name.text + "::" + n.text;
                    add(full, CName::Is::Number, number(intType())).value = next;
                }
                ++next;
                if (!accept(",")) break;
            }
            expect("}", "after the names of an enum");
        }
        const CWhat* const t = number(intType());
        if (!name.text.empty() && find(name.text) == nullptr) add(name, CName::Is::Type, t);
        return t;
    }
    const CWhat* what = nullptr;
    if (!name.text.empty())
        for (size_t k = tags_.size(); k-- > 0 && what == nullptr;)
            if (const auto it = tags_[k].find(name.text); it != tags_[k].end()) what = it->second;
    if (what == nullptr) {
        structs_.emplace_back();
        structs_.back().name = name.text;
        CWhat w;
        w.is = Is::Struct, w.fields = &structs_.back();
        whats_.push_back(w);
        what = &whats_.back();
        if (!name.text.empty()) tags_.back()[name.text] = what;
        if (!name.text.empty() && find(name.text) == nullptr) add(name, CName::Is::Type, what);
    }
    CStruct& s = const_cast<CStruct&>(*what->fields);
    if (is(":") && (word("public", 1) || word("private", 1) || word("protected", 1) || peek(1).kind == CToken::Kind::Name) && is("{", word("public", 1) || word("private", 1) || word("protected", 1) ? 3 : 2)) {
        take();
        if (word("public") || word("private") || word("protected")) take();
        const CToken base = take();
        const CName* const n = find(base.text);
        if (n == nullptr || n->what->is != Is::Struct || !n->what->fields->complete) cStop(base, base.text + " is no class");
        s.base = n->what, s.fields = n->what->fields->fields, s.size = n->what->fields->size;
    }
    if (!accept("{")) return what;
    if (s.complete) cStop(name, "struct " + s.name + " exists already");
    classBody(s, name);
    return what;
}

/// The part of a declaration around the name: *p, a[3], f(int x), (*handler)(void).
const CWhat* CMaker::declarator(const CWhat* t, CToken& name, std::vector<CToken>* paramNames, bool fixed) {
    while (is("*") || is("&") || word("const") || word("volatile")) {
        const std::string w = take().text;
        if (w == "*") t = pointer(t), fixed = false;
        else if (w == "&") t = reference(t, fixed);
    }
    size_t inner = 0;
    if (is("(") && (is("*", 1) || (peek(1).kind == CToken::Kind::Name && is("(", 2) == false && is(")", 2)))) {   // (*name)
        take();
        inner = p_;
        for (int depth = 1; depth > 0;) {
            const CToken& k = take();
            if (k.kind == CToken::Kind::End) cStop(k, "A bracket is not closed");
            if (k.kind == CToken::Kind::Sign) depth += k.text == "(" ? 1 : k.text == ")" ? -1 : 0;
        }
    } else if (peek().kind == CToken::Kind::Name) {
        name = take();
        while (is("::") && peek(1).kind == CToken::Kind::Name) take(), name.text += "::" + take().text;   // void Flasher::update()
    }
    std::vector<std::pair<int, CToken>> counts;
    if (is("[")) {
        while (accept("[")) {
            const CToken at = peek();
            counts.push_back({ is("]") ? -1 : static_cast<int>(constant("An array's size")), at });
            if (counts.back().first == 0 || counts.back().first < -1) cStop(at, "An array needs at least one element");
            expect("]", "after an array's size");
        }
        for (size_t k = counts.size(); k-- > 0;) {
            if (counts[k].first < 0 && k > 0) cStop(counts[k].second, "Only the first size of an array may be left out");
            t = array(t, counts[k].first);
        }
    } else if (is("(") && (name.text.empty() || t->is == Is::Void || isFunctionHere())) {
        take();
        CWhat f;
        f.is = Is::Function, f.of = t;
        if (word("void") && is(")", 1)) take();
        while (!is(")")) {
            const CToken from = peek();
            if (is("...")) cStop(from, "A function of your own cannot take any number of values");
            const Said said = typeWords();
            CToken n;
            const CWhat* p = declarator(said.what, n, nullptr, said.constant);
            if (p->is == Is::Array) p = pointer(p->of);
            if (p->is == Is::Function) p = pointer(p);
            f.params.push_back(p);
            f.defaults.push_back(accept("=") ? later(true) : 0);
            if (n.text.empty()) n = from, n.text.clear();
            if (paramNames != nullptr) paramNames->push_back(n);
            if (!accept(",")) break;
        }
        expect(")", "after a function's parameters");
        if (word("const")) take();
        if (t->is == Is::Struct || t->ref) cStop(name, "A function cannot return a struct or a reference; give it one as a parameter: void read(Reading& r)");
        whats_.push_back(f);
        t = &whats_.back();
    }
    if (inner != 0) {
        const size_t after = p_;
        p_ = inner;
        t = declarator(t, name, nullptr);
        p_ = after;
    }
    return t;
}

const CWhat* CMaker::typeName() {
    const Said s = typeWords();
    CToken n;
    const CWhat* const t = declarator(s.what, n, nullptr);
    if (!n.text.empty()) cStop(n, "Only a type is expected here");
    return t;
}

}  // namespace ohm::sim
