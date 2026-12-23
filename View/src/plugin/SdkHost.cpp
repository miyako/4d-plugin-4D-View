// From 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT), extended for dates, arrays, selections and pointers.
#include "SdkHost.h"
#include "EntryPoints.h"
#include "PrivateTypes.h"
#include "../cli/Files.h"
#include "../codec/Codec.h"
#include "../commands/Internal.h"
#include "../render/Render.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

namespace pv::plugin {

namespace {
namespace cmd {                                   // 4D command numbers
enum : PA_long32 {
    alert = 41, relateOne = 42, executeFormula = 63, printSettings = 106, beep = 151, confirm = 162, getPointer = 304, selectionRangeToArray = 368,
    get4DFolder = 485, printableArea = 703, printableMargin = 711, setPrintOption = 733, getPrintOption = 734, currentPrinter = 788, selectDocument = 905,
    convertPicture = 1002, databaseLocalization = 1009, jsonParse = 1218, applicationInfo = 1599, formulaFromString = 1601, processInfo = 1843,
};
}
std::thread::id gMain;
thread_local int userDepth = 0;
constexpr PA_long32 kServerType = 0x34445654, kServerCreator = 0x34445657;     // '4DVT', '4DVW'
const std::string kServer = "4dserver:";          // a template on 4D Server, for readFile and writeFile

std::string environment(const char* name) { const char* v = std::getenv(name); return v ? v : ""; }
std::string extension(const std::string& path) {
    auto dot = path.rfind('.'), sep = path.find_last_of("/\\:");
    return dot == std::string::npos || (sep != std::string::npos && dot < sep) ? std::string() : lower(path.substr(dot + 1));
}
bool failed() { return PA_GetLastError() != eER_NoErr; }
PA_long32 clampLong(double d) { return PA_long32(std::clamp(std::trunc(d), -2147483648.0, 2147483647.0)); }
double seconds(const Value& v) { return v.kind == Value::Kind::dateTime ? v.number - std::floor(v.number / 86400) * 86400 : v.number; }
}  // namespace

bool tracing() { static const bool on = std::getenv("PV_TRACE") != nullptr; return on; }

// ---- conversions -----------------------------------------------------------------------------------------------

std::string utf8(const PA_Unichar* s, PA_long32 n) { return s && n > 0 ? toUtf8(std::u16string_view(reinterpret_cast<const char16_t*>(s), std::size_t(n))) : std::string(); }
std::string utf8(PA_Unistring& u) { return utf8(PA_GetUnistring(&u), PA_GetUnistringLength(&u)); }

Var Var::number(std::int32_t n) { Var v = of(eVK_Longint); PA_SetLongintVariable(&v.v_, n); return v; }
Var Var::real(double n) { Var v = of(eVK_Real); PA_SetRealVariable(&v.v_, n); return v; }
Var Var::text(const std::string& s) {
    std::u16string w = toUtf16(s);
    PA_Unistring u = PA_CreateUnistring(unichars(w));
    Var v = of(eVK_Unistring);
    PA_SetStringVariable(&v.v_, &u);              // the variable owns it now
    return v;
}
Var Var::tableField(std::int32_t table, std::int32_t field) { Var v; PA_SetTableFieldVariable(&v.v_, short(table), short(field)); return v; }      // nothing to clear
Var Var::operation(char c) { Var v; PA_SetOperationVariable(&v.v_, c); return v; }
Var Var::from(const Value& x) {
    using K = Value::Kind;
    switch (x.kind) {
        case K::number: return x.number == std::trunc(x.number) && std::fabs(x.number) < 2147483648.0 ? number(std::int32_t(x.number)) : real(x.number);
        case K::boolean: { Var v = of(eVK_Boolean); PA_SetBooleanVariable(&v.v_, x.number != 0); return v; }
        case K::time: { Var v = of(eVK_Time); PA_SetTimeVariable(&v.v_, clampLong(x.number)); return v; }
        case K::date: case K::dateTime: { short d, m, y; dateParts(x, d, m, y); Var v = of(eVK_Date); PA_SetDateVariable(&v.v_, d, m, y); return v; }
        case K::picture: { Var v = of(eVK_Picture); if (auto p = x.picture()) PA_SetPictureVariable(&v.v_, makePicture4D(p->bytes)); return v; }
        case K::text: return text(x.text());
        case K::error: return text(errorText(x.error));
        default: return text("");
    }
}
double Var::toNumber() const {
    switch (kind()) {
        case eVK_Longint: case eVK_Integer: return PA_GetLongintVariable(v_);
        case eVK_Real: return PA_GetRealVariable(v_);
        case eVK_Boolean: return PA_GetBooleanVariable(v_) ? 1 : 0;
        case eVK_Time: return PA_GetTimeVariable(v_);
        default: return 0;
    }
}
std::string Var::toText() const {
    if (kind() != eVK_Unistring && kind() != eVK_Text) return {};
    PA_Unistring u = PA_GetStringVariable(v_);
    return utf8(u);
}
Var run4D(PA_long32 command, std::vector<Var>& args) {
    std::vector<PA_Variable> v;
    for (auto& a : args) v.push_back(a.raw());
    PA_Variable r = PA_ExecuteCommandByID(command, v.empty() ? nullptr : v.data(), short(v.size()));
    for (std::size_t i = 0; i < args.size(); ++i) args[i].raw() = v[i];         // output parameters
    return Var(r);
}
Var run4D(PA_long32 command) { std::vector<Var> none; return run4D(command, none); }
Var parseJson(const std::string& s) { std::vector<Var> a; a.push_back(Var::text(s)); return run4D(cmd::jsonParse, a); }

static Bytes representation(PA_Picture p, PA_long32 index) {
    Bytes b;
    PA_Handle h = PA_NewHandle(0);
    PA_Unistring type = PA_GetPictureData(p, index, h);
    if (!failed()) {
        if (PA_long32 n = PA_GetHandleSize(h); n > 0) {
            auto* d = reinterpret_cast<std::uint8_t*>(PA_LockHandle(h));
            b.assign(d, d + n);
            PA_UnlockHandle(h);
        }
    }
    PA_DisposeUnistring(&type);
    PA_DisposeHandle(h);
    return b;
}
static PA_long32 find(PA_Picture p, std::initializer_list<const char*> types) {
    PA_long32 best = 0;
    std::size_t rank = types.size();
    for (PA_long32 i = 1; i < 64; ++i) {
        PA_Unistring u = PA_GetPictureData(p, i, nullptr);
        if (failed()) break;
        std::string t = utf8(u);
        PA_DisposeUnistring(&u);
        std::size_t k = 0;
        for (const char* name : types) { if (k < rank && t.rfind(name, 0) == 0) { rank = k; best = i; } ++k; }
    }
    return best;
}
Bytes pictureBytes(PA_Picture p) {
    if (!p) return {};
    if (PA_long32 i = find(p, {".svg", ".png", ".jpg", ".jpeg"})) return representation(p, i);
    std::vector<Var> a;
    a.push_back(Var::of(eVK_Picture));
    PA_SetPictureVariable(&a[0].raw(), PA_DuplicatePicture(p, 0));
    a.push_back(Var::text(".png"));
    run4D(cmd::convertPicture, a);
    PA_Picture q = PA_GetPictureVariable(a[0].raw());
    PA_long32 i = q ? find(q, {".png"}) : 0;
    return i ? representation(q, i) : Bytes{};
}
PA_Picture makePicture4D(const Bytes& b) { return b.empty() ? nullptr : PA_CreatePicture(const_cast<std::uint8_t*>(b.data()), PA_long32(b.size())); }

Value dateValue(short d, short m, short y) { return Value::ofDate(d || m || y ? double(daysFrom(y, m, d)) : kNullDate); }
void dateParts(const Value& v, short& d, short& m, short& y) {
    d = m = y = 0;
    double days = v.kind == Value::Kind::dateTime ? std::floor(v.number / 86400) : v.number;
    if ((v.kind != Value::Kind::date && v.kind != Value::Kind::dateTime) || days <= kNullDate || std::fabs(days) > 12000000) return;
    Civil c = civilFrom(wholeDays(days));
    d = short(c.day); m = short(c.month); y = short(c.year);
}
static Value pictureValue(PA_Picture p) { auto q = makePicture(pictureBytes(p)); return q ? Value::ofPicture(q) : Value{}; }
Value valueOf(const PA_Variable& v) {
    switch (PA_GetVariableKind(v)) {
        case eVK_Real: return Value::of(PA_GetRealVariable(v));
        case eVK_Longint: case eVK_Integer: return Value::of(PA_GetLongintVariable(v));
        case eVK_Boolean: return Value::ofBool(PA_GetBooleanVariable(v) != 0);
        case eVK_Time: return Value::ofTime(PA_GetTimeVariable(v));
        case eVK_Date: { short d = 0, m = 0, y = 0; PA_GetDateVariable(v, &d, &m, &y); return dateValue(d, m, y); }
        case eVK_Text: case eVK_Unistring: { PA_Unistring u = PA_GetStringVariable(v); return Value::ofText(utf8(u)); }
        case eVK_Picture: return pictureValue(PA_GetPictureVariable(v));
        default: return {};
    }
}
ArrayValue::Type arrayType(PA_VariableKind k) {
    using T = ArrayValue::Type;
    switch (k) {
        case eVK_ArrayReal: return T::real;
        case eVK_ArrayInteger: case eVK_ArrayLongint: return T::integer;
        case eVK_ArrayDate: return T::date;
        case eVK_ArrayText: case eVK_ArrayUnicode: return T::text;
        case eVK_ArrayPicture: return T::picture;
        case eVK_ArrayPointer: return T::pointer;
        case eVK_ArrayBoolean: return T::boolean;
        case eVK_ArrayTime: return T::time;
        case eVK_ArrayBlob: case eVK_ArrayObject: case eVK_ArrayOfArray: return T::other;
        default: return T::none;
    }
}
PA_VariableKind arrayKind(ArrayValue::Type t) {
    using T = ArrayValue::Type;
    switch (t) {
        case T::integer: return eVK_ArrayLongint;
        case T::date: return eVK_ArrayDate;
        case T::time: return eVK_ArrayTime;
        case T::boolean: return eVK_ArrayBoolean;
        case T::picture: return eVK_ArrayPicture;
        case T::real: return eVK_ArrayReal;
        default: return eVK_ArrayUnicode;
    }
}
Value element(const PA_Variable& a, PA_long32 i) {
    switch (PA_GetVariableKind(a)) {
        case eVK_ArrayReal: return Value::of(PA_GetRealInArray(a, i));
        case eVK_ArrayLongint: return Value::of(PA_GetLongintInArray(a, i));
        case eVK_ArrayInteger: return Value::of(PA_GetIntegerInArray(a, i));
        case eVK_ArrayBoolean: return Value::ofBool(PA_GetBooleanInArray(a, i) != 0);
        case eVK_ArrayTime: return Value::ofTime(PA_GetTimeInArray(a, i));
        case eVK_ArrayDate: { short d = 0, m = 0, y = 0; PA_GetDateInArray(a, i, &d, &m, &y); return dateValue(d, m, y); }
        case eVK_ArrayText: case eVK_ArrayUnicode: { PA_Unistring u = PA_GetStringInArray(a, i); return Value::ofText(utf8(u)); }
        case eVK_ArrayPicture: return pictureValue(PA_GetPictureInArray(a, i));
        case eVK_ArrayPointer: return Value::ofText(pointedName(PA_GetPointerInArray(a, i)));
        default: return {};
    }
}
bool setElement(PA_Variable& a, PA_long32 i, const Value& value) {
    using T = ArrayValue::Type;
    PA_VariableKind k = PA_GetVariableKind(a);
    T t = arrayType(k);
    if (t == T::none || t == T::other || t == T::pointer || i < 0 || i > PA_GetArrayNbElements(a)) return false;
    Value v = detail::convert(value, t);
    switch (k) {
        case eVK_ArrayReal: PA_SetRealInArray(a, i, v.number); break;
        case eVK_ArrayLongint: PA_SetLongintInArray(a, i, clampLong(v.number)); break;
        case eVK_ArrayInteger: PA_SetIntegerInArray(a, i, short(std::clamp(std::trunc(v.number), -32768.0, 32767.0))); break;
        case eVK_ArrayBoolean: PA_SetBooleanInArray(a, i, v.number != 0); break;
        case eVK_ArrayTime: PA_SetTimeInArray(a, i, clampLong(seconds(v))); break;
        case eVK_ArrayDate: { short d, m, y; dateParts(v, d, m, y); PA_SetDateInArray(a, i, d, m, y); break; }
        case eVK_ArrayPicture: if (auto p = v.picture()) PA_SetPictureInArray(a, i, makePicture4D(p->bytes)); break;
        default: { std::u16string w = toUtf16(v.text()); PA_Unistring u = PA_CreateUnistring(unichars(w)); PA_SetStringInArray(a, i, &u); }
    }
    return true;
}
std::string pointedName(const PointerBlock& p) {
    if (p.fClass != 1) return {};
    const char* n = p.uValue.fVariable.fName;
    std::string name(n, strnlen(n, sizeof p.uValue.fVariable.fName));
    if (p.fScope == 2 && name.rfind("<>", 0) != 0) name = "<>" + name;
    if (p.uValue.fVariable.fIndice > 0) name += "{" + std::to_string(p.uValue.fVariable.fIndice) + "}";
    return name;
}
Var pointerTo(const std::string& variable) {
    std::vector<Var> a;
    a.push_back(Var::text(variable));
    return run4D(cmd::getPointer, a);
}

// ---- processes ---------------------------------------------------------------------------------------

void start() { gMain = std::this_thread::get_id(); }
void useSystemFormats() {
    static std::once_flag once;
    std::call_once(once, [] {
        Locale l = systemFormats();
        std::string shape;                                                         // "yyyy/M/d", "dd.MM.yy"
        for (char c : l.shortDate) if (c == 'y' || c == 'M' || c == 'd' || c == '/' || c == '.' || c == '-') shape += c;
        while (!shape.empty() && std::string("/.-").find(shape.back()) != std::string::npos) shape.pop_back();
        l.shortDate = shape.find('y') != std::string::npos && shape.find('M') != std::string::npos && shape.find('d') != std::string::npos ? shape : std::string();
        l.language = host().language();
        setLocale(std::move(l));
    });
}

static std::optional<bool> flag(Var& object, const char16_t* name) {
    if (object.kind() != eVK_Object) return {};
    std::u16string key = name;
    PA_Unistring k = PA_CreateUnistring(unichars(key));
    PA_Variable p = PA_GetObjectProperty(PA_GetObjectVariable(object.raw()), &k);
    std::optional<bool> r;
    if (!failed() && PA_GetVariableKind(p) == eVK_Boolean) r = PA_GetBooleanVariable(p) != 0;
    PA_DisposeUnistring(&k);
    return r;
}
bool cooperative() {
    if (std::this_thread::get_id() == gMain) return true;
    std::vector<Var> a;
    a.push_back(Var::number(PA_GetCurrentProcessNumber()));
    Var info = run4D(cmd::processInfo, a);
    auto preemptive = flag(info, u"preemptive");
    return preemptive && !*preemptive;            // unknown: as in a preemptive process
}
bool SdkHost::interactive() {
    static const bool headless = [] { Var i = run4D(cmd::applicationInfo); return flag(i, u"headless").value_or(false); }();
    return !headless && cooperative();
}
UserAction::UserAction() { ++userDepth; }
UserAction::~UserAction() { --userDepth; }
ProgramAction::ProgramAction() : old_(std::exchange(userDepth, 0)) {}
ProgramAction::~ProgramAction() { userDepth = old_; }

bool runOnMainThread(const std::function<void()>& fn) {
    if (std::this_thread::get_id() == gMain) { fn(); return true; }
    struct Call { const std::function<void()>& fn; bool ran; } call{fn, false};
    PA_RunInMainProcess([](void* p) {
        auto* c = static_cast<Call*>(p);
        try { c->fn(); c->ran = true; } catch (...) {}                           // nothing may cross 4D
    }, &call);
    return call.ran;
}
SdkHost& host() { static SdkHost h; return h; }

// ---- methods and formulas -------------------------------------------------------------------------------

static PA_long32 methodID(const std::string& name) {
    std::u16string n = toUtf16(name);
    return name.empty() || n.size() > 255 ? 0 : PA_GetMethodID(unichars(n));
}
static Var runMethod(PA_long32 id, std::vector<Var>& a) {
    std::vector<PA_Variable> raw;
    for (auto& v : a) raw.push_back(v.raw());
    Var result(PA_ExecuteMethodByID(id, raw.empty() ? nullptr : raw.data(), short(raw.size())));
    for (std::size_t i = 0; i < a.size(); ++i) a[i].raw() = raw[i];
    return result;
}
bool SdkHost::callMethod(const std::string& name, const std::vector<Arg>& values, Value* result) {
    PA_long32 id = methodID(name);
    if (id <= 0) return false;
    std::vector<Var> a;
    for (const Arg& v : values) {
        if (auto* i = std::get_if<std::int32_t>(&v.v)) a.push_back(Var::number(*i));
        else if (auto* d = std::get_if<double>(&v.v)) a.push_back(Var::real(*d));
        else if (auto* s = std::get_if<std::string>(&v.v)) a.push_back(Var::text(*s));
        else if (auto* p = std::get_if<Pointer>(&v.v)) a.push_back(pointerTo(p->variable));
        else if (auto* x = std::get_if<Value>(&v.v)) a.push_back(Var::from(*x));
    }
    Var r = runMethod(id, a);
    if (result) *result = valueOf(r.raw());
    return true;
}
// PA_ExecuteObjectMethod passes 4D two variables whose filler byte it never sets, and 4D may then crash.
static Var callObject(Var& object, std::vector<Var>& nameAndArguments) {
    std::vector<PA_Variable*> p{&object.raw()};
    for (Var& v : nameAndArguments) p.push_back(&v.raw());
    PA_Variable result{};
    result.fType = eVK_Undefined;
    EngineBlock b{};
    b.fPtr1 = p.data();
    b.fPtr2 = &result;
    b.fParam2 = sLONG_PTR(p.size());
    Call4D(EX_CALL_OBJ_FUNCTION, &b);
    return Var(result);
}
// Try keeps 4D's error window away, for an expression that does not parse as well as for one that fails.
static Value evaluate(const std::string& code, const std::vector<Value>& args) {
    std::string wrapper = "Try(Formula from string($1).call(Null";
    for (std::size_t i = 0; i < args.size(); ++i) wrapper += ";$" + std::to_string(i + 2);
    std::vector<Var> f, a;
    f.push_back(Var::text(wrapper + "))"));
    Var formula = run4D(cmd::formulaFromString, f);
    if (formula.kind() != eVK_Object) return Value::ofError(FormulaError::external);
    a.push_back(Var::text("call"));
    a.push_back(Var::of(eVK_Null));
    a.push_back(Var::text(code));
    for (const Value& v : args) a.push_back(Var::from(v));
    Var r = callObject(formula, a);
    switch (r.kind()) {
        case eVK_Undefined: return Value::ofError(FormulaError::external);
        case eVK_Null: return {};
        default: return valueOf(r.raw());
    }
}
Value SdkHost::external(const ExternalCall& c) {
    using K = ExternalCall::Kind;
    if (c.kind == K::evaluate || c.kind == K::field) return evaluate(c.name, {});
    if (c.kind == K::name) if (auto v = readVariable(c.name)) return v.value;
    if (PA_long32 id = methodID(c.name); id > 0) {
        std::vector<Var> a;
        for (const Value& v : c.args) a.push_back(Var::from(v));
        Var r = runMethod(id, a);
        return valueOf(r.raw());
    }
    std::string code = c.name;                                                    // a 4D command
    for (std::size_t i = 0; i < c.args.size(); ++i) code += (i ? ";$" : "($") + std::to_string(i + 1);
    if (!c.args.empty()) code += ")";
    Value v = evaluate(code, c.args);
    return c.kind == K::name && v.isError() ? Value::ofError(FormulaError::name) : v;
}

// ---- variables ------------------------------------------------------------------------------------------------
// PA_GetVariable gives 4D's own content, not a copy: nothing here may be cleared.

namespace {
struct Name { std::string base; std::int32_t index = 0; bool valid = false; };    // array{index}
Name parse(const std::string& s) {
    Name n;
    std::string t = trim(s);
    if (auto open = t.find('{'); open != std::string::npos) {
        if (t.back() != '}') return n;
        n.index = std::atoi(t.c_str() + open + 1);
        if (n.index < 0) return n;
        t = trim(t.substr(0, open));
    }
    n.base = t;
    n.valid = !t.empty() && t[0] != '$' && toUtf16(t).size() < 200;
    return n;
}
PA_Variable fetch(const std::string& name) {
    std::u16string n = toUtf16(name);
    PA_Variable v = PA_GetVariable(unichars(n));
    if (failed()) { v = {}; v.fType = eVK_Undefined; }
    return v;
}
void store(const std::string& name, Var v) {
    std::u16string n = toUtf16(name);
    PA_SetVariable(unichars(n), v.release(), 1);
}
bool isArray(const PA_Variable& v) { return arrayType(PA_GetVariableKind(v)) != ArrayValue::Type::none; }
// The array of that name. An element of a two-dimensional array is an array too.
PA_Variable fetchArray(const std::string& name) {
    Name n = parse(name);
    PA_Variable none{};
    none.fType = eVK_Undefined;
    if (!n.valid) return none;
    PA_Variable v = fetch(n.base);
    if (PA_GetVariableKind(v) == eVK_ArrayOfArray) return n.index >= 1 && n.index <= PA_GetArrayNbElements(v) ? PA_GetArrayInArray(v, n.index) : none;
    return isArray(v) && !n.index ? v : none;
}
}  // namespace
Result<Value> SdkHost::readVariable(const std::string& name) {
    Name n = parse(name);
    if (!n.valid) return {{}, Err::variableType};
    PA_Variable v = fetch(n.base);
    PA_VariableKind k = PA_GetVariableKind(v);
    if (k == eVK_Undefined || k == eVK_Null || k == eVK_ArrayOfArray) return {{}, Err::variableType};
    if (isArray(v)) {
        if (!n.index) return {Value::of(PA_GetArrayCurrent(v)), Err::ok};
        if (n.index > PA_GetArrayNbElements(v)) return {{}, Err::variableType};
        return {element(v, n.index), Err::ok};
    }
    if (k == eVK_Object || k == eVK_Collection || k == eVK_Blob || k == eVK_Pointer) return {{}, Err::variableType};
    return {valueOf(v), Err::ok};
}
Err SdkHost::writeVariable(const std::string& name, const Value& value) {
    using T = ArrayValue::Type;
    Name n = parse(name);
    if (!n.valid) return Err::variableType;
    PA_Variable v = fetch(n.base);
    PA_VariableKind k = PA_GetVariableKind(v);
    if (isArray(v)) {
        if (n.index) return setElement(v, n.index, value) ? Err::ok : Err::variableType;
        std::u16string w = toUtf16(n.base);
        PA_SetArrayCurrent(&v, clampLong(value.number));
        PA_SetVariable(unichars(w), v, 0);
        return Err::ok;
    }
    T t = T::none;
    switch (k) {                                                                  // the variable keeps its type
        case eVK_Real: t = T::real; break;
        case eVK_Longint: case eVK_Integer: t = T::integer; break;
        case eVK_Date: t = T::date; break;
        case eVK_Time: t = T::time; break;
        case eVK_Boolean: t = T::boolean; break;
        case eVK_Text: case eVK_Unistring: t = T::text; break;
        case eVK_Picture: t = T::picture; break;
        case eVK_Undefined: case eVK_Null: break;
        default: return Err::variableType;
    }
    Value x = t == T::none ? value : detail::convert(value, t);
    Var out = t == T::real ? Var::real(x.number) : t == T::integer ? Var::number(clampLong(x.number)) : Var::from(x);
    if (t == T::picture && x.kind != Value::Kind::picture) out = Var::of(eVK_Picture);
    store(n.base, std::move(out));
    return failed() ? Err::variableType : Err::ok;
}
std::int32_t SdkHost::arraySize(const std::string& name) {
    PA_Variable v = fetchArray(name);
    return isArray(v) ? std::max<PA_long32>(0, PA_GetArrayNbElements(v)) : -1;
}
ArrayValue SdkHost::readArray(const std::string& name, std::int32_t first, std::int32_t count) {
    ArrayValue r;
    PA_Variable v = fetchArray(name);
    r.type = arrayType(PA_GetVariableKind(v));
    if (r.type == ArrayValue::Type::none) return r;
    for (std::int32_t i = std::max(0, first), n = PA_GetArrayNbElements(v); i <= n && i - first < count; ++i) r.items.push_back(element(v, i));
    return r;
}
Err SdkHost::writeArray(const std::string& name, std::int32_t row, const Value& value) {
    PA_Variable v = fetchArray(name);
    if (!isArray(v)) return Err::arrayName;
    return setElement(v, row, value) ? Err::ok : Err::arrayType;                  // in place: 4D's array shares the handle
}
Err SdkHost::sortArrays(const std::vector<std::string>& names, std::size_t key, bool ascending) {
    if (key >= names.size()) return Err::arrayName;
    std::string code = "SORT ARRAY(" + names[key];
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (!isArray(fetchArray(names[i]))) return Err::arrayName;                // so that only names get into the code
        if (i != key && names[i] != names[key]) code += ";" + names[i];
    }
    std::vector<Var> a;
    a.push_back(Var::text(code + (ascending ? ";>)" : ";<)")));
    run4D(cmd::executeFormula, a);
    return failed() ? Err::arrayType : Err::ok;
}
std::vector<Value> SdkHost::calculatedColumn(const std::string& method, AreaId area, std::int32_t column, std::int32_t type, std::int32_t first, std::int32_t count) {
    PA_long32 id = methodID(method);
    std::vector<Value> out;
    if (id <= 0 || count < 1) return {std::size_t(std::max(0, count)), Value::ofError(FormulaError::name)};
    PA_VariableKind k = eVK_ArrayUnicode;
    switch (type) {                                                               // 4D's constants for variables and for arrays
        case 1: case 14: k = eVK_ArrayReal; break;
        case 8: case 15: k = eVK_ArrayInteger; break;
        case 9: case 16: k = eVK_ArrayLongint; break;
        case 4: case 17: k = eVK_ArrayDate; break;
        case 3: case 10: case 19: k = eVK_ArrayPicture; break;
        case 6: case 22: k = eVK_ArrayBoolean; break;
        case 11: case 32: k = eVK_ArrayTime; break;
        default: break;
    }
    std::string name = "pv_column_" + std::to_string(int(k));
    Var v = Var::of(k);
    PA_ResizeArray(&v.raw(), count);
    // A component that calls the plugin has variables of its own, and Get pointer gives those, while the
    // SDK's calls by name reach the project's. So the array is written and read through the pointer.
    Var pointer = pointerTo(name);
    PA_Pointer to = pointer.raw().uValue.fPointer ? *pointer.raw().uValue.fPointer : nullptr;
    if (!to) return {std::size_t(count), Value::ofError(FormulaError::name)};
    PA_SetPointerValue(to, v.release());
    std::vector<Var> a;
    for (std::int32_t n : {area, column, type}) a.push_back(Var::number(n));
    a.push_back(std::move(pointer));
    a.push_back(Var::number(first));
    a.push_back(Var::number(count));
    runMethod(id, a);
    to = a[3].raw().uValue.fPointer ? *a[3].raw().uValue.fPointer : nullptr;
    if (to) {
        Var filled(PA_GetPointerValue(to));
        if (isArray(filled.raw())) for (std::int32_t i = 1, n = std::min(count, std::int32_t(PA_GetArrayNbElements(filled.raw()))); i <= n; ++i) out.push_back(element(filled.raw(), i));
    }
    out.resize(std::size_t(count));
    return out;
}

