#include "atlas.hpp"
#include <cmath>
#include <iostream>
using namespace std;
using namespace genesis;
static int checks = 0;
static void verify(bool ok, const string &what) {
    ++checks;
    if (!ok)
        throw runtime_error(what);
}
static void near(double actual, double expected, double tolerance = 1e-12) {
    verify(isfinite(actual) && abs(actual - expected) <= abs(expected) * tolerance,
           format(actual, 17) + " != " + format(expected, 17));
}
int main(int, char **argv) try {
    Project project(argv[0]);
    auto &c = project.catalog;
    auto ref = project.reference, tree = project.tree, p = ref.at("parameters");
    auto sample = [&](Json params = Json::object(), Json laws = Json::object()) {
        auto w = ref;
        w["parameters"].update(params);
        w["laws"].update(laws);
        return run(c, w, ref);
    };
    auto values = [&](Json params) {
        auto r = sample(params);
        verify(r.ok, "Rejected " + params.dump());
        return r.values;
    };
    auto result = sample();
    auto b = result.values;
    auto oracle = read(project.root / "native/tests/oracle.json").get<Report>();
    verify(result.ok && result.issues.empty() && b.size() == 39 && c.inputs.size() == 38, "reference");
    verify(result.deps == oracle.deps, "original engine dependencies");
    for (auto &[k, n] : oracle.values)
        near(b.at(k), n);
    verify(checkShape(c, read(project.root / "world.json")).empty(), "world shape");
    verify(checkTree(c, tree).empty(), "tree");
    auto broken = tree;
    broken["molecules"]["parent"] = "gone";
    broken["web"]["parent"] = "galaxy";
    broken["satellite"]["model"] = "atom";
    auto problems = checkTree(c, broken);
    for (string kind : {"父节点", "循环", "重复"})
        verify(any_of(problems.begin(), problems.end(),
                      [&](auto &s) { return s.find(kind) != string::npos; }),
               kind);
    auto bad = ref;
    bad["extra"] = true;
    verify(!run(c, nullptr, ref).ok && !run(c, bad, ref).ok && !sample({{"R", "1"}}).ok,
           "invalid shape");
    near(b.at("g"), 9.82, .001);
    near(b.at("period") / 86400, 365.25, .0001);
    near(b.at("vesc"), 11186, .001);
    near(b.at("rho"), 5513, .001);
    for (double factor : {0.25, 0.5, 2.0, 4.0, 100.0}) {
        auto x = values({{"R", factor * p.at("R").get<double>()}});
        near(x.at("g"), b.at("g") / pow(factor, 2));
        near(x.at("rho"), b.at("rho") / pow(factor, 3));
        near(x.at("vesc"), b.at("vesc") / sqrt(factor));
        near(x.at("period"), b.at("period"));
    }
    near(b.at("gamma"), 1.25);
    near(b.at("tau"), 8);
    near(values({{"dt", 1}}).at("interval"), 0);
    verify(values({{"dt", 0}}).at("interval") < 0, "space-like");
    near(b.at("H"), p.at("H0"));
    near(b.at("critical"), 8.53e-27, .001);
    auto early = values({{"scale", .5}});
    near(early.at("matter"), 8 * b.at("matter"));
    near(early.at("redshift"), 1);
    double e = p.at("e");
    near(b.at("bohr"), 5.29177e-11, .00001);
    near(b.at("bindingH") / e, 13.6057, .00001);
    near(b.at("alpha"), 1 / 137.036, .00001);
    near(b.at("charge"), 0);
    near(values({{"Ne", 1}}).at("charge"), e);
    near(values({{"Ne", 3}}).at("charge"), -e);
    near(b.at("binding") / e / 1e6, 28.296, .0001);
    near(b.at("Qbeta") / e / 1e6, .78233, .0001);
    near(values({{"t", b.at("half")}}).at("survival"), .5);
    near(values({{"t", 0}}).at("remaining"), p.at("n0"));
    near(values({{"n0", 0}}).at("remaining"), 0);
    values({{"xH", 4}, {"yO", 2}, {"zW", 4}});
    near(values({{"T2", p.at("T1")}}).at("entropy"), 0);
    auto heat = values({{"C2", 2000}});
    verify(heat.at("entropy") > 0 && abs(heat.at("q1") + heat.at("q2")) < 1e-8, "heat");
    near(heat.at("Tf"), 920. / 3);
    auto equivalent = sample(Json::object(), {{"g", "M*G/(R*R)"}});
    verify(equivalent.ok && equivalent.issues.at(0).level == "warning", "equivalent");
    near(equivalent.values.at("g"), b.at("g"));
    near(evaluate("-2^2+1e-2*3+sqrt(4)", {}).n, -1.97);
    near(evaluate("2^-2+2^+3", {}).n, 8.25);
    auto reject = [&](Report r, string pattern) {
        for (auto &i : r.issues)
            if (i.level == "error" && i.message.find(pattern) != string::npos) {
                verify(!r.ok, pattern);
                return;
            }
        throw runtime_error("Expected " + pattern + " in " + Json(r.issues).dump());
    };
    for (auto &[k, v, msg] : vector<tuple<string, Json, string>>{{"R", 0, "大于零"},
                                                                 {"R", .001, "史瓦西"},
                                                                 {"v", p.at("c"), "小于 c"},
                                                                 {"T1", -2, "大于零"},
                                                                 {"Ol", .6, "平直模型"},
                                                                 {"Z", 2.2, "整数"},
                                                                 {"yO", 2, "氧原子数"},
                                                                 {"xH", 1, "氢原子数"},
                                                                 {"mHe", 1e-25, "应为正数"},
                                                                 {"R", 1e200, "轨道半长轴"},
                                                                 {"a", 1e200, "无穷"},
                                                                 {"Z", 1e13, "范围"}})
        reject(sample({{k, v}}), msg);
    for (auto &[k, law, msg] : vector<tuple<string, string, string>>{
             {"g", "G*M/R", "量纲"},
             {"g", "2*G*M/R^2", "物理关系"},
             {"g", "R+M", "量纲"},
             {"entropy", "C1*ln(T1)", "量纲"},
             {"g", "grav*M/R^2", "未知变量"},
             {"g", "G*M/(R-R)^2", "除数"},
             {"g", "globalThis.alert(1)", "未知变量"},
             {"q2", "2*C2*(Tf-T2)", "不守恒"},
             {"entropy", "-C1", "总熵"},
             {"survival", "1.5", "概率"},
             {"g", "sqrt(R)", "整数"},
             {"g", "ln(0)", "正数"},
             {"g", "sqrt(-1)", "负数"},
             {"g", "2^33", "指数"},
             {"g", "1e-300*1e-300", "下溢"},
             {"g", "1e-300^2", "下溢"},
             {"g", "0^0", "零"},
             {"g", "R M", "乘法"},
             {"g", string(257, '1'), "长度"},
             {"g", "exp(999)", "无穷"},
             {"g", "(((((((((((R/R+1)^32)^32)^32)^32)^32)^32)^32)^32)^32)^32)^32", "无穷"}})
        reject(sample(Json::object(), {{k, law}}), msg);
    reject(sample(Json::object(), {{"g", "vesc"}, {"vesc", "g"}}), "循环引用");
    auto extras = blankGraph();
    auto graph = createGraph(c, tree, ref, extras);
    verify(graph.nodes.size() == 105 && graph.edges.size() == 209 &&
               graph.distances("s:universe").size() == 105,
           "atlas");
    for (auto &[k, refs] : result.deps) {
        vector<string> actual;
        for (auto &edge : graph.edges)
            if (edge.to == "v:" + k && edge.kind == "dep")
                actual.push_back(edge.from.substr(2));
        verify(actual == refs, "graph " + k);
    }
    verify(graph.distances("v:R", "out").size() == 4 &&
               graph.distances("v:G", "out").count("v:matter") &&
               graph.distances("v:tau", "in").count("v:c") &&
               !graph.distances("v:tau", "in", 1).count("v:c"),
           "directions");
    bad = ref;
    bad["parameters"]["R"] = -1;
    bad["laws"]["g"] = "vesc*1e-3+R+R";
    bad["laws"]["vesc"] = "g";
    verify(createGraph(c, tree, bad, extras).distances("v:g", "in").size() == 3, "cycle");
    extras["notes"]["n:test"] = {{"title", "实验"}, {"text", "测试"}};
    extras["links"].push_back({"v:R", "n:test"});
    auto customGraph = createGraph(c, tree, ref, extras);
    verify(customGraph.distances("n:test", "both", 1).count("v:R") &&
               !customGraph.distances("v:R", "out").count("n:test"),
           "manual");
    auto invalid = [&](Json data) {
        bool caught = false;
        try {
            createGraph(c, tree, ref, data);
        } catch (const exception &) {
            caught = true;
        }
        verify(caught, "invalid graph data");
    };
    auto temp = extras;
    temp["links"].push_back({"n:test", "v:R"});
    invalid(temp);
    temp = extras;
    temp["links"].push_back({"v:R", "v:missing"});
    invalid(temp);
    temp = extras;
    temp["pins"]["v:g"] = {1e6, 1};
    invalid(temp);
    temp = extras;
    temp["notes"]["n:test"]["title"] = "";
    invalid(temp);
    cout << "PASS: " << checks << " checks, " << b.size() << " reference outputs, " << graph.edges.size()
         << " edges\n";
    return 0;
} catch (const exception &e) {
    cerr << e.what() << "\n";
    return 1;
}
