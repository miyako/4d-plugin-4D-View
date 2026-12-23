// Times for sheets of 10,000, 100,000 and 1,000,000 rows, dense (5 columns) and sparse (a cell every 100 rows): view_bench [rows...]
#include "codec/Codec.h"
#include "commands/Commands.h"
#include "fake_host.h"
#include "render/Render.h"
#include "ui/Editor.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#if defined(__APPLE__)
#include <mach/mach.h>
static double megabytes() { task_vm_info_data_t i; mach_msg_type_number_t n = TASK_VM_INFO_COUNT; task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&i), &n); return double(i.phys_footprint) / 1e6; }
#else
static double megabytes() { return 0; }
#endif

using namespace pv;
namespace {
double timed(const std::function<void()>& f) { auto s = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s).count(); }
void sheet(std::int32_t rows, bool dense) {
    FakeHost h;
    double before = megabytes();
    AreaPtr a = Registry::shared().create(Area::Kind::form);
    Document& d = a->document;
    if (rows > d.sheet().rows && d.resize(d.sheet().columns, rows) != Err::ok) { std::printf("%d rows: refused\n", rows); return; }
    double fill = timed([&] {
        std::lock_guard g(a->mutex);
        for (std::int32_t r = 1; r <= rows; r += dense ? 1 : 100) {
            d.setValue({1, r}, Value::ofText("Item " + std::to_string(r % 1000)));
            d.setValue({2, r}, Value::of(r * 0.5));
            if (dense) { d.setValue({3, r}, Value::of(r % 97)); d.setValue({4, r}, Value::ofDate(45000 + r % 365)); d.setText({5, r}, "=B" + std::to_string(r) + "*C" + std::to_string(r)); }
        }
        d.setText({7, 1}, "=Sum(B1:B" + std::to_string(rows) + ")");
    });
    double calculate = timed([&] { d.recalculateAll(); settle(h, a); d.value({7, 1}); if (dense) for (std::int32_t r = 1; r <= rows; ++r) d.value({5, r}); });
    double change = timed([&] { d.setValue({2, 1}, Value::of(7)); settle(h, a); d.value({7, 1}); });
    double memory = megabytes() - before;
    ui::Editor e(a);
    e.setViewport(1200, 800, 2);
    Bytes px(2400 * 1600 * 4);
    double first = timed([&] { e.render(px.data(), 2400, 1600, 2400 * 4); });
    double frame = timed([&] { for (int i = 0; i < 10; ++i) e.render(px.data(), 2400, 1600, 2400 * 4); }) / 10;
    Bytes x;
    double save = timed([&] { x = writeXlsx(d); });
    double open = timed([&] { Document o; readXlsx(x, o); });
    double sum = 7;                     // row 1 is 7 now, it was 0.5
    for (std::int32_t r = dense ? 2 : 101; r <= rows; r += dense ? 1 : 100) sum += r * 0.5;
    if (d.value({7, 1}).number != sum) { std::printf("%d rows: the sum is %f, not %f\n", rows, d.value({7, 1}).number, sum); std::exit(1); }
    std::printf("| %9d | %s | %7.0f | %7.0f | %7.1f | %6.0f | %6.1f | %6.1f | %7.0f | %7.0f | %6.1f |\n", rows, dense ? "dense " : "sparse", fill, calculate, change, memory, first, frame, save, open, double(x.size()) / 1e6);
    std::fflush(stdout);
    Registry::shared().destroy(a->id);
}
}  // namespace

int main(int argc, char** argv) {
    render::install();
    std::vector<int> rows;
    for (int i = 1; i < argc; ++i) rows.push_back(std::atoi(argv[i]));
    if (rows.empty()) rows = {10000, 100000, 1000000};
    std::puts("|      rows | cells  | fill ms | calc ms | edit ms | mem MB | 1st ms | frame  | save ms | open ms | xlsx MB |\n|---|---|---|---|---|---|---|---|---|---|---|");
    for (int r : rows) for (bool dense : {false, true}) sheet(r, dense);
}