// ---- fields ---------------------------------------------------------------------------------------------------------

static PA_FieldKind fieldKind(FieldRef r) {
    PA_FieldKind kind = eFK_InvalidFieldKind;
    short length = 0;
    char indexed = 0;
    PA_long32 attributes = 0;
    if (r.table < 1 || r.table > PA_CountTables() || r.field < 1 || r.field > PA_CountFields(short(r.table))) return kind;
    PA_GetFieldProperties(short(r.table), short(r.field), &kind, &length, &indexed, &attributes);
    return failed() ? eFK_InvalidFieldKind : kind;
}
static std::string nameOf(void (*get)(short, short, PA_Unichar*), short t, short f) {
    PA_Unichar b[256] = {};
    get(t, f, b);
    PA_long32 n = 0;
    while (n < 255 && b[n]) ++n;
    return utf8(b, n);
}
Result<FieldInfo> SdkHost::fieldInfo(FieldRef r) {
    if (r.table < 1 || r.table > PA_CountTables()) return {{}, Err::table};
    PA_FieldKind k = fieldKind(r);
    if (k == eFK_InvalidFieldKind) return {{}, Err::field};
    FieldInfo i;
    i.table = nameOf([](short a, short, PA_Unichar* n) { PA_GetTableName(a, n); }, short(r.table), 0);
    i.field = nameOf([](short a, short b, PA_Unichar* n) { PA_GetFieldName(a, b, n); }, short(r.table), short(r.field));
    using K = FieldInfo::Type;
    switch (k) {
        case eFK_AlphaField: case eFK_TextField: i.type = K::text; break;
        case eFK_RealField: case eFK_IntegerField: case eFK_LongintField: case eFK_Long8: case eFK_FloatField: i.type = K::number; break;
        case eFK_DateField: i.type = K::date; break;
        case eFK_TimeField: i.type = K::time; break;
        case eFK_BooleanField: i.type = K::boolean; break;
        case eFK_PictureField: i.type = K::picture; break;
        case eFK_BlobField: i.type = K::blob; break;
        case eFK_ObjectField: i.type = K::object; break;
        default: i.type = K::other;
    }
    return {i, Err::ok};
}
Result<Value> SdkHost::readField(FieldRef r) {
    short t = short(r.table), f = short(r.field);
    PA_FieldKind k = fieldKind(r);
    if (k == eFK_InvalidFieldKind) return {{}, Err::tableOrField};
    if (PA_RecordNumber(t) == -1) return {{}, Err::noRecord};           // -3: a new record
    switch (k) {
        case eFK_AlphaField: case eFK_TextField: { PA_Unistring u = PA_GetStringField(t, f); std::string s = utf8(u); PA_DisposeUnistring(&u); return {Value::ofText(s), Err::ok}; }
        case eFK_IntegerField: return {Value::of(PA_GetIntegerField(t, f)), Err::ok};
        case eFK_LongintField: return {Value::of(PA_GetLongintField(t, f)), Err::ok};
        case eFK_BooleanField: return {Value::ofBool(PA_GetBooleanField(t, f) != 0), Err::ok};
        case eFK_TimeField: return {Value::ofTime(PA_GetTimeField(t, f)), Err::ok};
        case eFK_DateField: { short d = 0, m = 0, y = 0; PA_GetDateField(t, f, &d, &m, &y); return {dateValue(d, m, y), Err::ok}; }
        case eFK_PictureField: return {pictureValue(PA_GetPictureField(t, f)), Err::ok};
        case eFK_RealField: case eFK_FloatField: case eFK_Long8: return {Value::of(PA_GetRealField(t, f)), Err::ok};
        default: return {{}, Err::fieldType};
    }
}
Err SdkHost::writeField(FieldRef r, const Value& value) {
    short t = short(r.table), f = short(r.field);
    PA_FieldKind k = fieldKind(r);
    if (k == eFK_InvalidFieldKind) return Err::tableOrField;
    if (PA_RecordNumber(t) == -1) return Err::noRecord;
    using T = ArrayValue::Type;
    auto as = [&](T type) { return detail::convert(value, type); };
    switch (k) {
        case eFK_AlphaField: case eFK_TextField: { std::u16string w = toUtf16(as(T::text).text()); PA_Unistring u = PA_CreateUnistring(unichars(w)); PA_SetStringField(t, f, &u); break; }
        case eFK_IntegerField: PA_SetIntegerField(t, f, short(std::clamp(as(T::integer).number, -32768.0, 32767.0))); break;
        case eFK_LongintField: PA_SetLongintField(t, f, clampLong(as(T::integer).number)); break;
        case eFK_BooleanField: PA_SetBooleanField(t, f, as(T::boolean).number != 0); break;
        case eFK_TimeField: PA_SetTimeField(t, f, clampLong(seconds(as(T::time)))); break;
        case eFK_DateField: { short d, m, y; dateParts(as(T::date), d, m, y); PA_SetDateField(t, f, d, m, y); break; }
        case eFK_PictureField: if (auto p = value.picture()) PA_SetPictureField(t, f, makePicture4D(p->bytes)); else return Err::fieldType; break;
        case eFK_RealField: case eFK_FloatField: case eFK_Long8: PA_SetRealField(t, f, as(T::real).number); break;
        default: return Err::fieldType;
    }
    return failed() ? Err::locked : Err::ok;
}
std::int32_t SdkHost::selectionSize(std::int32_t t) { return t >= 1 && t <= PA_CountTables() ? PA_RecordsInSelection(short(t)) : 0; }
Result<std::vector<std::vector<Value>>> SdkHost::readSelection(std::int32_t master, const std::vector<FieldRef>& fields, std::int32_t first, std::int32_t count) {
    std::vector<std::vector<Value>> out(fields.size());
    std::int32_t n = selectionSize(master), last = std::min(n, first + count - 1);
    if (first < 1 || last < first) return {out, Err::ok};
    std::vector<Var> a;
    a.push_back(Var::number(first));
    a.push_back(Var::number(last));
    a.push_back(Var::tableField(master, 0));                                      // record numbers: makes this the main table
    a.push_back(Var::of(eVK_ArrayLongint));
    std::vector<std::size_t> where(fields.size(), 0);
    for (std::size_t i = 0; i < fields.size(); ++i) {
        PA_VariableKind k = eVK_Undefined;
        switch (fieldKind(fields[i])) {
            case eFK_AlphaField: case eFK_TextField: k = eVK_ArrayUnicode; break;
            case eFK_IntegerField: k = eVK_ArrayInteger; break;
            case eFK_LongintField: k = eVK_ArrayLongint; break;
            case eFK_BooleanField: k = eVK_ArrayBoolean; break;
            case eFK_TimeField: k = eVK_ArrayTime; break;
            case eFK_DateField: k = eVK_ArrayDate; break;
            case eFK_PictureField: k = eVK_ArrayPicture; break;
            case eFK_RealField: case eFK_FloatField: case eFK_Long8: k = eVK_ArrayReal; break;
            default: continue;                                                    // blob, object: empty cells
        }
        a.push_back(Var::tableField(fields[i].table, fields[i].field));
        where[i] = a.size();
        a.push_back(Var::of(k));
    }
    run4D(cmd::selectionRangeToArray, a);
    if (failed()) return {{}, Err::noSelection};
    for (std::size_t i = 0; i < fields.size(); ++i) {
        out[i].resize(std::size_t(last - first + 1));
        if (!where[i]) continue;
        const PA_Variable& v = a[where[i]].raw();
        for (std::int32_t k = 0; k < std::min<std::int32_t>(last - first + 1, PA_GetArrayNbElements(v)); ++k) out[i][std::size_t(k)] = element(v, k + 1);
    }
    return {std::move(out), Err::ok};
}
Err SdkHost::writeSelection(std::int32_t master, std::int32_t row, FieldRef f, const Value& v) {
    if (row < 1 || row > selectionSize(master)) return Err::noSelection;
    short t = short(master);
    PA_long32 current = PA_SelectedRecordNumber(t);                               // 0-based; the goto is 1-based
    PA_GotoSelectedRecord(t, row);
    if (f.table != master) { std::vector<Var> a; a.push_back(Var::tableField(master, 0)); run4D(cmd::relateOne, a); }
    Err e = PA_Locked(short(f.table)) ? Err::locked : writeField(f, v);
    if (e == Err::ok) { PA_SaveRecord(short(f.table)); if (failed()) e = Err::locked; }
    if (current >= 0 && current != row - 1) PA_GotoSelectedRecord(t, current + 1);
    return e;
}
FieldRef SdkHost::primaryKey(std::int32_t t) {
    auto table = fieldInfo({t, 1});
    if (!table) return {};
    Value name = evaluate("ds[$1].getInfo().primaryKey", {Value::ofText(table.value.table)});       // an error for a table without one
    if (name.kind != Value::Kind::text) return {};
    for (std::int32_t f = 1, n = fieldCount(t); f <= n; ++f) if (auto i = fieldInfo({t, f}); i && sameName(i.value.field, name.text())) return {t, f};
    return {};
}
Err SdkHost::sortSelection(std::int32_t master, FieldRef f, bool ascending) {
    if (master < 1 || master > PA_CountTables()) return Err::noSelection;
    std::vector<Var> a;
    a.push_back(Var::tableField(master, 0));
    a.push_back(Var::tableField(f.table, f.field));
    a.push_back(Var::operation(ascending ? '>' : '<'));
    run4D(49, a);                                                                 // ORDER BY
    return failed() ? Err::noSelection : Err::ok;
}

