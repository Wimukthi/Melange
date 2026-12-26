// src/core/sim_c_make.cpp - compileC (sim_c.h): the functions, variables and statements of a C program.  The tokens are
// gone through twice: first for every function's name and parameters, then for the steps.  A mistake inside a function
// ends that function only, so that the others are still looked at.
#include "sim_c_make.h"

#include <algorithm>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;
using Kind = CToken::Kind;

CMaker::CMaker(const CChip& chip, std::vector<CToken> tokens, std::vector<CProblem>& problems)
    : chip_(chip), t_(std::move(tokens)), problems_(problems), out_(std::make_shared<CCode>()) {}

bool CMaker::accept(const char* sign) {
    if (!is(sign)) return false;
    take();
    return true;
}

void CMaker::expect(const char* sign, const char* where) {
    if (accept(sign)) return;
    const CToken& before = p_ > 0 ? t_[p_ - 1] : peek();   // a missing ; is at the end of what came before
    CToken at = before;
    at.column += static_cast<int>(before.text.size());
    const std::string found = peek().kind == Kind::End ? "the end of the program" : peek().kind == Kind::Text ? "a text" : peek().text;
    cStop(at, std::string(sign) + " is missing " + where + (found.empty() ? "" : ", before " + found));
}

void CMaker::skipBody() {
    const CToken from = peek();
    int depth = 0;
    do {
        const CToken& t = take();
        if (t.kind == Kind::End) cStop(from, "This { has no } that closes it");
        if (t.kind == Kind::Sign) depth += t.text == "{" ? 1 : t.text == "}" ? -1 : 0;
    } while (depth > 0);
}

void CMaker::warn(const CToken& t, const std::string& text) {
    for (const CProblem& p : problems_)
        if (p.line == t.line && p.text == text) return;
    if (t.origin.empty()) problems_.push_back({ t.line, t.column, text, true });   // a library's own are not the person's
}

void CMaker::neverCalled(const CToken& t) {
    warn(t, "This never runs here: the chip's own interrupts are not simulated. attachInterrupt(pin, function, FALLING) calls a function at an edge of a pin, everyMicros(1000, function) at an interval");
}

// ------------------------------------------------------------------------------------------- the whole

std::shared_ptr<CCode> CMaker::make() {
    for (const bool first : { true, false }) {
        first_ = first;
        p_ = 0;
        scopes_.assign(1, {});
        tags_.assign(1, {});
        out_->data.clear();
        out_->fixed.clear();
        out_->kinds.clear();
        out_->steps.clear();
        out_->lines.clear();
        late_.clear();
        texts_.clear();
        const std::vector<CProblem> before = problems_;
        if (!first)
            for (size_t k = 0; k < functions_.size(); ++k) {   // every function is known from the start
                CToken t;
                t.text = out_->functions[k].name, t.line = functions_[k].line;
                if (CName* const n = find(t.text)) n->more.push_back(static_cast<int>(k));
                else add(t, CName::Is::Function, functions_[k].what).at = static_cast<int>(k);
            }
        while (peek().kind != Kind::End) {
            function_ = -1, frame_ = 0;
            scopes_.resize(1);
            tags_.resize(1);
            topLevel(first);
        }
        if (first) problems_ = before;
    }
    const auto named1 = [&](const char* n) {
        for (size_t k = 0; k < out_->functions.size(); ++k)
            if (out_->functions[k].name == n) return static_cast<int>(k);
        return -1;
    };
    for (size_t k = 0; k < functions_.size(); ++k)
        if (!functions_[k].made) {
            CToken t;
            t.line = functions_[k].line;
            for (size_t o = 0; o < functions_.size(); ++o)
                if (functions_[o].made && out_->functions[o].name == out_->functions[k].name) cStop(t, out_->functions[k].name + " has other parameters in line " + std::to_string(functions_[o].line));
            cStop(t, "The function " + out_->functions[k].name + " is announced here but has no body anywhere");
        }
    const int setup = named1("setup"), loop = named1("loop"), main = named1("main");
    CToken top;
    if (main < 0 && loop < 0 && setup < 0) cStop(top, "A program needs a function main(), or setup() and loop()");
    if (main < 0 && loop < 0) cStop(top, "The function loop() is missing: void loop() { }");
    for (const int f : { main, setup, loop })
        if (f >= 0 && !out_->functions[static_cast<size_t>(f)].params.empty()) cStop(top, out_->functions[static_cast<size_t>(f)].name + "() takes no values: the chip starts it");
    line_ = 1;
    out_->start = static_cast<int>(out_->steps.size());
    for (const Late& l : late_) {
        out_->steps.insert(out_->steps.end(), l.steps.begin(), l.steps.end());
        out_->lines.insert(out_->lines.end(), l.lines.begin(), l.lines.end());
    }
    const auto call = [&](int f) {
        line_ = functions_[static_cast<size_t>(f)].line;
        emit(COp::Call, CType::I32, f, chip_.call);
        if (out_->functions[static_cast<size_t>(f)].returns) emit(COp::Pop, CType::I32, 0, 0);
    };
    if (main >= 0) {
        call(main);
        emit(COp::Halt, CType::I32, 0, 1);
        return out_;
    }
    if (setup >= 0) call(setup);
    const int again = static_cast<int>(out_->steps.size());
    call(loop);
    emit(COp::Jump, CType::I32, again - static_cast<int>(out_->steps.size()), chip_.branch);
    return out_;
}

