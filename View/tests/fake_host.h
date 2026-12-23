// A 4D made of maps: variables, arrays, two tables, files, methods.
#pragma once
#include "commands/Commands.h"
#include "core/Format.h"
#include "core/Text.h"
#include <algorithm>

struct FakeHost : pv::Host {
    using V = pv::Value;
    using A = pv::ArrayValue;
    std::map<std::string, V> variables;
    std::map<std::string, A> arrays;                                     // items only, element 0 apart
    std::map<std::string, V> zero;
    std::map<std::string, std::function<V(const std::vector<pv::Arg>&)>> methods;
    std::vector<std::string> log;
    std::map<std::string, pv::Bytes> files;
    std::vector<std::vector<V>> records;                                 // table 1: name, city, amount, date
    std::vector<std::int32_t> selection;
    std::int32_t current = -1;
    std::string chosen;
    bool ok = false;
    std::string document;
    bool dialogs = false;
    int externals = 0;

    bool interactive() override { return dialogs; }
    bool callMethod(const std::string& n, const std::vector<pv::Arg>& a, V* r) override { auto i = methods.find(n); if (i == methods.end()) return false; log.push_back(n); V v = i->second(a); if (r) *r = v; return true; }
    V external(const pv::ExternalCall& c) override { ++externals; if (auto i = variables.find(c.name); i != variables.end()) return i->second; if (auto i = methods.find(c.name); i != methods.end()) return i->second({}); return V::ofError(pv::FormulaError::name); }
    pv::Result<V> readVariable(const std::string& n) override { auto i = variables.find(n); return i == variables.end() ? pv::Result<V>{{}, pv::Err::variableType} : pv::Result<V>{i->second, pv::Err::ok}; }
    pv::Err writeVariable(const std::string& n, const V& v) override { variables[n] = v; return pv::Err::ok; }
    std::int32_t arraySize(const std::string& n) override { auto i = arrays.find(n); return i == arrays.end() ? -1 : std::int32_t(i->second.items.size()); }
    A readArray(const std::string& n, std::int32_t first, std::int32_t count) override {
        A r;
        auto i = arrays.find(n);
        if (i == arrays.end()) return r;
        r.type = i->second.type;
        for (std::int32_t k = first; k < first + count && k <= std::int32_t(i->second.items.size()); ++k) r.items.push_back(k ? i->second.items[std::size_t(k - 1)] : zero[n]);
        return r;
    }
    pv::Err writeArray(const std::string& n, std::int32_t row, const V& v) override { auto i = arrays.find(n); if (i == arrays.end()) return pv::Err::arrayName; if (row) i->second.items[std::size_t(row - 1)] = v; else zero[n] = v; return pv::Err::ok; }
    std::int32_t tableCount() override { return records.empty() ? 0 : 1; }
    std::int32_t fieldCount(std::int32_t) override { return 4; }
    pv::Result<pv::FieldInfo> fieldInfo(pv::FieldRef f) override {
        using T = pv::FieldInfo::Type;
        if (f.table != 1) return {{}, pv::Err::table};
        if (f.field < 1 || f.field > 4) return {{}, pv::Err::field};
        const T t[] = {T::text, T::text, T::number, T::date};
        return {{"People", "F" + std::to_string(f.field), t[f.field - 1]}, pv::Err::ok};
    }
    pv::Result<V> readField(pv::FieldRef f) override { if (current < 0) return {{}, pv::Err::noRecord}; return {records[std::size_t(current)][std::size_t(f.field - 1)], pv::Err::ok}; }
    pv::Err writeField(pv::FieldRef f, const V& v) override { if (current < 0) return pv::Err::noRecord; records[std::size_t(current)][std::size_t(f.field - 1)] = v; return pv::Err::ok; }
    std::int32_t keyField = 1;                                          // the primary key of table 1
    pv::FieldRef primaryKey(std::int32_t t) override { return t == 1 ? pv::FieldRef{1, keyField} : pv::FieldRef{}; }
    int failWrites = -1;                                                 // this many writes work, then one fails
    pv::Err writeSelection(std::int32_t, std::int32_t row, pv::FieldRef f, const V& v) override { if (row < 1 || row > selectionSize(1)) return pv::Err::noSelection; if (failWrites == 0) return pv::Err::locked; if (failWrites > 0) --failWrites; records[std::size_t(selection[std::size_t(row - 1)])][std::size_t(f.field - 1)] = v; return pv::Err::ok; }
    bool answer = false;                                                 // to confirm
    int asked = 0;
    bool confirm(const std::string&, const std::string&, const std::string&) override { ++asked; return answer; }
    std::int32_t selectionSize(std::int32_t) override { return std::int32_t(selection.size()); }
    pv::Result<std::vector<std::vector<V>>> readSelection(std::int32_t, const std::vector<pv::FieldRef>& f, std::int32_t first, std::int32_t count) override {
        log.push_back("read " + std::to_string(first) + "+" + std::to_string(count));
        std::vector<std::vector<V>> r(f.size());
        for (std::int32_t i = first; i < first + count && i <= std::int32_t(selection.size()); ++i) for (std::size_t k = 0; k < f.size(); ++k) r[k].push_back(records[std::size_t(selection[std::size_t(i - 1)])][std::size_t(f[k].field - 1)]);
        return {r, pv::Err::ok};
    }
    pv::Err sortSelection(std::int32_t, pv::FieldRef f, bool up) override {
        std::stable_sort(selection.begin(), selection.end(), [&](int a, int b) { auto k = [&](int i) { const V& v = records[std::size_t(i)][std::size_t(f.field - 1)]; return std::pair{v.number, v.text()}; }; return up ? k(a) < k(b) : k(b) < k(a); });
        return pv::Err::ok;
    }
    pv::Err sortArrays(const std::vector<std::string>& n, std::size_t key, bool up) override {
        std::vector<std::size_t> o(arrays[n[key]].items.size());
        for (std::size_t i = 0; i < o.size(); ++i) o[i] = i;
        auto k = [&](std::size_t i) { const V& v = arrays[n[key]].items[i]; return std::pair{v.number, v.text()}; };
        std::stable_sort(o.begin(), o.end(), [&](auto a, auto b) { return up ? k(a) < k(b) : k(b) < k(a); });
        for (const auto& x : n) { auto old = arrays[x].items; for (std::size_t i = 0; i < o.size(); ++i) arrays[x].items[i] = old[o[i]]; }
        return pv::Err::ok;
    }
    std::vector<V> calculatedColumn(const std::string& m, pv::AreaId, std::int32_t, std::int32_t, std::int32_t first, std::int32_t count) override { log.push_back(m + " " + std::to_string(first) + "+" + std::to_string(count)); std::vector<V> v; for (int i = 0; i < count; ++i) v.push_back(V::of((first + i) * 10)); return v; }
    pv::Result<pv::Bytes> readFile(const std::string& p) override { auto i = files.find(p); return i == files.end() ? pv::Result<pv::Bytes>{{}, pv::Err::notFound} : pv::Result<pv::Bytes>{i->second, pv::Err::ok}; }
    pv::Err writeFile(const std::string& p, const pv::Bytes& b) override { files[p] = b; return pv::Err::ok; }
    bool fileExists(const std::string& p) override { return files.count(p); }
    pv::Result<std::string> chooseFile(bool, const std::string&, std::int32_t&) override { return chosen.empty() ? pv::Result<std::string>{{}, pv::Err::cancelled} : pv::Result<std::string>{chosen, pv::Err::ok}; }
    std::string alerted;
    void alert(const std::string& s) override { alerted = s; }
    void setSystem(bool o, const std::string* d) override { ok = o; if (d) document = *d; }
};

