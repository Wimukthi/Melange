// src/core/sim_c_say.cpp - the statements of a C program and its local variables.  See sim_c_make.h.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

void CMaker::localValue(const CWhat* t, int at) {
    const auto place1 = [&](const CWhat* what) {
        CTreeP e = node(Is::Local, what, peek());
        e->value = at;
        return e;
    };
    if (t->is == W::Array && peek().kind == Kind::Text && t->of->is == W::Number && cSize(t->of->number) == 1) {
        const CToken s = take();
        if (static_cast<int>(s.text.size()) > t->count) cStop(s, "This text is longer than its array");
        emit(COp::Lea, CType::I32, at, chip_.op);
        emit(COp::Const, CType::I64, text(s.text), 0);
        emit(COp::Copy, CType::I32, std::min<int>(static_cast<int>(s.text.size()) + 1, t->count), chip_.mem * 2 * static_cast<double>(s.text.size()));
        emit(COp::Pop, CType::I32, 0, 0);
        return;
    }
    if ((t->is != W::Array && t->is != W::Struct) || !is("{")) {
        if (t->is == W::Array) cStop(peek(), "The values of an array stand in { }");
        const CToken from = peek();
        const bool curly = accept("{");
        CTreeP v = assignment();
        emitValue(*set(place1(t), t->ref ? bind(std::move(v), t, from) : std::move(v), from));
        emit(COp::Pop, CType::I32, 0, 0);
        if (curly) expect("}", "after a value");
        return;
    }
    if (hasConstructor(t)) return build(place1(t), true);
    expect("{", "before the values of an array or a struct");
    const int most = t->is == W::Array ? t->count : static_cast<int>(t->fields->fields.size());
    for (int k = 0; !is("}"); ++k) {
        if (k >= most) cStop(peek(), "There are more values than the " + std::to_string(most) + " there is room for");
        if (t->is == W::Array) {
            localValue(t->of, at + k * size(t->of, peek()));
        } else {
            const CStruct::Field& f = t->fields->fields[static_cast<size_t>(k)];
            localValue(f.what, at + f.at);
        }
        if (!accept(",")) break;
    }
    expect("}", "after the values");
}

/// What auto stands for: the type of the value that follows its =, which is read again afterwards.
const CWhat* CMaker::typeOfValue(const CWhat* t, const CToken& name) {
    if (!is("=")) cStop(name, "auto needs a value, whose type it takes");
    const size_t from = p_;
    take();
    CTreeP v = assignment();
    p_ = from;
    if (t->ref) return reference(v->what, t->refConst);
    return value(std::move(v))->what;
}

void CMaker::declaration() {
    const Said said = typeWords();
    if (accept(";")) return;
    do {
        CToken name;
        const CWhat* t = declarator(said.what, name, nullptr, said.constant);
        if (name.text.empty()) cStop(peek(), "A name is expected here");
        if (said.isAuto) t = typeOfValue(t, name);
        if (said.isTypedef) {
            add(name, CName::Is::Type, t);
            continue;
        }
        if (t->is == W::Void) cStop(name, "A variable cannot be void");
        if (t->is == W::Function) cStop(name, "A function cannot stand inside another one");
        if (said.isStatic) {
            CName& n = add(name, CName::Is::Global, t);
            n.constant = said.constant && t->is != W::Pointer;
            globalValue(n);
            continue;
        }
        const bool bracket = is("(") && hasConstructor(t);   // Flasher led(12)
        const bool equals = accept("="), round = !equals && !bracket && accept("(");
        const bool values = equals || round || (is("{") && t->is != W::Void);
        if (t->ref && !values) cStop(name, "A reference needs the variable it stands for: int& " + name.text + " = x;");
        if (t->is == W::Array && t->count < 0) {
            if (!values) cStop(name, "The size of " + name.text + " is missing");
            t = array(t->of, countValues(t));
        }
        const int bytes = size(t, name), at = placeLocal(bytes);
        const auto close = [&] {
            if (round) expect(")", "after a value");
        };
        if (values && t->is == W::Number && said.constant && !is("{")) {   // const int led = 13: its number wherever it is used
            CTreeP v = cast(assignment(), t, false);
            close();
            CName& n = add(name, CName::Is::Local, t);
            n.at = at, n.constant = true;
            if (isConstant(*v)) {
                n.known = true, n.value = v->value, n.real = v->real;
            } else {
                emitValue(*v);
                emit(COp::StoreLocal, t->number, at, chip_.op * words(t->number));
                emit(COp::Pop, t->number, 0, 0);
            }
            continue;
        }
        if ((values && is("{")) || (!values && (holdsText(t) || builds(t)))) {
            emit(COp::Const, CType::I64, bytes, 0);
            emit(COp::Zero, CType::I32, at, chip_.mem * bytes / chip_.word);
        }
        if (values) {
            localValue(t, at);
            close();
        } else if (bracket || builds(t)) {
            CTreeP e = node(Is::Local, t, name);
            e->value = at;
            build(std::move(e), bracket);
        }
        CName& n = add(name, CName::Is::Local, t);
        n.at = at, n.constant = said.constant && t->is != W::Pointer;
    } while (accept(","));
    expect(";", "at the end of a declaration");
}

