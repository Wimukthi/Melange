// src/core/sim_c_make.h - the compiler of sim_c.h from the inside: types, names, the tree of an expression, and the
// class that reads tokens and writes steps.  Files: sim_c_types.cpp (declarations), sim_c_expr.cpp (reading
// expressions), sim_c_tree.cpp (their types and constants), sim_c_emit.cpp (their steps), sim_c_say.cpp
// (statements), sim_c_names.cpp (names, the library), sim_c_call.cpp (calls), sim_c_class.cpp (classes, references),
// sim_c_string.cpp (String), sim_c_values.cpp (first values), sim_c_make.cpp (the whole).
#pragma once
#include <deque>
#include <memory>
#include <set>
#include "sim_c_lex.h"

namespace ohm::sim {

struct CStruct;
struct CWhat {   ///< a type
    enum class Is { Void, Number, Pointer, Array, Struct, Function, String } is = Is::Void;
    CType number = CType::I16;
    bool character = false;                          ///< char: Serial.print() writes it as a letter
    const CWhat* of = nullptr;                       ///< pointer, array: to; function: what it returns
    int count = 0;                                   ///< array; -1: from its values
    const CStruct* fields = nullptr;
    std::vector<const CWhat*> params;
    std::vector<size_t> defaults;                    ///< function: per parameter the token its default value begins at, 0: none
    bool ref = false, refConst = false;              ///< pointer: a reference; to something that does not change
};
struct CStruct {
    struct Field {
        std::string name;
        const CWhat* what;
        int at;
        size_t init = 0;                             ///< the token its first value begins at, 0: none
    };
    std::string name;
    std::vector<Field> fields;
    int size = 0;
    bool complete = false;
    const CWhat* base = nullptr;                     ///< the struct it goes on from, whose fields it begins with
};
struct CName {   ///< what a name stands for
    enum class Is { Local, Global, Function, Type, Number } is = Is::Local;
    std::string name;
    const CWhat* what = nullptr;
    int at = 0;                                      ///< its address, place in the frame, or function
    bool constant = false, known = false;            ///< known: a const number whose value is in `value` or `real`
    std::int64_t value = 0;
    double real = 0;
    int line = 0;
    std::vector<int> more;                           ///< functions of the same name
};
struct CTree {
    enum class Is { Int, Real, Global, Local, At, Register, Function, One, Two, Assign, Change, Step, Choose, Both, Either, Call, CallAt, Library, Cast, Comma } is = Is::Int;
    const CWhat* what = nullptr;
    std::int64_t value = 0;                          ///< Int; Global, Local: the address; Register, Function, Library: which; Step: by how much
    double real = 0;
    COp op = COp::Halt;                              ///< One, Two, Change
    bool after = false;                              ///< Step: x++, its value is the old one
    const CName* name = nullptr;
    std::unique_ptr<CTree> a, b, c;
    std::vector<std::unique_ptr<CTree>> args;
    CToken token;                                    ///< where it is, for problems
};
using CTreeP = std::unique_ptr<CTree>;

inline bool cFloat(CType t) { return t == CType::F32 || t == CType::F64; }
inline bool cSigned(CType t) { return t == CType::I8 || t == CType::I16 || t == CType::I32 || t == CType::I64; }
int cSize(CType t);
std::int64_t cCut(std::int64_t v, CType t);          ///< v as a number of this type holds it

class CMaker {
public:
    CMaker(const CChip& chip, std::vector<CToken> tokens, std::vector<CProblem>& problems);
    std::shared_ptr<CCode> make();

private:
    // ---- tokens
    const CToken& peek(size_t ahead = 0) const { return t_[std::min(p_ + ahead, t_.size() - 1)]; }
    const CToken& take() { return t_[p_ + 1 < t_.size() ? p_++ : p_]; }
    bool is(const char* sign, size_t ahead = 0) const { return peek(ahead).kind == CToken::Kind::Sign && peek(ahead).text == sign; }
    bool word(const char* w, size_t ahead = 0) const { return peek(ahead).kind == CToken::Kind::Name && peek(ahead).text == w; }
    bool accept(const char* sign);
    void expect(const char* sign, const char* where);
    void skipBody();                                 ///< past the } of the { it stands at
    void warn(const CToken& t, const std::string& text);
    void neverCalled(const CToken& t);   ///< warns that a chip's own interrupts do not come

