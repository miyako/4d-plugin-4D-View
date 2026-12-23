// Text layout with SkParagraph. From 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT).
#include "Skia.h"
#include "core/Text.h"

#include "include/core/SkTypeface.h"
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skunicode/include/SkUnicode_icu.h"
#if defined(__APPLE__)
#include "include/ports/SkFontMgr_mac_ct.h"
#elif defined(_WIN32)
#include "include/ports/SkTypeface_win.h"
#else
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"
#endif

#include <algorithm>
#include <cmath>
#include <list>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace pv::render {
namespace tl = skia::textlayout;
namespace {

// SkParagraph and its font collection are not thread-safe: one lock covers layout and painting.
std::recursive_mutex& textMutex() { static auto* m = new std::recursive_mutex; return *m; }
const char* fallbackFamily() {
#if defined(_WIN32)
    return "Arial";
#elif defined(__APPLE__)
    return "Helvetica";
#else
    return "DejaVu Sans";
#endif
}
struct Laid { std::unique_ptr<tl::Paragraph> paragraph; std::u16string text; bool empty = false; double width = 0, height = 0; std::vector<tl::LineMetrics> lines; };

class Engine {
public:
    Engine() {
        fonts_ = sk_make_sp<tl::FontCollection>();
        fonts_->setDefaultFontManager(fontManager(), fallbackFamily());
        fonts_->enableFontFallback();
        fonts_->getParagraphCache()->turnOn(false);
        unicode_ = SkUnicodes::ICU::Make();
    }
    std::shared_ptr<Laid> layout(const std::u16string& t, const Look& k, double width, Align a) {
        std::string key;
        auto add = [&](const auto& v) { key.append(reinterpret_cast<const char*>(&v), sizeof v); };
        add(width); add(a); add(k.size); add(k.face); add(k.color);
        key += k.font;
        key += '\0';
        key.append(reinterpret_cast<const char*>(t.data()), t.size() * 2);
        if (auto i = index_.find(key); i != index_.end()) { order_.splice(order_.begin(), order_, i->second); return i->second->second; }
        auto l = make(t, k, width, a);
        order_.emplace_front(key, l);
        index_[key] = order_.begin();
        if (order_.size() > 6000) { index_.erase(order_.back().first); order_.pop_back(); }
        return l;
    }
    std::pair<std::int32_t, std::int32_t> cluster(const std::u16string& t, std::int32_t i) {
        std::int32_t n = std::int32_t(t.size());
        if (i <= 0 || i >= n) return {std::clamp(i, 0, n), std::clamp(i, 0, n)};
        if (t[std::size_t(i)] < 0x300 && t[std::size_t(i - 1)] < 0x300) return {i, i};
        if (t != graphemeText_) {
            graphemeText_ = t;
            graphemes_.clear();
            auto it = unicode_->makeBreakIterator("en", SkUnicode::BreakType::kGraphemes);
            if (it && it->setText(graphemeText_.data(), int(graphemeText_.size()))) for (int p = it->first();; p = it->next()) { graphemes_.push_back(p); if (it->isDone() || p >= n) break; }
        }
        auto hi = std::lower_bound(graphemes_.begin(), graphemes_.end(), i);
        if (hi == graphemes_.end() || *hi == i) return {i, i};
        return {hi == graphemes_.begin() ? 0 : *(hi - 1), *hi};
    }

private:
    tl::TextStyle style(const Look& k) {
        tl::TextStyle t;
        t.setFontFamilies({SkString(k.font.c_str()), SkString(fallbackFamily())});
        t.setFontSize(SkScalar(std::max(1.0, k.size)));
        t.setFontStyle({k.face & bold ? SkFontStyle::kBold_Weight : SkFontStyle::kNormal_Weight, SkFontStyle::kNormal_Width, k.face & italic ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant});
        t.setSubpixel(true);
        t.setFontHinting(SkFontHinting::kNone);
        t.setFontEdging(SkFont::Edging::kAntiAlias);
        SkColor c = opaque(k.color);
        t.setColor(c);
        if (k.face & condensed) t.setLetterSpacing(SkScalar(-k.size * 0.06));
        if (k.face & extended) t.setLetterSpacing(SkScalar(k.size * 0.08));
        if (k.face & outline) { SkPaint p; p.setAntiAlias(true); p.setColor(c); p.setStyle(SkPaint::kStroke_Style); p.setStrokeWidth(SkScalar(std::max(0.5, k.size / 24))); t.setForegroundPaint(p); }
        if (k.face & shadow) t.addShadow({SkColorSetA(c, 90), {SkScalar(std::max(1.0, k.size / 14)), SkScalar(std::max(1.0, k.size / 14))}, 0});
        if (k.face & underline) { t.setDecoration(tl::TextDecoration::kUnderline); t.setDecorationColor(c); t.setDecorationMode(tl::TextDecorationMode::kThrough); }
        return t;
    }
    std::shared_ptr<Laid> make(const std::u16string& t, const Look& k, double width, Align a) {
        auto l = std::make_shared<Laid>();
        l->empty = t.empty();
        l->text = l->empty ? u"x" : t;
        std::replace(l->text.begin(), l->text.end(), u'\r', u'\n');
        tl::ParagraphStyle p;
        p.setTextStyle(style(k));
        p.setTextAlign(a == Align::center ? tl::TextAlign::kCenter : a == Align::right ? tl::TextAlign::kRight : tl::TextAlign::kLeft);
        p.setApplyRoundingHack(false);
        p.setReplaceTabCharacters(true);
        p.turnHintingOff();
        auto b = tl::ParagraphBuilder::make(p, fonts_, unicode_);
        b->pushStyle(style(k));
        b->addText(l->text);
        b->pop();
        l->paragraph = b->Build();
        l->paragraph->layout(width > 0 ? SkScalar(std::max(1.0, width)) : 1e6f);
        l->width = l->empty ? 0 : l->paragraph->getLongestLine();
        if (width <= 0 && a != Align::left) l->paragraph->layout(SkScalar(std::ceil(l->width) + 1));
        l->height = l->paragraph->getHeight();
        l->paragraph->getLineMetrics(l->lines);
        return l;
    }
    sk_sp<tl::FontCollection> fonts_;
    sk_sp<SkUnicode> unicode_;
    std::list<std::pair<std::string, std::shared_ptr<Laid>>> order_;
    std::unordered_map<std::string, std::list<std::pair<std::string, std::shared_ptr<Laid>>>::iterator> index_;
    std::u16string graphemeText_;
    std::vector<std::int32_t> graphemes_;
};
Engine& engine() { static Engine* e = new Engine; return *e; }     // never destroyed: 4D unloads plugins late
}  // namespace