// PV commands as a method would write them.
struct Session {
    FakeHost host;
    pv::CallResult last;
    std::int32_t area = 0;
    Session() { pv::Registry::shared().clear(); run("PV SET PLUGIN PROPERTY", 2, 50); run("PV SET PLUGIN PROPERTY", 3, 1000); area = number("PV New offscreen area"); }
    template <class... T> pv::Err run(const char* name, T... a) {
        std::vector<pv::Arg> v{make(a)...};
        const pv::CommandInfo* c = pv::findCommand(name);
        if (!c) { std::printf("no command %s\n", name); std::abort(); }
        while (v.size() < c->parameters.size()) v.push_back({});
        last = pv::call(host, c->selector, v);
        return last.error;
    }
    template <class... T> std::int32_t number(const char* n, T... a) { run(n, a...); return std::get<std::int32_t>(last.result.v); }
    template <class... T> double real(const char* n, T... a) { run(n, a...); return std::get<double>(last.result.v); }
    template <class... T> std::string text(const char* n, T... a) { run(n, a...); return std::get<std::string>(last.result.v); }
    template <class T> T out(int k) { for (auto& [i, v] : last.outputs) if (i == k) if (auto* p = std::get_if<T>(&v.v)) return *p; return T{}; }
    std::vector<std::int32_t> list(int k) { std::vector<std::int32_t> r; for (const auto& v : out<pv::ArrayValue>(k).items) r.push_back(std::int32_t(v.number)); return r; }
    static pv::Arg make(std::int32_t v) { return {v}; }
    static pv::Arg make(double v) { return {v}; }
    static pv::Arg make(const char* v) { return {std::string(v)}; }
    static pv::Arg make(std::string v) { return {v}; }
    static pv::Arg make(pv::Value v) { return {v}; }
    static pv::Arg make(pv::Bytes v) { return {v}; }
    static pv::Arg make(pv::ArrayValue v) { return {v}; }
    pv::AreaPtr ptr() { return pv::Registry::shared().get(area); }
};
inline pv::ArrayValue ints(std::initializer_list<int> l) { pv::ArrayValue a; a.type = pv::ArrayValue::Type::integer; for (int i : l) a.items.push_back(pv::Value::of(i)); return a; }
inline pv::ArrayValue strings(std::initializer_list<const char*> l) { pv::ArrayValue a; a.type = pv::ArrayValue::Type::text; for (const char* i : l) a.items.push_back(pv::Value::ofText(i)); return a; }
