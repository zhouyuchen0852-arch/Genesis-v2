#include "math.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace genesis {
using namespace std;
static_assert(numeric_limits<double>::is_iec559 && numeric_limits<double>::digits == 53);

static string dimension(const Dim &dim) {
    const char *labels[] = {"kg", "m", "s", "A", "K"};
    string s;
    for (size_t i = 0; i < dim.size(); i++)
        if (dim[i]) {
            if (!s.empty())
                s += "·";
            s += labels[i];
            if (dim[i] != 1)
                s += "^" + to_string(dim[i]);
        }
    return s.empty() ? "1" : s;
}

void requireDim(const Dim &actual, const Dim &expected) {
    if (actual != expected)
        throw runtime_error("量纲不符，得到 " + dimension(actual) + "，需要 " + dimension(expected));
}

static bool digit(char c) {
    return c >= '0' && c <= '9';
}
static bool letter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

// Scientific notation is a single token even when scanning a broken law for graph edges.
vector<string> tokenize(const string &s) {
    vector<string> result;
    for (size_t i = 0; i < s.size();) {
        size_t start = i;
        if (isspace(static_cast<unsigned char>(s[i]))) {
            ++i;
            continue;
        }
        if (digit(s[i]) || (s[i] == '.' && digit(s[i + 1]))) {
            while (digit(s[i]))
                ++i;
            if (s[i] == '.') {
                ++i;
                while (digit(s[i]))
                    ++i;
            }
            if (s[i] == 'e' || s[i] == 'E') {
                size_t j = i + 1;
                if (s[j] == '-' || s[j] == '+')
                    ++j;
                if (digit(s[j])) {
                    i = j;
                    while (digit(s[i]))
                        ++i;
                }
            }
        } else if (letter(s[i])) {
            while (letter(s[i]) || digit(s[i]))
                ++i;
        } else {
            ++i;
            while (i < s.size() && (s[i] & 0xc0) == 0x80)
                ++i;
        }
        result.push_back(s.substr(start, i - start));
    }
    return result;
}

double decimal(const string &s) {
    double x = 0;
    auto end = s.data() + s.size();
    auto start = s.data() + (!s.empty() && s[0] == '+');
    auto r = from_chars(start, end, x);
    if (r.ec != errc{} || r.ptr != end || !isfinite(x) || s.find("+-") == 0)
        throw runtime_error("需要有限十进制数，可使用科学计数法");
    return x;
}

static Quantity checked(double value, Dim dim = {}) {
    if (!isfinite(value))
        throw runtime_error("出现无穷或非数值，请检查数值范围和函数定义域");
    return {value, dim};
}

// Keep integer exponents exact even for nested powers. Bound before any integer cast.
static long long exponent(double n) {
    if (abs(n) > 9007199254740991.0 || trunc(n) != n)
        throw runtime_error("结果量纲指数必须为安全范围内的整数");
    return static_cast<long long>(n);
}

static Quantity power(Quantity a, double p) {
    if (!isfinite(p) || abs(p) > 32)
        throw runtime_error("指数超出支持范围");
    if (a.n == 0 && p <= 0)
        throw runtime_error("零的指数须为正数");
    for (auto &d : a.dim)
        d = exponent(d * p);
    auto n = pow(a.n, p);
    if (n == 0 && a.n != 0)
        throw runtime_error("幂运算下溢");
    return checked(n, a.dim);
}

class Parser {
    vector<string> tokens;
    const Lookup &lookup;
    size_t at = 0;
    bool take(const char *s) {
        if (at == tokens.size() || tokens[at] != s)
            return false;
        ++at;
        return true;
    }
    string next() {
        if (at == tokens.size())
            throw runtime_error("表达式不完整");
        return tokens[at++];
    }
    Quantity atom() {
        if (take("(")) {
            auto a = expression();
            if (!take(")"))
                throw runtime_error("缺少右括号");
            return a;
        }
        auto t = next();
        if (digit(t[0]) || t[0] == '.')
            return checked(decimal(t));
        if (t == "pi")
            return {pi};
        if (!take("("))
            return lookup(t);
        if (t != "sqrt" && t != "ln" && t != "exp")
            throw runtime_error("不支持函数 " + t);
        auto a = expression();
        if (!take(")"))
            throw runtime_error("函数缺少右括号");
        if (t == "sqrt") {
            if (a.n < 0)
                throw runtime_error("不能对负数开平方");
            return power(a, 0.5);
        }
        requireDim(a.dim, {});
        if (t == "ln" && a.n <= 0)
            throw runtime_error("对数的参数须为正数");
        return checked(t == "ln" ? log(a.n) : exp(a.n));
    }
    Quantity unary() {
        bool negative = false;
        while (take("+") || take("-"))
            if (tokens[at - 1] == "-")
                negative = !negative;
        auto a = atom();
        if (take("^")) {
            bool minus = take("-");
            if (!minus)
                take("+");
            a = power(a, (minus ? -1 : 1) * decimal(next()));
        }
        if (negative)
            a.n = -a.n;
        return a;
    }
    Quantity product() {
        auto a = unary();
        while (take("*") || take("/")) {
            bool div = tokens[at - 1] == "/";
            auto b = unary();
            if (div && b.n == 0)
                throw runtime_error("除数不能为零");
            double n = div ? a.n / b.n : a.n * b.n;
            if (n == 0 && a.n != 0 && b.n != 0)
                throw runtime_error("数值下溢，请缩小输入量级差");
            for (size_t i = 0; i < a.dim.size(); ++i)
                a.dim[i] = exponent(a.dim[i] + (div ? -1 : 1) * b.dim[i]);
            a = checked(n, a.dim);
        }
        return a;
    }
    Quantity expression() {
        auto a = product();
        while (take("+") || take("-")) {
            bool sub = tokens[at - 1] == "-";
            auto b = product();
            requireDim(b.dim, a.dim);
            a = checked(sub ? a.n - b.n : a.n + b.n, a.dim);
        }
        return a;
    }

  public:
    Parser(const string &s, const Lookup &lookup) : tokens(tokenize(s)), lookup(lookup) {}
    Quantity parse() {
        auto a = expression();
        if (at != tokens.size())
            throw runtime_error("多余的符号 " + tokens[at] + "，乘法请写 *");
        return a;
    }
};
Quantity evaluate(const string &s, const Lookup &lookup) {
    if (s.empty() || s.size() > 256)
        throw runtime_error("公式长度应为 1 至 256 个字符");
    return Parser(s, lookup).parse();
}
} // namespace genesis
