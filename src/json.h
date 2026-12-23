// A small JSON reader and writer for what Pulse Ride exchanges with Pulse Hub. No Windows calls, so selftest.cpp
// can check it. Text is UTF-8 throughout.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

struct JVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<JVal> a;
    std::vector<std::pair<std::string, JVal>> o;

    // A member of an object, or a null value if there is none.
    const JVal& operator[](const char* key) const {
        static const JVal none;
        if (type == Obj)
            for (auto& m : o)
                if (m.first == key) return m.second;
        return none;
    }
    // An element of an array, or a null value past its end.
    const JVal& at(size_t i) const {
        static const JVal none;
        return type == Arr && i < a.size() ? a[i] : none;
    }
    bool isNum() const { return type == Num; }
    bool isStr() const { return type == Str; }
    // A number given as a number or as digits in a string; `def` otherwise.
    double number(double def = 0) const {
        if (type == Num) return n;
        if (type == Str && !s.empty()) {
            char* end;
            double v = strtod(s.c_str(), &end);
            if (*end == 0) return v;
        }
        return def;
    }
    // Text, or a whole number written as text (hub ids come as strings, but older replies may send numbers).
    std::string text() const {
        if (type == Str) return s;
        if (type == Num && n == std::floor(n) && std::fabs(n) < 1e15) {
            char buf[32];
            snprintf(buf, sizeof buf, "%.0f", n);
            return buf;
        }
        return "";
    }
};

class JParser {
public:
    explicit JParser(const std::string& t) : s(t) {}
    // False if the text isn't one complete JSON value.
    bool parse(JVal& out) {
        out = JVal();
        p = 0;
        if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) p = 3;
        if (!value(out, 0)) return false;
        ws();
        return p == s.size();
    }

private:
    const std::string& s;
    size_t p = 0;
    void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) p++; }
    bool lit(const char* w) {
        size_t n = strlen_(w);
        if (s.compare(p, n, w) != 0) return false;
        p += n;
        return true;
    }
    static size_t strlen_(const char* w) { size_t n = 0; while (w[n]) n++; return n; }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    }
    bool hex4(unsigned& c) {
        if (p + 4 > s.size()) return false;
        c = 0;
        for (int i = 0; i < 4; i++) {
            char h = s[p++];
            c <<= 4;
            if (h >= '0' && h <= '9') c |= h - '0';
            else if (h >= 'a' && h <= 'f') c |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F') c |= h - 'A' + 10;
            else return false;
        }
        return true;
    }
    bool str(std::string& o) {
        if (p >= s.size() || s[p] != '"') return false;
        p++;
        while (p < s.size()) {
            char c = s[p++];
            if (c == '"') return true;
            if ((unsigned char)c < 0x20) return false;
            if (c != '\\') { o += c; continue; }
            if (p >= s.size()) return false;
            switch (char e = s[p++]) {
            case '"': case '\\': case '/': o += e; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 'u': {
                unsigned c1;
                if (!hex4(c1)) return false;
                if (c1 >= 0xD800 && c1 < 0xDC00 && s.compare(p, 2, "\\u") == 0) {  // a surrogate pair
                    p += 2;
                    unsigned c2;
                    if (!hex4(c2) || c2 < 0xDC00 || c2 > 0xDFFF) return false;
                    c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                }
                utf8(o, c1);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool value(JVal& v, int depth) {
        if (depth > 32) return false;
        ws();
        if (p >= s.size()) return false;
        char c = s[p];
        if (c == '{') {
            v.type = JVal::Obj;
            p++;
            ws();
            if (p < s.size() && s[p] == '}') { p++; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!str(k)) return false;
                ws();
                if (p >= s.size() || s[p++] != ':') return false;
                v.o.emplace_back(std::move(k), JVal());
                if (!value(v.o.back().second, depth + 1)) return false;
                ws();
                if (p < s.size() && s[p] == ',') { p++; continue; }
                if (p < s.size() && s[p] == '}') { p++; return true; }
                return false;
            }
        }
        if (c == '[') {
            v.type = JVal::Arr;
            p++;
            ws();
            if (p < s.size() && s[p] == ']') { p++; return true; }
            for (;;) {
                v.a.emplace_back();
                if (!value(v.a.back(), depth + 1)) return false;
                ws();
                if (p < s.size() && s[p] == ',') { p++; continue; }
                if (p < s.size() && s[p] == ']') { p++; return true; }
                return false;
            }
        }
        if (c == '"') { v.type = JVal::Str; return str(v.s); }
        if (lit("true")) { v.type = JVal::Bool; v.b = true; return true; }
        if (lit("false")) { v.type = JVal::Bool; return true; }
        if (lit("null")) return true;
        if (c == '-' || (c >= '0' && c <= '9')) {
            size_t q = p;
            if (s[q] == '-') q++;
            while (q < s.size() && ((s[q] >= '0' && s[q] <= '9') || s[q] == '.' || s[q] == 'e' || s[q] == 'E' || s[q] == '+' || s[q] == '-')) q++;
            std::string t = s.substr(p, q - p);
            char* end;
            v.n = strtod(t.c_str(), &end);
            if (*end || !std::isfinite(v.n)) return false;
            v.type = JVal::Num;
            p = q;
            return true;
        }
        return false;
    }
};

inline bool parseJson(const std::string& text, JVal& out) { return JParser(text).parse(out); }

// ---- writing
inline std::string jsonQuote(const std::string& v) {
    std::string o = "\"";
    for (unsigned char c : v) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}
// A number with at most `decimals` places and no trailing zeros, e.g. 12, 12.5, 0.25. Never "nan" or "inf".
inline std::string jsonNum(double v, int decimals = 0) {
    if (!std::isfinite(v)) v = 0;
    char b[64];
    snprintf(b, sizeof b, "%.*f", decimals, v);
    std::string s = b;
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    if (s == "-0") s = "0";
    return s;
}