void CMaker::topLevel(bool first) {
    if (accept(";")) return;
    if (word("ISR") && is("(", 1)) {   // ISR(INT0_vect) { }
        p_ += 2;
        CToken name = take();
        while (!is(")") && peek().kind != Kind::End) take();
        expect(")", "after the name of an interrupt");
        CWhat f;
        f.is = W::Function;
        whats_.push_back(CWhat());
        f.of = &whats_.back();
        whats_.push_back(f);
        name.text = "ISR(" + name.text + ")";
        neverCalled(name);
        function(name, &whats_.back(), {}, first);
        return;
    }
    if (word("template") || word("using") || word("namespace")) {
        if (word("using") && word("namespace", 1)) return (void) later(false), expect(";", "after using");
        cStop(peek(), peek().text + " is C++ that Melange does not know");
    }
    if (startsType() && is("::", 1)) {   // Flasher::Flasher(int pin) : pin(pin) { }
        if (is("~", 2)) return p_ += 6, skipBody();
        if (peek(2).text != peek().text) cStop(peek(), "A function needs its type first: void " + peek().text + "::" + peek(2).text + "()");
        whats_.push_back(CWhat());
        CToken name;
        std::vector<CToken> params;
        const CWhat* const nothing = &whats_.back();
        const CWhat* const t = declarator(nothing, name, &params);
        return function(name, t, params, first);
    }
    if (!startsType()) {
        if (peek().kind == Kind::Name && is("(", 1)) cStop(peek(), "Outside a function only declarations can stand; a function needs its type first: void " + peek().text + "()");
        cStop(peek(), peek().text == "}" ? "There is one } too many" : "Outside a function a line begins with a type, such as int; " + (peek().text.empty() ? "this" : peek().text) + " is none");
    }
    const Said said = typeWords();
    if (accept(";")) return;
    do {
        CToken name;
        std::vector<CToken> params;
        const CWhat* t = declarator(said.what, name, &params, said.constant);
        if (said.isAuto && !first) t = typeOfValue(t, name);
        if (name.text.empty()) cStop(peek(), "A name is expected here");
        if (said.isTypedef) {
            add(name, CName::Is::Type, t);
            continue;
        }
        if (t->is == W::Function) {
            function(name, t, params, first);
            if (t_[p_ - 1].text == "}") return;
            continue;
        }
        if (t->is == W::Void) cStop(name, "A variable cannot be void");
        if (t->ref) cStop(name, "A reference stands only inside a function or among its parameters");
        if (said.isExtern && !is("=")) continue;
        CName& n = add(name, CName::Is::Global, t);
        n.constant = said.constant && t->is != W::Pointer;
        const size_t from = p_;
        try {
            globalValue(n);
        } catch (const CStop&) {
            if (!first) throw;
            p_ = from;                   // it may use a function that comes later: the second time says what is wrong
            for (int depth = 0; peek().kind != Kind::End && !(depth == 0 && (is(";") || is(",")));) {
                const std::string c = take().text;
                depth += c == "{" || c == "(" || c == "[" ? 1 : c == "}" || c == ")" || c == "]" ? -1 : 0;
            }
        }
    } while (accept(","));
    expect(";", "at the end of a declaration");
}