void CMaker::block() {
    const CToken from = peek();
    expect("{", "at the start of a body");
    scopes_.emplace_back();
    tags_.emplace_back();
    const int frame = frame_;
    while (!is("}")) {
        if (peek().kind == Kind::End) cStop(from, "This { has no } that closes it");
        statement();
    }
    take();
    frame_ = frame;
    scopes_.pop_back();
    tags_.pop_back();
}

void CMaker::patch(std::vector<int>& list, int to) {
    for (const int k : list) out_->steps[static_cast<size_t>(k)].n = to - k;
    list.clear();
}

CTreeP CMaker::condition(const char* what) {
    expect("(", what);
    CTreeP c = truth(expression());
    expect(")", "after a condition");
    if (c->is == Is::Assign && c->b->is == Is::Int) warn(c->token, "= sets a value; to compare use ==");
    return c;
}

void CMaker::statement() {
    const CToken at = peek();
    line_ = at.line;
    const auto here = [&] { return static_cast<int>(out_->steps.size()); };
    const auto test = [&](const CTree& c, COp op) {
        emitValue(c);
        if (c.what->is == W::Number && cFloat(c.what->number)) emit(COp::ToInt, CType::Bool, 0, 0);
        return emitJump(op);
    };
    if (is("{")) return block();
    if (accept(";")) return;
    if (at.kind != Kind::Name) {
        emitDrop(expression());
        return expect(";", "at the end of the line");
    }
    if (at.text != "word" && at.text != "case" && is(":", 1) && at.text != "default") {   // a place for goto
        p_ += 2;
        if (!labels_.emplace(at.text, here()).second) cStop(at, "The place " + at.text + ": exists already");
        return;
    }
    if (startsType()) return declaration();
    if (at.text == "if") {
        take();
        const CTreeP c = condition("after if");
        if (is(";")) warn(peek(), "This ; ends the if: nothing depends on the condition");
        std::vector<int> no = { test(*c, COp::IfNot) };
        scopes_.emplace_back();
        statement();
        scopes_.pop_back();
        if (word("else")) {
            take();
            std::vector<int> end = { emitJump(COp::Jump) };
            patch(no, here());
            statement();
            patch(end, here());
        }
        patch(no, here());
        return;
    }
    std::vector<int> breaks, continues;
    if (at.text == "while" || at.text == "do" || at.text == "for") {
        take();
        scopes_.emplace_back();
        const int frame = frame_;
        breaks_.push_back(&breaks), continues_.push_back(&continues);
        const int top = here();
        const auto back = [&](int to) {
            line_ = at.line;
            const int j = emitJump(COp::Jump);
            out_->steps[static_cast<size_t>(j)].n = to - j;
        };
        if (at.text == "while") {
            const CTreeP c = condition("after while");
            if (!(c->is == Is::Int && c->value != 0)) breaks.push_back(test(*c, COp::IfNot));
            statement();
            patch(continues, top);
            back(top);
        } else if (at.text == "do") {
            statement();
            if (!word("while")) cStop(peek(), "while (condition); is missing after the body of do");
            take();
            patch(continues, here());
            const CTreeP c = condition("after while");
            expect(";", "after do ... while ( )");
            const int j = test(*c, COp::If);
            out_->steps[static_cast<size_t>(j)].n = top - j;
        } else {
            expect("(", "after for");
            bool range = false;
            for (size_t k = p_, depth = 0; k < t_.size() && startsType(); ++k) {
                if (t_[k].kind != Kind::Sign) continue;
                const std::string& s = t_[k].text;
                if (s == ";" || s == "?" || (s == ")" && depth == 0)) break;
                depth += s == "(" ? 1 : s == ")" ? static_cast<size_t>(-1) : 0;
                range = range || (s == ":" && depth == 0);
            }
            if (range) {
                rangeFor();
                patch(breaks, here());
                breaks_.pop_back(), continues_.pop_back();
                frame_ = frame;
                scopes_.pop_back();
                return;
            }
            if (startsType()) {
                declaration();
            } else {
                if (!is(";")) emitDrop(expression());
                expect(";", "after the first part of for");
            }
            const int again = here();
            if (!is(";")) {
                const CTreeP c = truth(expression());
                breaks.push_back(test(*c, COp::IfNot));
            }
            expect(";", "after the condition of for");
            CTreeP next;
            if (!is(")")) next = expression();
            expect(")", "after the three parts of for");
            statement();
            patch(continues, here());
            if (next != nullptr) emitDrop(std::move(next));
            back(again);
        }
        patch(breaks, here());
        breaks_.pop_back(), continues_.pop_back();
        frame_ = frame;
        scopes_.pop_back();
        return;
    }
    if (at.text == "switch") return switchOf();
    if (at.text == "case" || at.text == "default") {
        take();
        if (switches_.empty()) cStop(at, at.text + " stands only inside a switch");
        Switch& s = *switches_.back();
        if (at.text == "default") {
            s.other = here();
        } else {
            const std::int64_t v = constant("The value of a case");
            for (const Case& c : s.cases)
                if (c.value == v) cStop(at, "This switch has a case " + std::to_string(v) + " already");
            s.cases.push_back({ v, here() });
        }
        return expect(":", "after a case");
    }
    if (at.text == "break" || at.text == "continue") {
        take();
        std::vector<std::vector<int>*>& list = at.text == "break" ? breaks_ : continues_;
        if (list.empty()) cStop(at, at.text + " stands only inside a loop" + (at.text == "break" ? " or a switch" : ""));
        list.back()->push_back(emitJump(COp::Jump));
        return expect(";", "at the end of the line");
    }
    if (at.text == "return") {
        take();
        const CWhat* const t = functions_[static_cast<size_t>(function_)].what->of;
        if (!is(";")) {
            if (t->is == W::Void) cStop(peek(), "This function is void: it returns no value");
            emitValue(*cast(expression(), t, false));
        } else if (t->is != W::Void) {
            cStop(at, "This function returns " + named(t) + ": a value is missing after return");
        }
        emit(COp::Return, CType::I32, 0, chip_.call / 2);
        return expect(";", "at the end of the line");
    }
    if (at.text == "goto") {
        take();
        const CToken to = take();
        gotos_.push_back({ to, emitJump(COp::Jump) });
        return expect(";", "at the end of the line");
    }
    if (at.text == "else") cStop(at, "This else has no if before it; check the ; and { } above");
    if (at.text == "asm" || at.text == "__asm__" || at.text == "__asm") cStop(at, "Assembler is not supported");
    emitDrop(expression());
    expect(";", "at the end of the line");
}

