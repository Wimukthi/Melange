// src/core/sim_c_values.cpp - the values the global variables of a C program begin with.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

/// How many values stand in the { } that follows (a text: its characters and the 0).
int CMaker::countValues(const CWhat* t) const {
    if (peek().kind == Kind::Text) return static_cast<int>(peek().text.size()) + 1;
    int n = 0, depth = 0;
    bool any = false;
    for (size_t k = p_; k < t_.size(); ++k) {
        const CToken& c = t_[k];
        if (c.kind == Kind::Sign && (c.text == "{" || c.text == "(" || c.text == "[")) {
            if (depth++ == 1) any = true;
        } else if (c.kind == Kind::Sign && (c.text == "}" || c.text == ")" || c.text == "]")) {
            if (--depth == 0) break;
        } else if (c.text == "," && c.kind == Kind::Sign && depth == 1) {
            if (any) ++n;
            any = false;
        } else {
            any = true;
        }
    }
    (void) t;
    return n + (any ? 1 : 0);
}

void CMaker::globalValue(CName& n) {
    const CWhat* t = n.what;
    CToken at;
    at.text = n.name, at.line = n.line;
    if (n.what->is != W::Array && is("(") && hasConstructor(t)) {   // Flasher led(12, 100);
        n.at = place(size(t, at), at);
        CTreeP e = node(Is::Global, t, at);
        e->value = n.at;
        const size_t from = out_->steps.size();
        build(std::move(e), true);
        return atStart(from);
    }
    const bool equals = accept("="), round = !equals && accept("(");
    const bool values = equals || round || is("{");
    if (t->is == W::Array && t->count < 0) {
        if (!values) cStop(at, "The size of " + n.name + " is missing");
        n.what = t = array(t->of, countValues(t));
    }
    const int bytes = size(t, at);
    const bool fixed = n.constant && values && (t->is == W::Array || t->is == W::Struct) && !holdsText(t) && !builds(t) && is("{");   // a constant table: in the flash
    if (fixed) {
        n.at = kFlash(chip_) + static_cast<int>(out_->fixed.size());
        out_->fixed.resize(out_->fixed.size() + static_cast<size_t>(bytes), 0);
        if (chip_.pointerSize == 2 && out_->fixed.size() > 0x7fff) cStop(at, "The constant tables need more than 32 KB");
    } else {
        n.at = place(bytes, at);
    }
    if (!values) {
        if (!builds(t)) return;
        CTreeP e = node(Is::Global, t, at);
        e->value = n.at;
        const size_t from = out_->steps.size();
        build(std::move(e), false);
        return atStart(from);
    }
    if (t->is == W::Array || t->is == W::Struct) return globalAt(t, n.at, fixed);
    const bool curly = accept("{");
    CTreeP v = cast(assignment(), t, false);
    if (round || curly) expect(round ? ")" : "}", "after a value");
    if (n.constant && isConstant(*v)) n.known = true, n.value = v->value, n.real = v->real;
    putConstant(t, n.at, std::move(v), false);
}

void CMaker::globalAt(const CWhat* t, int at, bool fixed) {
    if (t->is == W::Array && peek().kind == Kind::Text && t->of->is == W::Number && cSize(t->of->number) == 1) {
        const CToken s = take();
        if (static_cast<int>(s.text.size()) > t->count) cStop(s, "This text is longer than its array");
        std::vector<std::uint8_t>& d = fixed ? out_->fixed : out_->data;
        std::copy(s.text.begin(), s.text.end(), d.begin() + (at - (fixed ? kFlash(chip_) : kRam)));
        return;
    }
    if (t->is != W::Array && t->is != W::Struct) return putConstant(t, at, cast(assignment(), t, false), fixed);
    if (t->is == W::Struct && (!is("{") || hasConstructor(t))) {
        CTreeP e = node(Is::Global, t, peek());
        e->value = at;
        const CToken here = peek();
        const size_t from = out_->steps.size();
        if (is("{")) build(std::move(e), true);
        else emitDrop(set(std::move(e), assignment(), here));
        return atStart(from);
    }
    expect("{", "before the values of an array or a struct");
    const int most = t->is == W::Array ? t->count : static_cast<int>(t->fields->fields.size());
    for (int k = 0; !is("}"); ++k) {
        if (is(".")) cStop(peek(), "Write the values in the order of the fields, without their names");
        if (k >= most) cStop(peek(), "There are more values than the " + std::to_string(most) + " there is room for");
        if (t->is == W::Array) {
            globalAt(t->of, at + k * size(t->of, peek()), fixed);
        } else {
            const CStruct::Field& f = t->fields->fields[static_cast<size_t>(k)];
            globalAt(f.what, at + f.at, fixed);
        }
        if (!accept(",")) break;
    }
    expect("}", "after the values");
}

/// Writes a number into the start values; one that is only known at the start is worked out then.
void CMaker::putConstant(const CWhat* t, int at, CTreeP v, bool fixed) {
    const CType k = typeOf(t);
    const bool address = (v->is == Is::Global && v->op == COp::Lea) || v->is == Is::Function;
    if (!isConstant(*v) && !address) {
        if (fixed) cStop(v->token, "A constant table's values have to be known before the program runs");
        const size_t from = out_->steps.size();
        emitValue(*v);
        emit(COp::StoreGlobal, k, at, chip_.mem * words(k));
        emit(COp::Pop, k, 0, 0);
        return atStart(from);
    }
    std::int64_t bits = v->is == Is::Function ? v->value + 1 : v->value;
    if (k == CType::F64) bits = std::bit_cast<std::int64_t>(v->real);
    if (k == CType::F32) bits = std::bit_cast<std::int32_t>(static_cast<float>(v->real));
    std::uint8_t* const to = (fixed ? out_->fixed.data() - kFlash(chip_) : out_->data.data() - kRam) + at;
    std::memcpy(to, &bits, static_cast<size_t>(cSize(k)));
}

}  // namespace ohm::sim