// ---- files -------------------------------------------------------------------------------------------------------------

static std::string folder4D(std::int32_t which) {
    std::vector<Var> a;
    a.push_back(Var::number(which));
    return run4D(cmd::get4DFolder, a).toText();
}
static std::string fullPath(const std::string& p) {                               // a bare name is beside the database
    return p.find_first_of("/\\:") == std::string::npos ? nativePath(folder4D(PA_Is4DClient() ? 3 : 4) + p) : nativePath(p);
}
Result<Bytes> SdkHost::readFile(const std::string& path) {
    if (path.rfind(kServer, 0)) return cli::readFile(fullPath(path));
    std::u16string n = toUtf16(path.substr(kServer.size()));
    if (!PA_DocumentExistOnServer(unichars(n), kServerType, kServerCreator)) return {{}, Err::notFound};
    PA_long32 size = PA_ReceiveDocumentFromServer(unichars(n), nullptr);
    Bytes b(std::size_t(std::max<PA_long32>(0, size)));
    if (b.empty() || PA_ReceiveDocumentFromServer(unichars(n), b.data()) != size || failed()) return {{}, Err::io};
    return {b, Err::ok};
}
Err SdkHost::writeFile(const std::string& path, const Bytes& b) {
    if (path.rfind(kServer, 0)) return cli::writeFile(fullPath(path), b);
    std::u16string n = toUtf16(path.substr(kServer.size()));
    PA_SendDocumentToServer(unichars(n), const_cast<std::uint8_t*>(b.data()), PA_long32(b.size()), kServerType, kServerCreator);
    return failed() ? Err::io : Err::ok;
}
bool SdkHost::fileExists(const std::string& path) {
    if (!path.rfind(kServer, 0)) { std::u16string n = toUtf16(path.substr(kServer.size())); return PA_DocumentExistOnServer(unichars(n), kServerType, kServerCreator) != 0; }
    std::error_code e;
    return std::filesystem::exists(cli::pathOf(fullPath(path)), e);
}
static std::string templateFolder(bool writing) {
    if (!PA_Is4DClient()) return folder4D(4);
    std::lock_guard g(detail::globalMutex());
    return detail::pluginSettings().v[writing ? 0 : 1] ? kServer : folder4D(3);
}
std::optional<Bytes> SdkHost::readTemplate(const std::string& area) {
    if (area.empty()) return {};
    std::string where = templateFolder(false);
    if (auto b = readFile(where + area + "_.xlsx"); b && !b.value.empty()) return b.value;
    return {};
}
Err SdkHost::saveTemplate(const std::shared_ptr<Area>& area, const Bytes& b) {
    std::string name;
    { std::lock_guard g(area->mutex); name = area->name; }
    if (name.empty()) return Err::unavailable;
    std::string path = templateFolder(true) + name + "_.xlsx";
    if (userDepth && interactive() && fileExists(path) && !confirm(tr(language(), "app.replaceTemplate"), tr(language(), "button.ok"), tr(language(), "button.cancel"))) return Err::cancelled;
    return writeFile(path, b);
}

