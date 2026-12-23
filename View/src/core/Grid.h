// Sparse storage. Copies are cheap: they share everything until one of them changes.
#pragma once
#include "Cell.h"
#include <algorithm>
#include <functional>
#include <map>

namespace pv {

class Grid {
public:
    const Cell* find(Pos) const;                  // nullptr: nothing is stored
    Cell& at(Pos);                                // for writing; creates it
    void settle(Pos);                             // after writing: frees a cell that became blank
    void set(Pos p, Cell c) { at(p) = std::move(c); settle(p); }
    void erase(Pos p) { if (find(p)) { at(p) = {}; settle(p); } }
    // Row by row. The function may not change the grid.
    void each(const Range&, const std::function<void(Pos, const Cell&)>&) const;
    void change(const Range&, const std::function<void(Pos, Cell&)>&);       // stored cells only
    std::vector<std::pair<Pos, Cell>> take(const Range&);                     // removes them
    Range used(bool contentOnly = false) const;                               // left = 0 when empty
    std::size_t stored() const;
    bool empty() const { return map_->empty(); }
private:
    static constexpr std::int32_t kRows = 64, kColumns = 4;
    struct Chunk { std::array<Cell, kRows * kColumns> cells; std::int32_t count = 0; std::array<bool, kRows * kColumns> live{}; };
    using Map = std::map<std::uint64_t, std::shared_ptr<Chunk>>;
    static std::uint64_t key(Pos p) { return std::uint64_t((p.row - 1) / kRows) << 32 | std::uint32_t((p.col - 1) / kColumns); }
    static std::size_t slot(Pos p) { return std::size_t((p.row - 1) % kRows * kColumns + (p.col - 1) % kColumns); }
    Map& own();
    mutable Range used_;                          // of every stored cell, kept when known: it is asked for in every frame
    mutable bool usedKnown_ = false;
    std::shared_ptr<Map> map_ = std::make_shared<Map>();
};

// A property of consecutive rows or columns: runs of equal values over 1, 2, 3...
template <class T> class Runs {
public:
    const T& at(std::int32_t i) const { static const T none{}; auto r = runs_.upper_bound(i); if (r == runs_.begin()) return none; --r; return i <= r->second.last ? r->second.value : none; }
    void change(std::int32_t first, std::int32_t last, const std::function<void(T&)>& fn) {
        split(first);
        split(last + 1);
        for (std::int32_t i = first; i <= last;) {
            auto r = runs_.lower_bound(i);
            if (r == runs_.end() || r->first > last) { T v{}; fn(v); if (!(v == T{})) runs_[i] = {last, v}; break; }
            if (r->first > i) { T v{}; fn(v); std::int32_t end = r->first - 1; if (!(v == T{})) runs_[i] = {end, v}; i = end + 1; continue; }
            std::int32_t end = r->second.last;
            fn(r->second.value);
            if (r->second.value == T{}) runs_.erase(r);
            i = end + 1;
        }
        join();
    }
    void shift(std::int32_t at, std::int32_t count) {                          // count > 0 inserts before at; < 0 deletes from at
        if (count < 0) { std::int32_t last = at - count - 1; split(at); split(last + 1); for (auto r = runs_.lower_bound(at); r != runs_.end() && r->first <= last;) r = runs_.erase(r); }
        else split(at);
        std::map<std::int32_t, Run> moved;
        for (auto r = runs_.lower_bound(at); r != runs_.end(); r = runs_.erase(r)) moved[r->first + count] = {r->second.last + count, std::move(r->second.value)};
        runs_.merge(moved);
        join();
    }
    void each(const std::function<void(std::int32_t first, std::int32_t last, const T&)>& fn) const { for (const auto& [i, r] : runs_) fn(i, r.last, r.value); }
    bool empty() const { return runs_.empty(); }
    void clear() { runs_.clear(); }
private:
    struct Run { std::int32_t last; T value; };
    void split(std::int32_t i) { auto r = runs_.lower_bound(i); if (r == runs_.begin()) return; --r; if (r->first < i && r->second.last >= i) { Run tail{r->second.last, r->second.value}; r->second.last = i - 1; runs_[i] = std::move(tail); } }
    void join() { for (auto r = runs_.begin(); r != runs_.end();) { auto n = std::next(r); if (n != runs_.end() && r->second.last + 1 == n->first && r->second.value == n->second.value) { r->second.last = n->second.last; runs_.erase(n); } else r = n; } }
    std::map<std::int32_t, Run> runs_;
};

}  // namespace pv
