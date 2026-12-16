#include "atlas.hpp"
#include <iostream>
#include <windows.h>
using namespace genesis;
using namespace std;
int wmain(int argc, wchar_t **argv) {
    SetConsoleOutputCP(CP_UTF8);
    bool json = false, strict = false;
    fs::path file, vault;
    try {
        for (int i = 1; i < argc; ++i) {
            wstring arg = argv[i];
            if (arg == L"--json")
                json = true;
            else if (arg == L"--strict")
                strict = true;
            else if (arg == L"--vault" && i + 1 < argc)
                vault = argv[++i];
            else if (file.empty() && arg.rfind(L"--", 0) != 0)
                file = arg;
            else
                throw runtime_error("genesis-check [world.json] [--json] [--strict] [--vault 新目录]");
        }
        Project project(argv[0]);
        auto &c = project.catalog;
        auto data = read(file.empty() ? project.root / "world.json" : file);
        bool archive = data.is_object() && data.value("format", "") == "genesis-atlas-1";
        auto w = archive ? data.at("world") : data;
        auto r = run(c, w, project.reference);
        for (auto &msg : checkTree(c, project.tree))
            r.error("structure", msg);
        if ((archive || !vault.empty()) && checkShape(c, w).empty() &&
            checkTree(c, project.tree).empty()) {
            auto extras = archive ? data.at("graph") : blankGraph();
            auto graph = createGraph(c, project.tree, w, extras);
            if (!vault.empty())
                exportVault(vault, graph, c, w, extras, r);
        }
        if (json)
            cout << Json(r).dump(2) << '\n';
        else {
            for (auto &i : r.issues)
                cerr << (i.level == "error" ? "错误 " : "提醒 ") << i.key << "  " << i.message << '\n';
            if (r.ok)
                for (auto &[id, g] : c.groups.items()) {
                    cout << "\n" << g.at("title").get<string>() << "\n";
                    for (auto &[key, v] : g.at("outputs").items()) {
                        auto &f = c.fields.at(key);
                        cout << "  " << key << "  " << f.name << "  " << format(r.values.at(key), 12)
                             << " " << (f.unit == "1" ? "" : f.unit) << "\n";
                    }
                }
            cout << (r.ok ? "\n检查通过" : "\n未通过检查") << "\n";
        }
        return !r.ok || (strict && !r.issues.empty());
    } catch (const exception &e) {
        Report r;
        r.error("config", e.what());
        if (json)
            cout << Json(r).dump(2, ' ', false, Json::error_handler_t::replace) << "\n";
        else
            cerr << e.what() << "\n";
        return 2;
    }
}