/// The value goes to a variable of its own; the comparisons stand after the body.
void CMaker::switchOf() {
    const CToken at = take();
    CTreeP v = condition("after switch");
    if (v->what->is != W::Number || cFloat(v->what->number)) cStop(at, "switch needs a whole number");
    const CType t = v->what->number;
    const int frame = frame_, keep = placeLocal(cSize(t));
    emitValue(*v);
    emit(COp::StoreLocal, t, keep, chip_.op);
    emit(COp::Pop, t, 0, 0);
    std::vector<int> toTests = { emitJump(COp::Jump) }, breaks;
    Switch s;
    switches_.push_back(&s);
    breaks_.push_back(&breaks);
    if (!is("{")) cStop(peek(), "The cases of a switch stand in { }");
    block();
    breaks_.pop_back();
    switches_.pop_back();
    breaks.push_back(emitJump(COp::Jump));
    const auto here = [&] { return static_cast<int>(out_->steps.size()); };
    patch(toTests, here());
    line_ = at.line;
    for (const Case& c : s.cases) {
        emit(COp::LoadLocal, t, keep, 0);
        emit(COp::Const, CType::I64, cCut(c.value, t), 0);
        emit(COp::Eq, t, 0, chip_.op * words(t));
        const int j = emitJump(COp::If);
        out_->steps[static_cast<size_t>(j)].n = c.at - j;
    }
    if (s.other >= 0) {
        const int j = emitJump(COp::Jump);
        out_->steps[static_cast<size_t>(j)].n = s.other - j;
    }
    patch(breaks, here());
    frame_ = frame;
}

}  // namespace ohm::sim