Result<std::string> SdkHost::chooseFile(bool save, const std::string& suggestion, std::int32_t& format) {
    static const std::vector<std::pair<std::string, std::int32_t>> kinds{{"xlsx", 0}, {"csv", 102}, {"txt", 1}, {"slk", 2}, {"html", 3}, {"htm", 3}, {"pdf", 103}, {"png", 104}, {"jpg", 105}, {"jpeg", 105}, {"svg", 106}};
    std::string answer, ext = "xlsx";
    for (const auto& [e, f] : kinds) if (f == format) { ext = e; break; }
    if (std::getenv("PV_FILE")) {                                                // unattended tests: paths separated by |
        static std::atomic<std::size_t> next{0};
        std::string s = environment("PV_FILE");
        std::size_t which = next++;
        for (std::size_t i = 0, at = 0;; ++i) {
            std::size_t bar = s.find('|', at);
            if (i == which) answer = s.substr(at, bar == std::string::npos ? bar : bar - at);
            if (bar == std::string::npos) break;
            at = bar + 1;
        }
    } else {
        if (!interactive()) return {{}, Err::unavailable};
        std::string l = language(), name = suggestion, types;
        if (auto sep = name.find_last_of("/\\:"); sep != std::string::npos) name.erase(0, sep + 1);
        if (extension(name) != ext) name += (name.empty() ? tr(l, "app.untitled") : "") + ("." + ext);
        if (!save) types = ".xlsx;.csv;.txt;.slk;.html;.htm";
        else if (format) types = "." + ext;
        else types = ".xlsx;.csv;.txt;.slk;.html;.pdf";
        std::vector<Var> a;
        a.push_back(Var::text(save ? name : std::string()));
        a.push_back(Var::text(types));
        a.push_back(Var::text(tr(l, save ? "cmd.103" : "cmd.101")));
        a.push_back(Var::number(save ? 8 : 0));                                  // 8: file name entry
        a.push_back(Var::of(eVK_ArrayUnicode));
        run4D(cmd::selectDocument, a);
        if (PA_GetArrayNbElements(a[4].raw()) >= 1) answer = element(a[4].raw(), 1).text();
        if (save && !answer.empty() && extension(answer).empty()) answer += "." + ext;
    }
    if (answer.empty()) return {{}, Err::cancelled};
    if (save) for (const auto& [e, f] : kinds) if (extension(answer) == e && !(e == "xlsx" && format == 100)) { format = f; break; }
    return {answer, Err::ok};
}

