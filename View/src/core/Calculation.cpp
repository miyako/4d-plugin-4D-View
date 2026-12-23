// Which formulas to calculate, in which order, and what they wait for.
#include "Document.h"
#include "Format.h"
#include "Text.h"
#include <chrono>
#include <cmath>
#include <ctime>

namespace pv {

double Document::now() {
    if (clock_) return clock_();
    std::time_t t = std::time(nullptr);
    std::tm l{};
#ifdef _WIN32
    localtime_s(&l, &t);
#else
    localtime_r(&t, &l);
#endif
    return double(daysFrom(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday)) * 86400 + l.tm_hour * 3600 + l.tm_min * 60 + l.tm_sec;
}
double Document::random() {
    if (!clock_ && seed_ == 0x9E3779B9u) seed_ ^= std::uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5;              // xorshift32
    return double(seed_) / 4294967296.0;
}

// ---- dependencies --------------------------------------------------------------------------------------------------

void Document::addDependencies(Pos p, const Formula& f) {
    Key k = key(p);
    formulas_.insert(k);
    bool is4D = false;
    visitRefs(f.root, [&](const Node& n) {
        if (n.op == Op::cell && n.a.col) readers_[key({n.a.col, n.a.row})].push_back(k);
        else if (n.op == Op::range && n.a.col && n.b.col) rangeReaders_.push_back({{n.a.col, n.a.row, n.b.col, n.b.row}, k});
        else if (n.op == Op::name) { if (auto r = named(n.text)) rangeReaders_.push_back({*r, k}); else is4D = true; }
        else if (n.op == Op::external || n.op == Op::field) is4D = true;
        else if (n.op == Op::function && std::string_view("Eval4D") == (functions()[std::size_t(n.number)].view ? functions()[std::size_t(n.number)].view : "")) is4D = true;
    });
    if (is4D) externals_.insert(k);
    else if (isVolatile(f.root)) volatile_.insert(k);
}
void Document::index() {
    if (indexed_) return;
    readers_.clear();
    rangeReaders_.clear();
    formulas_.clear();
    volatile_.clear();
    externals_.clear();
    s_.grid.each(all(), [&](Pos p, const Cell& c) { if (c.formula) addDependencies(p, *c.formula); });
    indexed_ = true;
}
void Document::structureChanged() {
    indexed_ = false;
    index();
    recalculateAll();
}
void Document::recalculateAll() {
    index();
    dirty_ = formulas_;
    changed_.clear();
    requests_.clear();
    requested_.clear();
    answers_.clear();
    ++version_;
}
void Document::recalculate(bool external) {
    index();
    propagate();
    for (Key k : volatile_) if (dirty_.insert(k).second) changed_.push_back(pos(k));
    if (external) for (Key k : externals_) if (dirty_.insert(k).second) { changed_.push_back(pos(k)); answers_.erase(k); }
    propagate();
    ++version_;
}
void Document::changed(Pos p) {
    changed_.push_back(p);
    modified = true;
    ++version_;
}
void Document::propagate() {
    index();
    if (changed_.empty()) return;
    if (changed_.size() > 1000 && changed_.size() * rangeReaders_.size() > 1000000) { changed_.clear(); dirty_ = formulas_; return; }
    for (Key k : volatile_) if (dirty_.insert(k).second) changed_.push_back(pos(k));
    while (!changed_.empty()) {
        Pos p = changed_.back();
        changed_.pop_back();
        auto mark = [&](Key k) { if (dirty_.insert(k).second) changed_.push_back(pos(k)); };
        if (auto i = readers_.find(key(p)); i != readers_.end()) for (Key k : i->second) mark(k);
        for (const auto& [r, k] : rangeReaders_) if (r.contains(p)) mark(k);
    }
}

// ---- evaluation ---------------------------------------------------------------------------------------------------------

// Calculates a cell and everything it reads. Uses a list, not recursion: a running total has as many levels as rows.
bool Document::settle(Pos first) {
    propagate();
    if (dirty_.empty() || !dirty_.count(key(first))) return true;
    if (!automatic && !fresh_.count(key(first))) return true;                    // keeps its last value until Calculate Now
    std::vector<Key> stack{key(first)};
    std::unordered_set<Key> blocked;                                             // wait for 4D
    active_.clear();
    auto finish = [&](Key k, Value v) {
        Pos p = pos(k);
        if (const Cell* c = s_.grid.find(p); c && !(c->value == v)) { s_.grid.at(p).value = std::move(v); ++version_; }
        dirty_.erase(k);
        fresh_.erase(k);
        answers_.erase(k);
    };
    while (!stack.empty()) {
        Key k = stack.back();
        const Cell* c = s_.grid.find(pos(k));
        if (!dirty_.count(k) || blocked.count(k)) { stack.pop_back(); active_.erase(k); continue; }
        if (!c || !c->formula) { dirty_.erase(k); continue; }
        FormulaPtr f = c->formula;
        if (!f->supported) { dirty_.erase(k); fresh_.erase(k); continue; }         // keeps the value that came with it
        bool cycle = false, wait = false;
        if (active_.insert(k).second) {                                           // first visit: the cells it reads come first
            std::size_t before = stack.size();
            auto want = [&](Key q) {
                if (!dirty_.count(q)) return;
                if (active_.count(q)) cycle = true;
                else stack.push_back(q);
            };
            visitRefs(f->root, [&](const Node& n) {
                Range r;
                if (n.op == Op::cell && n.a.col) { want(key({n.a.col, n.a.row})); return; }
                if (n.op == Op::range && n.a.col && n.b.col) r = {n.a.col, n.a.row, n.b.col, n.b.row};
                else if (n.op == Op::name) { if (auto x = named(n.text)) r = *x; }
                if (!r.left) return;
                if (std::int64_t(dirty_.size()) < r.count()) { for (Key q : dirty_) if (r.contains(pos(q))) want(q); }
                else for (std::int32_t y = r.top; y <= r.bottom; ++y) for (std::int32_t x = r.left; x <= r.right; ++x) want(key({x, y}));
            });
            if (cycle) { stack.resize(before); finish(k, Value::ofError(FormulaError::cycle)); continue; }
            if (stack.size() != before) continue;
        } else {
            visitRefs(f->root, [&](const Node& n) { if (n.op == Op::cell && n.a.col && blocked.count(key({n.a.col, n.a.row}))) wait = true; });
            if (wait) { blocked.insert(k); continue; }
        }
        current_ = pos(k);
        need_.reset();
        waiting_ = false;
        Evaluation e = evaluate(*f, current_, *this);
        if (e.ready) { finish(k, std::move(e.value)); continue; }
        if (need_ && !waiting_) {
            Key q = key(*need_);
            if (active_.count(q) && q != k && !blocked.count(q)) { finish(k, Value::ofError(FormulaError::cycle)); continue; }
            if (q == k) { finish(k, Value::ofError(FormulaError::cycle)); continue; }
            if (!blocked.count(q)) { stack.push_back(q); continue; }
        }
        blocked.insert(k);
    }
    active_.clear();
    return blocked.empty();
}
bool Document::cell(Pos p, Value& v) {
    if (s_.dynamic.contains(p)) { bool ready = true; dynamicCell(p, v, ready); if (!ready) waiting_ = true; return ready; }
    if (dirty_.count(key(p)) && (automatic || fresh_.count(key(p)))) { need_ = p; return false; }
    const Cell* c = s_.grid.find(p);
    v = c ? c->value : Value{};
    return true;
}
bool Document::each(const Range& r, const std::function<void(Pos, const Value&)>& fn) {
    bool ready = true;
    std::vector<std::pair<Pos, const Cell*>> list;
    s_.grid.each(r, [&](Pos p, const Cell& c) {
        if (!ready || s_.dynamic.contains(p)) return;
        if (c.formula && dirty_.count(key(p)) && (automatic || fresh_.count(key(p)))) { need_ = p; ready = false; return; }
        if (!c.value.empty()) list.push_back({p, &c});
    });
    if (!ready) return false;
    if (s_.dynamic.active() && s_.dynamic.range().meets(r))
        for (std::int32_t y = r.top; y <= std::min(r.bottom, s_.dynamic.rows); ++y) for (std::int32_t x = r.left; x <= std::min(r.right, std::int32_t(s_.dynamic.columns.size())); ++x) {
            Value v;
            bool here = true;
            dynamicCell({x, y}, v, here);
            if (!here) { waiting_ = true; ready = false; }
            else if (ready && !v.empty()) fn({x, y}, v);
        }
    if (!ready) return false;
    for (const auto& [p, c] : list) fn(p, c->value);
    return true;
}
std::optional<Range> Document::named(const std::string& n) {
    auto i = name(n);
    if (i == s_.names.end()) return {};
    return i->range;
}
static bool listed(const std::vector<std::string>& list, const std::string& name) {
    std::string l = lower(name);
    return std::any_of(list.begin(), list.end(), [&](const std::string& s) { return lower(s) == l; });
}
bool Document::allowsMethod(const std::string& n) const { return !blocked() || listed(allowedMethods, n); }
bool Document::allowsVariable(const std::string& n) const { return !blocked() || listed(allowedVariables, n); }
bool Document::allowed(const ExternalCall& c) const {
    if (!forbidden) return true;
    if (c.kind == ExternalCall::Kind::evaluate || c.kind == ExternalCall::Kind::field) return false;
    return listed(allowedMethods, c.name) || listed(allowedCommands, c.name) || (c.kind == ExternalCall::Kind::name && listed(allowedVariables, c.name));
}
bool Document::external(const ExternalCall& c, Value& v) {
    if (!allowed(c)) { v = Value::ofError(FormulaError::blocked); return true; }
    std::string id = c.key();
    if (auto i = answers_.find(key(current_)); i != answers_.end()) if (auto k = i->second.find(id); k != i->second.end()) { v = k->second; return true; }
    waiting_ = true;
    if (requested_.insert(cellName(current_) + "|" + id).second) { Request r; r.at = current_; r.call = c; requests_.push_back(std::move(r)); }
    return false;
}
std::vector<Request> Document::takeRequests() {
    std::vector<Request> r = std::move(requests_);
    requests_.clear();
    return r;
}
void Document::answer(const Request& r, Value v) {
    requested_.erase(cellName(r.at) + "|" + r.call.key());
    if (r.kind == Request::Kind::external && formulas_.count(key(r.at))) answers_[key(r.at)][r.call.key()] = std::move(v);
}

// ---- dynamic areas -----------------------------------------------------------------------------------------------------------

void Document::setDynamic(Dynamic d) {
    Range r = d.range();
    if (d.active()) s_.grid.change({1, 1, r.right, s_.rows}, [&](Pos p, Cell& c) { if (p.row <= d.rows) { c.value = {}; c.formula = nullptr; c.extra = nullptr; } });
    s_.dynamic = std::move(d);
    pages_.clear();
    structureChanged();
}
void Document::dynamicCell(Pos p, Value& v, bool& ready) {
    std::int32_t page = (p.row - 1) / kPage;
    auto i = pages_.find(page);
    if (i == pages_.end()) {
        ready = false;
        if (requested_.insert("page" + std::to_string(page)).second) { Request r; r.kind = Request::Kind::page; r.page = page; requests_.push_back(r); }
        return;
    }
    std::size_t c = std::size_t(p.col - 1), y = std::size_t((p.row - 1) % kPage);
    v = c < i->second.size() && y < i->second[c].size() ? i->second[c][y] : Value{};
}
void Document::answerPage(std::int32_t page, std::vector<std::vector<Value>> columns) {
    requested_.erase("page" + std::to_string(page));
    if (pages_.size() > 20000) pages_.clear();                                       // two million rows
    pages_[page] = std::move(columns);
    ++version_;
}
void Document::setDynamicValue(Pos p, Value v) {
    if (auto i = pages_.find((p.row - 1) / kPage); i != pages_.end() && std::size_t(p.col - 1) < i->second.size()) {
        auto& column = i->second[std::size_t(p.col - 1)];
        std::size_t y = std::size_t((p.row - 1) % kPage);
        if (column.size() <= y) column.resize(y + 1);
        column[y] = std::move(v);
    }
    changed(p);
}

// ---- reading -------------------------------------------------------------------------------------------------------------------------

bool Document::ready(Pos p) {
    if (s_.dynamic.contains(p)) { Value v; bool r = true; dynamicCell(p, v, r); return r; }
    const Cell* c = s_.grid.find(p);
    return !c || !c->formula || settle(p);
}
Value Document::value(Pos p) {
    if (s_.dynamic.contains(p)) { Value v; bool r = true; dynamicCell(p, v, r); return v; }
    const Cell* c = s_.grid.find(p);
    if (!c) return {};
    if (c->formula) { settle(p); c = s_.grid.find(p); }
    return c ? c->value : Value{};
}

}  // namespace pv