void CMaker::function(const CToken& name, const CWhat* what, const std::vector<CToken>& params, bool first) {
    size_t k = 0;
    while (k < out_->functions.size() && (out_->functions[k].name != name.text || !same(functions_[k].what, what))) ++k;
    if (!first && k == out_->functions.size()) cStop(name, "This function cannot stand here");
    if (word("interrupt") && peek(1).kind == Kind::Int) {   // of an 8051: void tick(void) interrupt 1 using 2
        neverCalled(peek());
        while (!is("{") && peek().kind != Kind::End) take();
    }
    const CStruct* const of = classOf(name.text);
    if (of == nullptr && name.text.find("::") != std::string::npos) cStop(name, name.text.substr(0, name.text.find("::")) + " is no class");
    const bool body = is("{") || (of != nullptr && is(":"));
    if (first) {
        if (k == out_->functions.size()) {
            CFunction f;
            f.name = name.text;
            f.returns = what->of->is != W::Void;
            out_->functions.push_back(f);
            functions_.push_back({ what, false, name.line, what->defaults });
        }
        for (size_t d = 0; d < what->defaults.size(); ++d)
            if (what->defaults[d] != 0) functions_[k].defaults[d] = what->defaults[d];
        if (!body) return;
        if (functions_[k].made) cStop(name, "The function " + name.text + " exists already, from line " + std::to_string(functions_[k].line));
        functions_[k].what = what, functions_[k].made = true, functions_[k].line = name.line;
        (void) fieldValues();
        skipBody();
        return;
    }
    if (!body) return;
    const size_t values = p_;
    (void) fieldValues();
    const size_t tail = name.text.rfind("Handler");   // SysTick_Handler, EXTI0_IRQHandler
    if (tail != std::string::npos && tail > 0 && tail + 7 == name.text.size() && (name.text[tail - 1] == '_' || name.text[tail - 1] == 'Q')) neverCalled(name);
    for (int l = 0; l <= static_cast<int>(CLib::toupper); ++l)
        if (name.line > 0 && name.text == cLibrary(static_cast<CLib>(l)).name) warn(name, name.text + " takes the place of the function every program has");
    const size_t start = p_;
    const size_t steps = out_->steps.size();
    const int outer = function_;
    function_ = static_cast<int>(k), frame_ = 0, class_ = of;
    CFunction& f = out_->functions[k];
    f.at = static_cast<int>(steps);
    f.frame = 0;
    f.params.clear();
    scopes_.emplace_back();
    tags_.emplace_back();
    breaks_.clear(), continues_.clear(), switches_.clear(), labels_.clear(), gotos_.clear();
    try {
        if (of != nullptr) f.params.push_back({ placeLocal(chip_.pointerSize), pointerType() });   // this
        for (size_t a = 0; a < params.size(); ++a) {
            const CWhat* const t = what->params[a];
            const int at = placeLocal(cSize(typeOf(t)));
            f.params.push_back({ at, typeOf(t) });
            if (!params[a].text.empty()) add(params[a], CName::Is::Local, t->is == W::Struct ? reference(t, false) : t).at = at;
        }
        if (of != nullptr && name.text == of->name + "::" + of->name) {
            p_ = values;
            const std::map<std::string, size_t> given = fieldValues();
            line_ = name.line;
            buildFields(*of, *this->at(self(name), name), given);
        }
        block();
        for (const auto& [t, step] : gotos_) {
            const auto it = labels_.find(t.text);
            if (it == labels_.end()) cStop(t, "There is no place " + t.text + ": to go to");
            out_->steps[static_cast<size_t>(step)].n = it->second - step;
        }
        line_ = t_[p_ - 1].line;
        const bool ends = out_->steps.size() > steps && out_->steps.back().op == COp::Return;
        if (f.returns && !ends && f.name != "main") {
            const bool forever = out_->steps.size() > steps && out_->steps.back().op == COp::Jump && out_->steps.back().n < 0;
            if (!forever) warn(name, "The function " + name.text + " does not return a value at its end");
        }
        if (f.returns) emit(COp::Const, CType::I64, 0, 0);
        emit(COp::Return, CType::I32, 0, chip_.call / 2);
    } catch (const CStop& s) {
        problems_.push_back(s.problem);
        p_ = start;
        skipBody();
    }
    class_ = nullptr, function_ = outer;
    scopes_.resize(1);
}

CResult compileC(const std::string& text, const CChip& chip) {
    CResult r;
    try {
        std::vector<CToken> tokens = cTokens(text, chip, r.problems);
        CMaker m(chip, std::move(tokens), r.problems);
        r.code = m.make();
    } catch (const CStop& s) {
        r.problems.push_back(s.problem);
    } catch (const std::exception& e) {
        r.problems.push_back({ 1, 1, e.what(), false });
    }
    std::stable_sort(r.problems.begin(), r.problems.end(), [](const CProblem& a, const CProblem& b) { return a.line < b.line; });
    for (const CProblem& p : r.problems)
        if (!p.warning) r.code = nullptr;
    return r;
}

}  // namespace ohm::sim
