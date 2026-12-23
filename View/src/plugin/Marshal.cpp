// Command parameters and results, converted from the types in the command table.
#include "SdkHost.h"
#include "../core/Text.h"
#include <algorithm>
#include <cmath>

namespace pv::plugin {

namespace {

double number(const Arg& a) {
    if (auto* i = std::get_if<std::int32_t>(&a.v)) return *i;
    if (auto* d = std::get_if<double>(&a.v)) return *d;
    if (auto* v = std::get_if<Value>(&a.v)) return v->number;
    return 0;
}
ArrayValue array(PA_PluginParameters p, short i) {
    PA_Variable v = PA_GetVariableParameter(p, i);
    ArrayValue a;
    a.type = arrayType(PA_GetVariableKind(v));
    if (a.type == ArrayValue::Type::none || a.type == ArrayValue::Type::other) return a;
    for (PA_long32 k = 1, n = PA_GetArrayNbElements(v); k <= n; ++k) a.items.push_back(element(v, k));
    return a;
}
// Into the caller's array, which keeps its type when it can hold the values.
void setArray(PA_PluginParameters p, short i, const ArrayValue& a) {
    using T = ArrayValue::Type;
    PA_Variable v = PA_GetVariableParameter(p, i);
    T now = arrayType(PA_GetVariableKind(v));
    bool numbers = (now == T::integer || now == T::real) && (a.type == T::integer || a.type == T::real);
    bool replaced = now != a.type && !numbers;
    if (replaced) {
        if (now != T::none && now != T::other) return;                           // another type: the core has reported it
        v = PA_CreateVariable(arrayKind(a.type));
    }
    PA_ResizeArray(&v, PA_long32(a.items.size()));
    for (std::size_t k = 0; k < a.items.size(); ++k) setElement(v, PA_long32(k + 1), a.items[k]);
    PA_SetVariableParameter(p, i, v, replaced ? 1 : 0);
}
// Interpreted code gives the pointer itself, compiled code a variable that holds a handle to it, or nothing.
void setPointer(PA_PluginParameters p, short i, const std::string& name) {
    Var q = name.empty() ? Var() : pointerTo(name);
    bool found = q.kind() == eVK_Pointer && q.raw().uValue.fPointer && *q.raw().uValue.fPointer;
    void* slot = reinterpret_cast<void**>(p->fParameters)[i - 1];
    if (!slot) return;
    if (!PA_IsCompiled(0)) {
        *static_cast<PointerBlock*>(slot) = found ? **q.raw().uValue.fPointer : PointerBlock{};
        return;
    }
    auto* v = static_cast<PA_Variable*>(slot);
    if (v->fType != eVK_Pointer) return;
    if (v->uValue.fPointer && *v->uValue.fPointer) **v->uValue.fPointer = found ? **q.raw().uValue.fPointer : PointerBlock{};
    else if (found) v->uValue.fPointer = q.release().uValue.fPointer;
}
Arg argument(PA_PluginParameters p, short i, Kind kind) {
    switch (kind) {
        case Kind::integer: return {std::int32_t(PA_GetLongParameter(p, i))};
        case Kind::real: return {double(PA_GetDoubleParameter(p, i))};
        case Kind::text: { PA_Unistring* u = PA_GetStringParameter(p, i); return {u ? utf8(*u) : std::string()}; }
        case Kind::date: { short d = 0, m = 0, y = 0; PA_GetDateParameter(p, i, &d, &m, &y); return {dateValue(d, m, y)}; }
        case Kind::time: return {Value::ofTime(PA_GetTimeParameter(p, i))};
        case Kind::picture: { auto q = makePicture(pictureBytes(PA_GetPictureParameter(p, i))); return {q ? Value::ofPicture(q) : Value{}}; }
        case Kind::blob: {
            Bytes b(std::size_t(std::max<PA_long32>(0, PA_GetBlobParameter(p, i, nullptr))));
            if (!b.empty()) PA_GetBlobParameter(p, i, b.data());
            return {std::move(b)};
        }
        case Kind::array: return {array(p, i)};
        case Kind::pointer: { PA_Pointer q = PA_GetPointerParameter(p, i); return {Pointer{q ? pointedName(*q) : "", 0, 0}}; }
        default: return {};
    }
}
void output(PA_PluginParameters p, short i, Kind kind, const Arg& a) {
    switch (kind) {
        case Kind::integer: PA_SetLongParameter(p, i, PA_long32(number(a))); break;
        case Kind::real: PA_SetDoubleParameter(p, i, number(a)); break;
        case Kind::text:
            if (auto* s = std::get_if<std::string>(&a.v)) { std::u16string w = toUtf16(*s); if (PA_Unistring* u = PA_GetStringParameter(p, i)) PA_SetUnistring(u, unichars(w)); }
            break;
        case Kind::date: if (auto* v = std::get_if<Value>(&a.v)) { short d, m, y; dateParts(*v, d, m, y); PA_SetDateParameter(p, i, d, m, y); } break;
        case Kind::time: PA_SetTimeParameter(p, i, PA_long32(number(a))); break;
        case Kind::array: if (auto* v = std::get_if<ArrayValue>(&a.v)) setArray(p, i, *v); break;
        case Kind::pointer: if (auto* v = std::get_if<Pointer>(&a.v)) setPointer(p, i, v->variable); break;
        default: break;
    }
}
void result(PA_PluginParameters p, Kind kind, const Arg& a) {
    auto* v = std::get_if<Value>(&a.v);
    switch (kind) {
        case Kind::integer: PA_ReturnLong(p, PA_long32(number(a))); break;
        case Kind::real: PA_ReturnDouble(p, number(a)); break;
        case Kind::text: { auto* s = std::get_if<std::string>(&a.v); std::u16string w = s ? toUtf16(*s) : std::u16string(); PA_ReturnString(p, unichars(w)); break; }
        case Kind::date: { short d = 0, m = 0, y = 0; if (v) dateParts(*v, d, m, y); PA_ReturnDate(p, d, m, y); break; }
        case Kind::time: PA_ReturnTime(p, PA_long32(number(a))); break;
        case Kind::picture: { auto q = v ? v->picture() : nullptr; PA_ReturnPicture(p, q ? makePicture4D(q->bytes) : nullptr); break; }
        case Kind::blob: { auto* b = std::get_if<Bytes>(&a.v); PA_ReturnBlob(p, b ? const_cast<std::uint8_t*>(b->data()) : nullptr, b ? PA_long32(b->size()) : 0); break; }
        case Kind::object: {                                                      // JSON; Null after an error
            auto* s = std::get_if<std::string>(&a.v);
            Var o = s ? parseJson(*s) : Var();
            PA_ReturnObject(p, o.kind() == eVK_Object ? PA_GetObjectVariable(o.release()) : nullptr);
            break;
        }
        default: break;
    }
}

}  // namespace

void dispatch(std::int32_t selector, PluginBlock* params) {
    const auto& table = commandTable();
    if (selector < 2 || std::size_t(selector - 2) >= table.size()) return;
    ProgramAction program;
    const CommandInfo& c = table[std::size_t(selector - 2)];
    if (tracing()) std::fprintf(stderr, "PV %s\n", c.name);
    if (tracing()) std::fprintf(stderr, "PV %s\n", c.name);
    std::vector<Arg> args;
    for (std::size_t i = 0; i < c.parameters.size(); ++i)
        args.push_back(c.parameters[i].dir == Dir::out ? Arg{} : argument(params, short(i + 1), c.parameters[i].kind));
    CallResult r = call(host(), selector, args);
    if (tracing() && r.error != Err::ok) std::fprintf(stderr, "PV %s: error %d\n", c.name, int(r.error));
    for (const auto& [i, v] : r.outputs) output(params, short(i + 1), c.parameters[std::size_t(i)].kind, v);
    if (c.returns != Kind::none) result(params, c.returns, r.result);
}

}  // namespace pv::plugin
