#include "Grid.h"

namespace pv {

const Cell* Grid::find(Pos p) const {
    if (p.col < 1 || p.row < 1) return nullptr;
    auto i = map_->find(key(p));
    if (i == map_->end()) return nullptr;
    std::size_t s = slot(p);
    return i->second->live[s] ? &i->second->cells[s] : nullptr;
}
Grid::Map& Grid::own() {
    if (map_.use_count() > 1) map_ = std::make_shared<Map>(*map_);
    return *map_;
}
Cell& Grid::at(Pos p) {
    auto& c = own()[key(p)];
    if (!c) c = std::make_shared<Chunk>();
    else if (c.use_count() > 1) c = std::make_shared<Chunk>(*c);
    std::size_t s = slot(p);
    if (!c->live[s]) {
        c->live[s] = true;
        ++c->count;
        if (usedKnown_) used_ = used_.left ? Range{std::min(used_.left, p.col), std::min(used_.top, p.row), std::max(used_.right, p.col), std::max(used_.bottom, p.row)} : Range{p.col, p.row, p.col, p.row};
    }
    return c->cells[s];
}
void Grid::settle(Pos p) {
    auto i = map_->find(key(p));
    if (i == map_->end()) return;
    std::size_t s = slot(p);
    if (!i->second->live[s] || !i->second->cells[s].blank()) return;
    at(p) = {};
    auto k = map_->find(key(p));
    k->second->live[s] = false;
    if (p.col == used_.left || p.col == used_.right || p.row == used_.top || p.row == used_.bottom) usedKnown_ = false;
    if (--k->second->count == 0) map_->erase(k);
}
void Grid::each(const Range& r, const std::function<void(Pos, const Cell&)>& fn) const {
    if (r.left < 1 || r.top < 1 || r.right < r.left || r.bottom < r.top) return;
    std::uint32_t c0 = std::uint32_t((r.left - 1) / kColumns), c1 = std::uint32_t((r.right - 1) / kColumns);
    std::uint64_t lastBand = std::uint64_t((r.bottom - 1) / kRows);
    std::vector<std::pair<std::int32_t, const Chunk*>> line;
    for (auto i = map_->lower_bound(std::uint64_t((r.top - 1) / kRows) << 32); i != map_->end() && i->first >> 32 <= lastBand;) {
        std::uint64_t band = i->first >> 32;
        line.clear();
        for (i = map_->lower_bound(band << 32 | c0); i != map_->end() && i->first <= (band << 32 | c1); ++i) line.push_back({std::int32_t(std::uint32_t(i->first)) * kColumns, i->second.get()});
        std::int32_t first = std::int32_t(band) * kRows;
        for (std::int32_t y = std::max(0, r.top - 1 - first); y < kRows && first + y < r.bottom && !line.empty(); ++y)
            for (const auto& [x0, c] : line)
                for (std::int32_t x = 0; x < kColumns; ++x) {
                    std::size_t s = std::size_t(y * kColumns + x);
                    if (c->live[s] && x0 + x + 1 >= r.left && x0 + x + 1 <= r.right) fn({x0 + x + 1, first + y + 1}, c->cells[s]);
                }
        i = map_->lower_bound((band + 1) << 32);
    }
}
void Grid::change(const Range& r, const std::function<void(Pos, Cell&)>& fn) {
    std::vector<Pos> list;
    each(r, [&](Pos p, const Cell&) { list.push_back(p); });
    for (Pos p : list) { fn(p, at(p)); settle(p); }
}
std::vector<std::pair<Pos, Cell>> Grid::take(const Range& r) {
    std::vector<std::pair<Pos, Cell>> out;
    each(r, [&](Pos p, const Cell& c) { out.push_back({p, c}); });
    for (const auto& k : out) erase(k.first);
    return out;
}
Range Grid::used(bool contentOnly) const {
    if (!contentOnly && usedKnown_) return used_;
    Range r;
    for (const auto& [k, c] : *map_) {
        std::int32_t x0 = std::int32_t(std::uint32_t(k)) * kColumns, y0 = std::int32_t(k >> 32) * kRows;
        if (r.left && x0 + 1 >= r.left && x0 + kColumns <= r.right && y0 + 1 >= r.top && y0 + kRows <= r.bottom) continue;
        for (std::size_t s = 0; s < c->cells.size(); ++s) {
            if (!c->live[s] || (contentOnly && !c->cells[s].content())) continue;
            std::int32_t x = x0 + std::int32_t(s) % kColumns + 1, y = y0 + std::int32_t(s) / kColumns + 1;
            if (!r.left) r = {x, y, x, y};
            else r = {std::min(r.left, x), std::min(r.top, y), std::max(r.right, x), std::max(r.bottom, y)};
        }
    }
    if (!contentOnly) { used_ = r; usedKnown_ = true; }
    return r;
}
std::size_t Grid::stored() const { std::size_t n = 0; for (const auto& k : *map_) n += std::size_t(k.second->count); return n; }

}  // namespace pv
