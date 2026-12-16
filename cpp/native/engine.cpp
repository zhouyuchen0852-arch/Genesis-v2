#include "engine.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>

namespace genesis {
using namespace std;
Json read(const fs::path &file) {
    if (fs::file_size(file) > 12000000)
        throw runtime_error("文件须小于 12 MB");
    ifstream f(file, ios::binary);
    if (!f)
        throw runtime_error("无法读取 " + file.u8string());
    return Json::parse(f);
}
void write(const fs::path &file, const string &text) {
    ofstream f(file, ios::binary);
    f << text << '\n';
    f.close();
    if (!f)
        throw runtime_error("无法写入 " + file.u8string());
}
string format(double n, int precision) {
    ostringstream out;
    out << setprecision(precision) << n;
    return out.str();
}
Catalog::Catalog(const Json &data) : groups(data.at("groups")) {
    for (auto &[id, g] : groups.items()) {
        for (bool input : {true, false}) {
            for (auto &[k, pair] : g.at(input ? "inputs" : "outputs").items()) {
                string unit = pair.at(1);
                Field f{k, pair.at(0), unit, id, input, data.at("units").at(unit).get<Dim>()};
                if (!fields.emplace(k, f).second)
                    throw runtime_error("重复字段 " + k);
                (input ? inputs : outputs).push_back(k);
            }
        }
    }
}
vector<string> checkShape(const Catalog &c, const Json &w) {
    vector<string> errors;
    if (!w.is_object())
        return {"根节点须为 JSON 对象"};
    if (!w.contains("version") || w.at("version") != 1)
        errors.push_back("version 必须为 1");
    for (auto &[k, v] : w.items())
        if (k != "version" && k != "parameters" && k != "laws")
            errors.push_back("未知字段 " + k);
    for (bool input : {true, false}) {
        string s = input ? "parameters" : "laws";
        if (!w.contains(s) || !w.at(s).is_object()) {
            errors.push_back(s + " 必须为对象");
            continue;
        }
        const auto &obj = w.at(s);
        for (auto &k : input ? c.inputs : c.outputs) {
            if (!obj.contains(k))
                errors.push_back("缺少 " + s + "." + k);
            else if (input ? (!obj.at(k).is_number() || !isfinite(obj.at(k).get<double>()))
                           : !obj.at(k).is_string())
                errors.push_back(s + "." + k + (input ? " 需要有限数值" : " 需要字符串"));
        }
        for (auto &[k, v] : obj.items())
            if (!c.fields.count(k) || c.fields.at(k).input != input)
                errors.push_back("未知字段 " + s + "." + k);
    }
    return errors;
}

using Numbers = map<string, double>;
static void validateInputs(Report &r, const Numbers &p, const Json &ref) {
    static const set<string> fractions = {"Ob", "Od", "Ol"},
                             integers = {"Z", "Nn", "Ne", "n0", "particles", "xH", "yO", "zW"},
                             nonnegative = {"Ob", "Od", "Ol", "Nn", "Ne", "n0", "v", "dt", "dx", "t"},
                             constants = {"G",  "c",  "h",  "e",   "kB",   "ke",
                                          "me", "mp", "mn", "mHe", "life", "H0"};
    for (auto &[k, n] : p) {
        if (nonnegative.count(k) ? n < 0 : n <= 0)
            r.error(k, nonnegative.count(k) ? "不能为负数" : "必须大于零");
        if (fractions.count(k) && n > 1)
            r.error(k, "占比应在 0 与 1 之间");
        if (integers.count(k)) {
            if (trunc(n) != n)
                r.error(k, "粒子数必须为整数");
            if (k != "n0" && k != "particles" && n > 1e12)
                r.error(k, "计数超出本模型的整数运算范围");
        }
        if (constants.count(k) && n != ref.at(k).get<double>())
            r.warn(k, "已偏离参考常数，请复核相关实验参数");
    }
    double c = p.at("c"), a = p.at("a"), R = p.at("R"), G = p.at("G"), M = p.at("M");
    if (p.at("v") >= c)
        r.error("v", "有质量时钟的速率必须小于 c");
    double sum = p.at("Ob") + p.at("Od") + p.at("Ol");
    if (abs(sum - 1) > 1e-8)
        r.error("Ol", "平直模型要求 Ob + Od + Ol = 1，当前为 " + format(sum, 15));
    if (a <= R)
        r.error("a", "轨道半长轴须大于源星半径");
    if (p.at("scale") < 0.01)
        r.warn("scale", "早期宇宙的辐射贡献可能不可忽略");
    if (c == 0) {
        r.error("R", "光速为零，无法定义史瓦西半径");
        return;
    }
    double rs = 2 * G * M / (c * c);
    if (R <= rs)
        r.error("R", "半径已进入史瓦西半径，球形行星模型失效");
    else if (R != 0 && rs / R > 0.001)
        r.warn("R", "表面引力较强，请检查牛顿近似");
    if (a == 0 || 2 * G * (M + p.at("Ms")) / (c * c) / a > 0.001)
        r.warn("a", "轨道可能需要相对论修正");
}

// Validate physical identities separately from the editable expression graph.
// Missing results are already diagnosed by the resolver. Never substitute zero for them.
static void validateOutputs(Report &r, const Numbers &p) {
    auto x = [&](string k) {
        return r.values.count(k) ? r.values.at(k) : numeric_limits<double>::quiet_NaN();
    };
    auto close = [&](string k, double expected, double scale = 0) {
        if (!r.values.count(k) || !isfinite(expected))
            return;
        if (!scale)
            scale = max(abs(expected), abs(x(k)));
        if (abs(x(k) - expected) > 1e-9 * scale)
            r.error(k, "未满足参考物理关系，预期约 " + format(expected, 6));
    };
    for (string k : {"g",       "vesc",       "rho",   "period", "rs",       "force",    "rest",
                     "H",       "critical",   "Fc",    "alpha",  "bohr",     "bindingH", "defect",
                     "binding", "perNucleon", "Qbeta", "Tf",     "pressure", "half"})
        if (x(k) <= 0)
            r.error(k, "在当前模型中应为正数");
    const double R = p.at("R"), c = p.at("c"), G = p.at("G"), M = p.at("M"), v = p.at("v");
    close("g", G * M / (R * R));
    close("vesc", sqrt(2 * x("g") * R));
    close("period", 2 * pi * sqrt(pow(p.at("a"), 3) / (G * (p.at("Ms") + M))));
    close("sum", 1, 10);
    close("Hin", 2 * p.at("xH"));
    close("Hout", 2 * p.at("zW"));
    close("Oin", 2 * p.at("yO"));
    close("Oout", p.at("zW"));
    if (p.at("xH") != p.at("zW"))
        r.error("xH", "氢原子数不守恒，要求 x = z");
    if (2 * p.at("yO") != p.at("zW"))
        r.error("yO", "氧原子数不守恒，要求 2y = z");
    close("charge", (p.at("Z") - p.at("Ne")) * p.at("e"));
    close("tau", p.at("dt") * sqrt(1 - (v / c) * (v / c)));
    close("binding", x("defect") * (c * c));
    close("remaining", p.at("n0") * x("survival"));
    if (x("alpha") > 0.1)
        r.warn("alpha", "电子的相对论效应可能显著，玻尔近似精度下降");
    if (x("gamma") < 1)
        r.error("gamma", "洛伦兹因子不能小于 1");
    if (x("survival") < 0 || x("survival") > 1)
        r.error("survival", "概率超出 [0,1]");
    double t1 = p.at("T1"), t2 = p.at("T2"), c1 = p.at("C1"), c2 = p.at("C2");
    if (x("Tf") < min(t1, t2) - 1e-10 * t1 || x("Tf") > max(t1, t2) + 1e-10 * t2)
        r.error("Tf", "平衡温度应介于两个初温之间");
    if (abs(x("q1") + x("q2")) > 1e-10 * (c1 * t1 + c2 * t2))
        r.error("q1", "热量不守恒，检查 q1、q2 和 Tf");
    if (x("entropy") < -1e-12 * (c1 + c2))
        r.error("entropy", "孤立系统总熵不应减少");
}

Report run(const Catalog &c, const Json &w, const Json &ref) {
    Report r;
    for (const auto &msg : checkShape(c, w))
        r.error("config", msg);
    if (!r.ok)
        return r;
    auto p = w.at("parameters").get<Numbers>();
    const auto &laws = w.at("laws");
    validateInputs(r, p, ref.at("parameters"));
    if (!r.ok)
        return r;
    vector<string> path;
    set<string> failed;
    Lookup resolve = [&](const string &k) -> Quantity {
        if (!c.fields.count(k))
            throw runtime_error("未知变量 " + k + "，请核对大小写");
        auto &field = c.fields.at(k);
        if (field.input)
            return {p.at(k), field.dimension};
        if (r.values.count(k))
            return {r.values.at(k), field.dimension};
        if (find(path.begin(), path.end(), k) != path.end()) {
            string cycle;
            for (auto &x : path)
                cycle += x + " → ";
            throw runtime_error("循环引用 " + cycle + k);
        }
        auto upstream = "上游公式 " + k + " 有误";
        if (failed.count(k))
            throw runtime_error(upstream);
        path.push_back(k);
        auto &deps = r.deps[k];
        try {
            auto q = evaluate(laws.at(k).get_ref<const string &>(), [&](const string &name) {
                if (find(deps.begin(), deps.end(), name) == deps.end())
                    deps.push_back(name);
                return resolve(name);
            });
            requireDim(q.dim, field.dimension);
            r.values[k] = q.n;
            path.pop_back();
            return q;
        } catch (const runtime_error &e) {
            path.pop_back();
            failed.insert(k);
            r.error(k, e.what());
            throw runtime_error(upstream);
        }
    };
    for (auto &k : c.outputs) {
        if (laws.at(k) != ref.at("laws").at(k))
            r.warn(k, "公式与参考版本不同，量纲正确也无法保证定律正确");
        try {
            resolve(k);
        } catch (const runtime_error &) { /* recorded at the failing law */
        }
    }
    validateOutputs(r, p);
    return r;
}
} // namespace genesis