// ---- the rest of 4D ------------------------------------------------------------------------------------------------------

std::string SdkHost::language() {
    static std::mutex m;
    static std::string name;
    { std::lock_guard g(m); if (!name.empty()) return name; }
    std::vector<Var> a;
    a.push_back(Var::number(1));                                                 // current localization
    std::string s = lower(run4D(cmd::databaseLocalization, a).toText()).substr(0, 2), found = "en";
    for (const auto& l : languages()) if (s == l) found = l;
    std::lock_guard g(m);
    return name = found;
}
void SdkHost::setSystem(bool ok, const std::string* document) {
    std::u16string n = u"OK", d = u"Document";
    PA_SetVariable(unichars(n), Var::number(ok ? 1 : 0).release(), 0);
    if (document) PA_SetVariable(unichars(d), Var::text(*document).release(), 1);
}
void SdkHost::alert(const std::string& s) { if (!interactive()) return; std::vector<Var> a; a.push_back(Var::text(s)); run4D(cmd::alert, a); }
void SdkHost::beep() { if (interactive()) run4D(cmd::beep); }
static bool okVariable() { std::u16string n = u"OK"; return valueOf(PA_GetVariable(unichars(n))).number == 1; }
bool SdkHost::confirm(const std::string& message, const std::string& ok, const std::string& cancel) {
    std::vector<Var> a;
    for (const auto& s : {message, ok, cancel}) a.push_back(Var::text(s));
    run4D(cmd::confirm, a);
    return okVariable();
}