    // ---- types and names
    const CWhat* number(CType t, bool character = false);
    const CWhat* pointer(const CWhat* to);
    const CWhat* array(const CWhat* of, int count);
    int size(const CWhat* t, const CToken& at) const;
    std::string named(const CWhat* t) const;         ///< for people: "int", "char*"
    CType intType() const { return chip_.intSize == 2 ? CType::I16 : CType::I32; }
    CType uintType() const { return chip_.intSize == 2 ? CType::U16 : CType::U32; }
    CType pointerType() const { return chip_.pointerSize == 2 ? CType::U16 : CType::U32; }
    CType doubleType() const { return chip_.doubleSize == 4 ? CType::F32 : CType::F64; }
    CType typeOf(const CWhat* t) const;              ///< of a value in a slot: a number's, else a pointer's
    bool startsType() const;
    struct Said {
        const CWhat* what = nullptr;
        bool constant = false, isAuto = false, isTypedef = false, isStatic = false, isExtern = false;
    };
    Said typeWords();
    const CWhat* structOrEnum();
    const CWhat* declarator(const CWhat* t, CToken& name, std::vector<CToken>* paramNames, bool constant = false);
    const CWhat* typeName();
    CName* find(const std::string& name);
    CName& add(const CToken& at, CName::Is is, const CWhat* what);
    int place(int bytes, const CToken& at);          ///< room among the variables
    int placeLocal(int bytes);
    int text(const std::string& s);                  ///< a text's address

    void topLevel(bool first);
    void function(const CToken& name, const CWhat* what, const std::vector<CToken>& params, bool first);
    void globalValue(CName& n);
    void globalAt(const CWhat* t, int at, bool fixed);
    void putConstant(const CWhat* t, int at, CTreeP v, bool fixed);
    void localValue(const CWhat* t, int at);
    int countValues(const CWhat* t) const;
    void declaration();

    // ---- statements
    void statement();
    void block();
    void switchOf();
    CTreeP condition(const char* what);
    void patch(std::vector<int>& list, int to);

    // ---- expressions
    CTreeP expression();
    CTreeP assignment();
    CTreeP choice();
    CTreeP binary(int level);
    CTreeP unary();
    CTreeP postfix();
    CTreeP primary();
    CTreeP library(CLib f, const CToken& at);
    CTreeP serial(const CToken& at);
    CTreeP callOf(CTreeP f, const CToken& at);
    CTreeP named(const CToken& t);                   ///< the value of a name, or a null pointer

    // ---- C++ (sim_c_class.cpp)
    struct Args {
        std::vector<CTreeP> values;
        std::vector<CToken> at;
        CToken end;
    };
    const CWhat* reference(const CWhat* to, bool constant);
    bool same(const CWhat* a, const CWhat* b) const; ///< also between the two times the tokens are gone through
    bool isA(const CWhat* a, const CWhat* base) const;
    size_t later(bool comma);                        ///< past an expression, up to its , ; or ); where it began
    bool isFunctionHere() const;                     ///< the ( here begins parameters, not values
    Args arguments();
    std::vector<int> methods(const CStruct* s, const std::string& name) const;   ///< of it, or of its base
    int pick(const std::vector<int>& of, const Args& args, const std::string& name) const;
    CTreeP callTo(int function, CTreeP self, Args args, const CToken& at, const std::string& name);
    CTreeP handOver(CTreeP v, const CWhat* t, const CToken& at);   ///< a value as a parameter of type t takes it
    CTreeP bind(CTreeP v, const CWhat* ref, const CToken& at);     ///< the address a reference gets
    CTreeP spare(const CWhat* t, const CToken& at);  ///< a variable without a name
    CTreeP clone(const CTree& e) const;
    CTreeP self(const CToken& at);                   ///< *this
    CTreeP member(CTreeP e, const CToken& name);     ///< a field, or a call of a method
    CTreeP make(const CWhat* t, const CToken& at);   ///< int(x), String(x), Flasher(1, 2)
    bool hasConstructor(const CWhat* t) const;
    bool builds(const CWhat* t) const;               ///< whether a new one has something to run
    bool holdsText(const CWhat* t) const;
    void build(CTreeP place, bool values);           ///< runs it; `values`: they stand here, in ( ) or { }
    void buildFields(const CStruct& s, const CTree& place, const std::map<std::string, size_t>& values);
    std::map<std::string, size_t> fieldValues();     ///< Flasher(int p) : pin(p), on(false)
    void classBody(CStruct& s, const CToken& name);
    const CStruct* classOf(const std::string& function) const;
    void atStart(size_t from);                       ///< the steps from here on run when the program starts
    void rangeFor();
    const CWhat* typeOfValue(const CWhat* t, const CToken& name);

