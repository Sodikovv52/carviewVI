// Команды без окна: проверка, снимок, сравнение.
#include "checks.h"
#include "shot.h"
#include <io.h>

static void out(const Str& s, bool err = false) {      // в консоль пишем напрямую в юникоде, в файл и конвейер в UTF-8
    HANDLE h = GetStdHandle(err ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE); DWORD m, n; if (GetConsoleMode(h, &m)) { WStr w = wide(s); WriteConsoleW(h, w.data(), (DWORD)w.size(), &n, nullptr); } else WriteFile(h, s.data(), (DWORD)s.size(), &n, nullptr);
}
static int fail(const Str& s) { out("carviewVI: " + s + "\n", true); return 2; }
static const char* help() {
    return L("carviewVI-cli: проверка собранной машины GTA VI без запуска игры\n\n"
             "  carviewVI-cli check <папка> [--json файл]\n"
             "  carviewVI-cli diff  <папка1> <папка2> [--json файл]\n"
             "  carviewVI-cli shot  <папка> --out файл.png [параметры]\n"
             "  carviewVI-cli info  <папка>\n\n"
             "Общее: --car имя (если машин в папке несколько), --stock папка с родными файлами, --lang ru|en\n"
             "Для shot: --variant police1 --view 1..9 или --cam \"x,y,z,tx,ty,tz\" --fov 35 --size 1600x900\n"
             "          --lights head,tail,siren --open boot,door_lf=0.5 --level near0|mid0|mid1|far0 --mode look|bone|mat|panel\n"
             "          --night --wire --points --phase 0|1 --photo снимок.jpg --alpha 0.5 --compare папка|stock\n"
             "Вместо папки можно написать stock: родная машина (нужен --car).\n"
             "Код выхода: 0 ошибок нет, 1 ошибки есть, 2 неверная команда или папка.\n",
             "carviewVI-cli: checks a built GTA VI car without starting the game\n\n"
             "  carviewVI-cli check <folder> [--json file]\n"
             "  carviewVI-cli diff  <folder1> <folder2> [--json file]\n"
             "  carviewVI-cli shot  <folder> --out file.png [options]\n"
             "  carviewVI-cli info  <folder>\n\n"
             "Common: --car name (when the folder holds several cars), --stock folder with stock files, --lang ru|en\n"
             "For shot: --variant police1 --view 1..9 or --cam \"x,y,z,tx,ty,tz\" --fov 35 --size 1600x900\n"
             "          --lights head,tail,siren --open boot,door_lf=0.5 --level near0|mid0|mid1|far0 --mode look|bone|mat|panel\n"
             "          --night --wire --points --phase 0|1 --photo shot.jpg --alpha 0.5 --compare folder|stock\n"
             "Write stock instead of a folder for the stock car (needs --car).\n"
             "Exit code: 0 no errors, 1 errors found, 2 wrong command or folder.\n");
}

int wmain(int argc, wchar_t** argv) {
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); g_set.load(); Vec<Str> pos; std::map<Str, Str> o; static const std::set<Str> flags{"night", "wire", "points", "help"}, known{"json", "car", "stock", "lang", "out", "variant", "view", "cam", "fov", "size", "lights", "open", "level", "mode", "phase", "photo", "alpha", "compare", "parts"};
    for (int i = 1; i < argc; i++) { Str a = utf8(argv[i]); if (a == "-h" || a == "/?") a = "--help"; if (!starts(a, "--")) { pos.push_back(a); continue; } a = a.substr(2); if (flags.count(a)) { o[a] = "1"; continue; } if (!known.count(a)) return fail(Str(L("неизвестный параметр --", "unknown option --")) + a); if (i + 1 >= argc) return fail(Str(L("нет значения у --", "no value for --")) + a); o[a] = utf8(argv[++i]); }
    if (o.count("lang")) g_ru = o["lang"] == "ru"; if (o.count("stock")) g_set.stock = fullPath(wide(o["stock"])); if (pos.empty() || o.count("help")) { out(help()); return pos.empty() && !o.count("help") ? 2 : 0; }
    Str cmd = pos[0]; size_t need = cmd == "diff" ? 3 : 2; if (cmd != "check" && cmd != "diff" && cmd != "shot" && cmd != "info") return fail(Str(L("нет такой команды: ", "no such command: ")) + cmd); if (pos.size() != need) return fail(cmd == "diff" ? L("нужны две папки", "two folders are needed") : L("нужна одна папка", "one folder is needed"));
    auto json = [&](const Json& j) { if (!o.count("json")) return true; Str s = j.dump(1); return writeFile(wide(o["json"]), s.data(), s.size()); };
    try {
        std::shared_ptr<Profile> pr; auto load = [&](const Str& p) { if (p == "stock") { Str car = pr ? pr->car : o["car"]; if (car.empty()) throw Bad(L("для родной машины нужен --car", "the stock car needs --car")); if (!pr) { pr = std::make_shared<Profile>(); pr->read(car); } auto b = Build::openStock(car, pr); if (!b) throw Bad(Str(L("родных файлов нет в папке ", "no stock files in ")) + utf8(g_set.stock)); return b; } auto b = Build::open(wide(p), pr ? pr->car : o["car"], pr); pr = b->prof; return b; };
        if (cmd == "shot") { ShotArgs a; Str e = parseShot(o, a); if (!e.empty()) return fail(e); auto b = load(pos[1]); std::shared_ptr<Build> c; if (o.count("compare")) c = load(o["compare"]); e = takeShot(a, b, c); if (!e.empty()) return fail(e); out(utf8(fullPath(a.out)) + "\n"); return 0; }
        auto a = load(pos[1]); std::shared_ptr<Build> b; if (cmd == "diff") b = load(pos[2]);
        if (cmd == "info") {
            Str t = a->car + ": " + pr->title + "\n"; for (int l = 0; l < 3; l++) if (auto* m = a->body(l)) { u64 v = 0, n = 0; for (auto& g : m->lod(0)) { v += g.count; n += g.tris; } t += fmt(L("  %s модель: костей %d, материалов %d, вершин %llu, треугольников %llu\n", "  %s model: %d bones, %d materials, %llu vertices, %llu triangles\n"), levelName(l), (int)m->bones.size(), (int)m->mats.size(), v, n); }
            t += fmt(L("  деталей %d, групп света %d%s\n", "  %d parts, %d light groups%s\n"), (int)a->parts().size(), (int)a->lights.size(), Build::openStock(a->car, pr) ? "" : L(", родных файлов нет", ", no stock files")); for (auto& c : Build::cars(a->folder)) if (c != a->car) t += "  + " + c + "\n"; out(t); return 0;
        }
        auto s = a->stock ? a : b && b->stock ? b : Build::openStock(a->car, pr); a->decode(); if (b && b != a) b->decode(); if (s && s != a && s != b) s->decode();
        if (cmd == "diff") { auto r = compareBuilds(*a, *b, s.get()); out(r.text); if (!json(r.json)) return fail(L("файл JSON не записан", "the JSON file was not written")); return 0; }
        auto r = runChecks(*a, s.get()); out(r.text()); if (!json(r.json())) return fail(L("файл JSON не записан", "the JSON file was not written")); return r.errors ? 1 : 0;
    } catch (std::exception& e) { return fail(e.what()); }
}
