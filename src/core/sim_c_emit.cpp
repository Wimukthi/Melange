// src/core/sim_c_emit.cpp - the steps of a C expression (sim_c_make.h), each with the cycles it takes on the chip:
// about what a compiler's code for it would, with small variables kept in registers.
#include "sim_c_make.h"

#include <algorithm>
#include <bit>

namespace ohm::sim {

using Is = CTree::Is;
using W = CWhat::Is;

int CMaker::emit(COp op, CType t, std::int64_t n, double cycles) {
    CStep s;
    s.op = op, s.type = t;
    s.cycles = static_cast<std::uint16_t>(std::clamp(cycles + 0.5, 0.0, 65535.0));
    if (n < INT32_MIN || n > INT32_MAX) {
        s.op = COp::Big;
        s.n = static_cast<std::int32_t>(out_->big.size());
        out_->big.push_back(n);
    } else {
        s.n = static_cast<std::int32_t>(n);
    }
    out_->steps.push_back(s);
    out_->lines.push_back(line_);
    return static_cast<int>(out_->steps.size()) - 1;
}

double CMaker::cost(COp op, CType t) const {
    const double w = words(t);
    switch (op) {
        case COp::Mul: return chip_.mul * w * w;
        case COp::Div: case COp::Mod: return chip_.div * std::max(1.0, static_cast<double>(cSize(t)) / chip_.intSize);
        case COp::FAdd: case COp::FSub: return chip_.fadd;
        case COp::FMul: return chip_.fmul;
        case COp::FDiv: return chip_.fdiv;
        case COp::FLt: case COp::FLe: case COp::FEq: case COp::FNe: case COp::ToFloat: case COp::ToFloatU: case COp::ToInt: return chip_.fadd / 2;
        default: return chip_.op * w;
    }
}

void CMaker::emitNumber(const CTree& e) {
    if (e.is == Is::Int) {
        emit(COp::Const, CType::I64, e.value, 0);
        return;
    }
    CStep s;
    s.op = COp::Big;
    s.n = static_cast<std::int32_t>(out_->big.size());
    out_->big.push_back(std::bit_cast<std::int64_t>(e.real));
    out_->steps.push_back(s);
    out_->lines.push_back(line_);
}

void CMaker::emitAddress(const CTree& e) {
    if (e.is == Is::Global) emit(COp::Const, CType::I64, e.value, 0);
    else if (e.is == Is::Local) emit(COp::Lea, CType::I32, e.value, chip_.op);
    else if (e.is == Is::At) emitValue(*e.a);
    else cStop(e.token, "This has no place in memory");
}

/// The value on top goes to a variable and stays on top.
void CMaker::emitStore(const CTree& to) {
    const CType t = typeOf(to.what);
    if (to.is == Is::Local) emit(COp::StoreLocal, t, to.value, chip_.op * words(t));
    else if (to.is == Is::Global) emit(COp::StoreGlobal, t, to.value, chip_.mem * words(t));
    else emit(COp::RegStore, t, to.value, chip_.io);
}

namespace {

/// From a value of one type to another; the steps, of which there may be none.
COp conversion(CType from, CType to) {
    if (cFloat(from)) return cFloat(to) ? (to == CType::F32 && from == CType::F64 ? COp::Cut : COp::Halt) : COp::ToInt;
    if (cFloat(to)) return from == CType::U64 ? COp::ToFloatU : COp::ToFloat;
    const bool holds = cSize(to) > cSize(from) ? cSigned(to) || !cSigned(from) : to == from;
    return holds || from == CType::Bool ? COp::Halt : COp::Cut;
}

}  // namespace

void CMaker::emitValue(const CTree& e) {
    line_ = e.token.line;
    const CType t = e.what->is == W::Void || e.what->is == W::Struct || e.what->is == W::Array || e.what->is == W::Function ? pointerType() : typeOf(e.what);
    switch (e.is) {
        case Is::Int: case Is::Real: return emitNumber(e);
        case Is::Function: emit(COp::Const, CType::I64, e.value + 1, 0); return;
        case Is::Global: case Is::Local:
            if (e.op == COp::Lea || e.what->is == W::Struct) return emitAddress(e);
            if (e.is == Is::Local) emit(COp::LoadLocal, t, e.value, 0);
            else emit(COp::LoadGlobal, t, e.value, chip_.mem * words(t));
            return;
        case Is::At:
            emitValue(*e.a);
            if (e.what->is != W::Struct) emit(COp::Load, t, 0, chip_.mem * words(t));
            return;
        case Is::Register: emit(COp::RegLoad, latch_ == whole(e.value) ? CType::Bool : t, e.value, chip_.io); return;
        case Is::One:
            emitValue(*e.a);
            emit(e.op, t, 0, cost(e.op, typeOf(e.a->what)));
            return;
        case Is::Two:
            emitValue(*e.a);
            emitValue(*e.b);
            line_ = e.token.line;
            emit(e.op, e.what->is == W::Pointer ? pointerType() : static_cast<CType>(e.value), 0, cost(e.op, e.what->is == W::Pointer ? pointerType() : static_cast<CType>(e.value)));
            return;
        case Is::Cast: {
            emitValue(*e.a);
            if (e.what->is == W::Void) {
                if (e.a->what->is != W::Void) {
                    emit(COp::Pop, t, 0, 0);
                }
                return;
            }
            const CType from = typeOf(e.a->what);
            if (const COp op = conversion(from, t); op != COp::Halt) emit(op, t, 0, op == COp::Cut ? 0 : cost(op, t));
            return;
        }
        case Is::Assign:
            if (e.what->is == W::Struct) {
                emitAddress(*e.a);
                emitValue(*e.b);
                emit(COp::Copy, t, size(e.what, e.token), chip_.mem * 2 * size(e.what, e.token) / chip_.word);
                return;
            }
            if (e.a->is == Is::At) {
                emitValue(*e.a->a);
                emitValue(*e.b);
                line_ = e.token.line;
                emit(COp::Store, t, 0, chip_.mem * words(t));
                return;
            }
            if (chip_.weakHigh && e.a->is == Is::Register) latch_ = whole(e.a->value);   // LED = !LED on an 8051: its latch, not the pin
            emitValue(*e.b);
            latch_ = -1;
            line_ = e.token.line;
            emitStore(*e.a);
            return;
        case Is::Change: {
            const CType common = static_cast<CType>(e.value);
            const bool far = e.a->is == Is::At;
            if (far) {
                emitValue(*e.a->a);
                emit(COp::Dup, t, 0, 0);
                emit(COp::Load, t, 0, chip_.mem * words(t));
            } else {
                if (chip_.weakHigh && e.a->is == Is::Register) latch_ = whole(e.a->value);
                emitValue(*e.a);
                latch_ = -1;
            }
            if (const COp op = conversion(t, common); op != COp::Halt) emit(op, common, 0, op == COp::Cut ? 0 : cost(op, common));
            emitValue(*e.b);
            line_ = e.token.line;
            emit(e.op, common, 0, cost(e.op, common));
            if (const COp op = conversion(common, t); op != COp::Halt) emit(op, t, 0, op == COp::Cut ? 0 : cost(op, t));
            if (far) emit(COp::Store, t, 0, chip_.mem * words(t));
            else emitStore(*e.a);
            return;
        }
        case Is::Step: {
            if (e.a->is == Is::Register) {
                emit(COp::RegLoad, chip_.weakHigh ? CType::Bool : t, e.a->value, chip_.io);
                emit(COp::Const, CType::I64, e.value, 0);
                emit(COp::Add, t, 0, chip_.op);
                emit(COp::RegStore, t, e.a->value, chip_.io);
            } else {
                emitAddress(*e.a);
                emit(COp::Step, t, e.value, cFloat(t) ? chip_.fadd : (e.a->is == Is::Local ? chip_.op : chip_.op + 2 * chip_.mem) * words(t));
            }
            if (!e.after) return;
            if (cFloat(t)) {
                CTree one;
                one.is = Is::Real, one.real = static_cast<double>(e.value);
                emitNumber(one);
                emit(COp::FSub, t, 0, 0);
            } else {
                emit(COp::Const, CType::I64, e.value, 0);
                emit(COp::Sub, t, 0, 0);
            }
            return;
        }
        case Is::Choose: {
            emitValue(*e.a);
            if (cFloat(typeOf(e.a->what))) emit(COp::ToInt, CType::Bool, 0, 0);
            const int no = emitJump(COp::IfNot);
            emitValue(*e.b);
            const int end = emitJump(COp::Jump);
            out_->steps[static_cast<size_t>(no)].n = static_cast<int>(out_->steps.size()) - no;
            emitValue(*e.c);
            out_->steps[static_cast<size_t>(end)].n = static_cast<int>(out_->steps.size()) - end;
            return;
        }
        case Is::Both: case Is::Either: {   // a && b: 0, or whether b
            const auto yes = [&](const CTree& k) {
                emitValue(k);
                emit(cFloat(typeOf(k.what)) ? COp::ToInt : COp::Cut, CType::Bool, 0, 0);
            };
            yes(*e.a);
            emit(COp::Dup, t, 0, 0);
            const int out = emitJump(e.is == Is::Both ? COp::IfNot : COp::If);
            emit(COp::Pop, t, 0, 0);
            yes(*e.b);
            out_->steps[static_cast<size_t>(out)].n = static_cast<int>(out_->steps.size()) - out;
            return;
        }
        case Is::Call: case Is::CallAt:
            for (const CTreeP& a : e.args) emitValue(*a);
            if (e.is == Is::CallAt) emitValue(*e.a);
            line_ = e.token.line;
            emit(e.is == Is::Call ? COp::Call : COp::CallAt, t, e.is == Is::Call ? e.value : static_cast<std::int64_t>(e.args.size()), chip_.call + chip_.op * static_cast<double>(e.args.size()));
            return;
        case Is::Library:
            for (const CTreeP& a : e.args) emitValue(*a);
            if (e.c != nullptr) emit(COp::Const, CType::I64, e.c->value, 0);
            line_ = e.token.line;
            // its type carries how many values are on the stack
            emit(COp::Built, static_cast<CType>(std::min<size_t>(e.args.size() + (e.c != nullptr ? 1 : 0), 255)), e.value, chip_.call);
            return;
        case Is::Comma:
            emitValue(*e.a);
            if (e.a->what->is != W::Void) emit(COp::Pop, t, 0, 0);
            emitValue(*e.b);
            return;
    }
}

void CMaker::emitDrop(CTreeP e) {
    if (e->is == Is::Step) e->after = false;
    const bool nothing = e->what->is == W::Void;
    const bool idle = e->is == Is::Int || e->is == Is::Real || e->is == Is::Two || e->is == Is::Local || e->is == Is::Function;
    if (idle) warn(e->token, e->is == Is::Function ? "This only names the function; to call it, write its brackets: " + e->token.text + "()" : e->is == Is::Two && e->op == COp::Eq ? "== compares; to set a value use =" : "This line works something out and does nothing with it");
    emitValue(*e);
    if (!nothing) emit(COp::Pop, CType::I32, 0, 0);
}

}  // namespace ohm::sim