// ---- printing --------------------------------------------------------------------------------------------------------------

static std::vector<double> numbers(PA_long32 command, std::initializer_list<std::int32_t> in) {
    std::vector<Var> a;
    for (std::int32_t d : in) a.push_back(Var::number(d));
    run4D(command, a);
    std::vector<double> out;
    for (auto& v : a) out.push_back(v.toNumber());
    return out;
}
Err SdkHost::pageSetup(PrintSetup& p) {
    if (!std::getenv("PV_PAGE_SETUP")) {                                         // unattended tests: accepted as it is
        if (!interactive()) return Err::unavailable;
        numbers(cmd::setPrintOption, {2, p.v[19] == 1 ? 2 : 1});
        numbers(cmd::printSettings, {1});
        if (!okVariable()) return Err::cancelled;
    }
    auto o = numbers(cmd::getPrintOption, {2, 0}), m = numbers(cmd::printableMargin, {0, 0, 0, 0}), s = numbers(cmd::printableArea, {0, 0});
    if (!(s[0] > 1) || !(s[1] > 1)) return Err::unavailable;                      // height, width; margins left top right bottom
    p.v[13] = std::int32_t(std::lround(s[1] + m[0] + m[2]));
    p.v[14] = std::int32_t(std::lround(s[0] + m[1] + m[3]));
    p.v[19] = o[1] == 2 ? 1 : 0;
    return Err::ok;
}
Err SdkHost::print(const std::shared_ptr<Area>& area, const Bytes& pdf, const PrintSetup& setup, int pages, bool formulas) {
    PrintJob job;
    { std::lock_guard g(area->mutex); job.title = !setup.documentName.empty() ? setup.documentName : !area->title.empty() ? area->title : "4D View"; }
    job.pageWidth = std::max(72, setup.v[13]);
    job.pageHeight = std::max(72, setup.v[14]);
    job.pages = pages;
    job.copies = std::max(1, setup.v[21]);
    job.color = setup.v[23] != 2;
    job.duplex = setup.v[25] ? (setup.v[26] == 9 ? 2 : 1) : 0;
    job.dialog = userDepth > 0 && interactive();
    // 4D's own settings: the destination (2 file, 3 PDF file) and the current printer.
    std::vector<Var> a;
    a.push_back(Var::number(9));
    a.push_back(Var::number(0));
    a.push_back(Var::text(""));
    run4D(cmd::getPrintOption, a);
    int destination = int(a[1].toNumber());
    std::string path = a[2].toText();
    if (destination == 3 && !path.empty()) return writeFile(path, pdf);
    job.pdf = pdf;
    job.printer = run4D(cmd::currentPrinter).toText();
    if (destination == 2 && !path.empty()) job.outputPath = nativePath(path);
    job.raster = [&](int page, double scale, Bytes& b, int& w, int& h) {
        std::lock_guard g(area->mutex);
        auto image = render::sheetImage(*area, formulas, page, scale, &w, &h);
        b = std::move(image.value);
        return image.error;
    };
    Err e = Err::unavailable;
    runOnMainThread([&] { e = plugin::print(job); });
    return e;
}

}  // namespace pv::plugin