sk_sp<SkFontMgr> fontManager() {
    static sk_sp<SkFontMgr>* m = new sk_sp<SkFontMgr>(
#if defined(__APPLE__)
        SkFontMgr_New_CoreText(nullptr)
#elif defined(_WIN32)
        SkFontMgr_New_DirectWrite()
#else
        SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType())
#endif
    );
    return *m;
}
std::vector<std::string> families() {
    static const auto* v = [] {
        std::lock_guard g(textMutex());
        auto* out = new std::vector<std::string>;
        for (int i = 0; i < fontManager()->countFamilies(); ++i) { SkString s; fontManager()->getFamilyName(i, &s); if (!s.isEmpty() && s[0] != '.') out->push_back(s.c_str()); }
        std::sort(out->begin(), out->end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
        out->erase(std::unique(out->begin(), out->end()), out->end());
        return out;
    }();
    return *v;
}
bool installed(const std::string& name) {
    static const auto* set = [] { auto* s = new std::unordered_set<std::string>; for (const auto& f : families()) s->insert(lower(f)); return s; }();
    return set->count(lower(name)) != 0;
}
Size measure(const std::u16string& t, const Look& k, double width) { std::lock_guard g(textMutex()); auto l = engine().layout(t, k, width, Align::left); return {l->width, l->height}; }
std::int32_t hitText(const std::u16string& t, const Look& k, double width, Point p, Align a) {
    if (t.empty()) return 0;
    std::lock_guard g(textMutex());
    auto l = engine().layout(t, k, width, a);
    auto r = l->paragraph->getGlyphPositionAtCoordinate(SkScalar(p.x), SkScalar(std::clamp(p.y, 0.0, std::max(0.0, l->height - 0.01))));
    return std::clamp<std::int32_t>(r.position, 0, std::int32_t(t.size()));
}
Rect caretRect(const std::u16string& t, const Look& k, double width, std::int32_t i, Align a) {
    std::lock_guard lock(textMutex());
    auto l = engine().layout(t, k, width, a);
    if (l->empty || l->lines.empty()) return {a == Align::center ? width / 2 : a == Align::right ? width : 0, 0, 1, l->height};
    i = std::clamp(i, 0, std::int32_t(t.size()));
    double top = 0;
    const tl::LineMetrics* line = &l->lines.back();
    for (const auto& m : l->lines) { line = &m; if (&m == &l->lines.back() || std::size_t(i) < m.fEndIncludingNewline) break; top += m.fHeight; }
    double x = line->fLeft;
    tl::Paragraph::GlyphInfo g;
    if (std::size_t(i) > line->fStartIndex) {
        if (l->paragraph->getGlyphInfoAtUTF16Offset(std::size_t(i - 1), &g)) x = g.fDirection == tl::TextDirection::kLtr ? g.fGraphemeLayoutBounds.right() : g.fGraphemeLayoutBounds.left();
    } else if (std::size_t(i) < l->text.size() && l->text[std::size_t(i)] != u'\n' && l->paragraph->getGlyphInfoAtUTF16Offset(std::size_t(i), &g)) x = g.fDirection == tl::TextDirection::kLtr ? g.fGraphemeLayoutBounds.left() : g.fGraphemeLayoutBounds.right();
    return {x, top, 1, line->fHeight};
}
std::vector<Rect> selectionRects(const std::u16string& t, const Look& k, double width, std::int32_t from, std::int32_t to, Align a) {
    std::lock_guard g(textMutex());
    std::vector<Rect> out;
    if (t.empty() || from >= to) return out;
    for (const auto& b : engine().layout(t, k, width, a)->paragraph->getRectsForRange(unsigned(from), unsigned(to), tl::RectHeightStyle::kMax, tl::RectWidthStyle::kTight)) out.push_back({b.rect.x(), b.rect.y(), std::max(2.0f, b.rect.width()), b.rect.height()});
    return out;
}
std::int32_t clusterStart(const std::u16string& t, std::int32_t i) { std::lock_guard g(textMutex()); return engine().cluster(t, i).first; }
std::int32_t clusterEnd(const std::u16string& t, std::int32_t i) { std::lock_guard g(textMutex()); return engine().cluster(t, i).second; }
void paintText(SkCanvas& c, const std::u16string& t, const Look& k, const Rect& box, Align a, bool wrap) {
    if (t.empty()) return;
    std::lock_guard g(textMutex());
    auto l = engine().layout(t, k, wrap ? box.width : 0, a);
    double x = box.x;
    if (!wrap && a != Align::left) x += (box.width - std::ceil(l->width) - 1) * (a == Align::center ? 0.5 : 1);
    l->paragraph->paint(&c, SkScalar(x), SkScalar(box.y));
}

}  // namespace pv::render