    // ---- String (sim_c_string.cpp)
    char kindOf(const CWhat* t) const;               ///< for printing: i, u, f, c, s, 0 when it cannot be
    CTreeP builtin(CLib f, const CToken& at, CTreeP a, CTreeP b = nullptr, CTreeP c = nullptr);
    CTreeP toText(CTreeP e, CTreeP how = nullptr);
    CTreeP letters(CTreeP e, const CToken& at);      ///< a String as a char*
    CTreeP textMethod(CTreeP s, const CToken& name);
    std::int64_t constant(const char* what);

    // ---- their types and constants (sim_c_tree.cpp)
    CTreeP node(CTree::Is is, const CWhat* what, const CToken& at) const;
    CTreeP integer(std::int64_t v, const CWhat* t, const CToken& at);
    CTreeP value(CTreeP e);                          ///< an array as a pointer, a known const as its number
    CTreeP cast(CTreeP e, const CWhat* t, bool asked);
    CTreeP two(COp op, CTreeP a, CTreeP b, const CToken& at);
    CTreeP one(COp op, CTreeP a, const CToken& at);
    CTreeP truth(CTreeP e);                          ///< for a condition: a number
    CTreeP at(CTreeP pointer, const CToken& at);
    CTreeP field(CTreeP e, const CToken& name);
    CTreeP addressOf(CTreeP e, const CToken& at);
    CTreeP set(CTreeP to, CTreeP v, const CToken& at);
    CTreeP change(COp op, CTreeP to, CTreeP v, const CToken& at);
    CTreeP step(CTreeP e, int by, bool after, const CToken& at);
    void needsPlace(const CTree& e, const CToken& at) const;
    bool isConstant(const CTree& e) const { return e.is == CTree::Is::Int || e.is == CTree::Is::Real; }

    // ---- steps (sim_c_emit.cpp)
    int emit(COp op, CType t, std::int64_t n, double cycles);
    int words(CType t) const { return (cSize(t) + chip_.word - 1) / chip_.word; }
    double cost(COp op, CType t) const;
    void emitValue(const CTree& e);
    void emitAddress(const CTree& e);
    void emitDrop(CTreeP e);                         ///< for what it does; its value is not wanted
    void emitNumber(const CTree& e);
    void emitStore(const CTree& to);
    void emitCopy(const CTree& to, const CTree& from);
    int emitJump(COp op) { return emit(op, CType::I32, 0, chip_.branch); }

    const CChip& chip_;
    std::vector<CToken> t_;
    size_t p_ = 0;
    std::vector<CProblem>& problems_;
    std::shared_ptr<CCode> out_;
    std::deque<CWhat> whats_;
    std::deque<CStruct> structs_;
    std::deque<CName> names_;
    std::vector<std::map<std::string, CName*>> scopes_;
    std::vector<std::map<std::string, const CWhat*>> tags_;
    std::map<std::string, int> texts_;
    struct Function {
        const CWhat* what = nullptr;
        bool made = false;
        int line = 0;
        std::vector<size_t> defaults;
    };
    std::vector<Function> functions_;                ///< as out_->functions
    struct Late {                                    ///< a global's value that is worked out when the program starts
        std::vector<CStep> steps;
        std::vector<int> lines;
    };
    std::vector<Late> late_;

    bool first_ = true;
    const CStruct* class_ = nullptr;                 ///< whose method is being made
    int function_ = -1, frame_ = 0, line_ = 1;
    int latch_ = -1;                 ///< the register whose latch is read rather than its pins (an 8051 that changes a port)
    int whole(std::int64_t reg) const {   ///< the register that a name of one bit belongs to
        const CChip::Register& r = chip_.registers[static_cast<size_t>(reg)];
        return r.of >= 0 ? r.of : static_cast<int>(reg);
    }
    std::vector<std::vector<int>*> breaks_, continues_;
    struct Case {
        std::int64_t value;
        int at;
    };
    struct Switch {
        std::vector<Case> cases;
        int other = -1;
    };
    std::vector<Switch*> switches_;
    std::map<std::string, int> labels_;
    std::vector<std::pair<CToken, int>> gotos_;
};

}  // namespace ohm::sim
