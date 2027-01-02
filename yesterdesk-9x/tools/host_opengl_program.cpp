// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_opengl_program.h"
#include "../src/d3d_shader_msl.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <regex>
namespace HostOpenGL::Program
{
namespace
{
void Replace(std::string &s, const std::string &from, const std::string &to)
{
    size_t at = 0;
    while ((at = s.find(from, at)) != std::string::npos)
    {
        s.replace(at, from.size(), to);
        at += to.size();
    }
}
std::vector<std::string> Arguments(const std::string &text)
{
    std::vector<std::string> args;
    size_t start = 0;
    int depth = 0;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '(' || text[i] == '[')
            ++depth;
        else if (text[i] == ')' || text[i] == ']')
            --depth;
        else if (text[i] == ',' && !depth)
        {
            args.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    args.push_back(text.substr(start));
    return args;
}
std::string Comparison(const std::string &s, unsigned size)
{
    int depth = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '(' || s[i] == '[')
            ++depth;
        else if (s[i] == ')' || s[i] == ']')
            --depth;
        else if (!depth && (s[i] == '<' || s[i] == '>'))
        {
            const bool equal = i + 1 < s.size() && s[i + 1] == '=';
            const char *op = s[i] == '<' ? (equal ? "lessThanEqual" : "lessThan")
                                         : (equal ? "greaterThanEqual" : "greaterThan");
            const std::string type = "vec" + std::to_string(size);
            return std::string(op) + "(" + type + "(" + s.substr(0, i) + ")," + type + "(" +
                   s.substr(i + 1 + equal) + "))";
        }
    }
    return s;
}
// Adapt only expressions emitted by the checked D3D token parser. Balanced
// argument parsing preserves nested swizzles, constructors and comparisons.
std::string Calls(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size();)
    {
        const char *call = s.compare(i, 7, "select(") == 0 ? "select"
                           : s.compare(i, 4, "any(") == 0  ? "any"
                                                           : nullptr;
        if (!call)
        {
            out += s[i++];
            continue;
        }
        const size_t start = i + strlen(call) + 1;
        size_t end = start;
        unsigned depth = 1;
        for (; end < s.size() && depth; ++end)
        {
            if (s[end] == '(')
                ++depth;
            else if (s[end] == ')')
                --depth;
        }
        if (depth)
        {
            out += s.substr(i);
            break;
        }
        auto args = Arguments(s.substr(start, end - start - 1));
        for (auto &a : args)
            a = Calls(a);
        if (!strcmp(call, "select") && args.size() == 3)
            out += "mix(" + args[0] + "," + args[1] + ",vec4(" + Comparison(args[2], 4) + "))";
        else if (!strcmp(call, "any") && args.size() == 1)
            out += "any(" + Comparison(args[0], 3) + ")";
        else
            out += s.substr(i, end - i);
        i = end;
    }
    return out;
}
// `text` with what `change` makes of every match of `pattern`.
template <class F> std::string Each(const std::string &text, const std::regex &pattern, F change)
{
    std::string out;
    auto from = text.cbegin();
    for (std::sregex_iterator i(text.begin(), text.end(), pattern), end; i != end; ++i)
    {
        out.append(from, (*i)[0].first);
        out += change(*i);
        from = (*i)[0].second;
    }
    return out.append(from, text.cend());
}
} // namespace
bool Translate120(const unsigned *tokens, unsigned count, bool pixel, Glsl120 &out, std::string &error)
{
    std::string msl;
    if (!(pixel ? Direct3D::PixelShaderToMsl(tokens, count, "translated", msl, error)
                : Direct3D::VertexShaderToMsl(tokens, count, "translated", msl, error)))
        return false;
    out = {};
    static const std::regex declaration(R"((float4|float|int4|uint) \w+\[\d+\]( = \{.*\})?;)"),
        relative(R"(\bk\[clamp\(int\((\d+)\) \+ ([\w.]+), 0, (\d+)\)\])"), indexed(R"(\b(r|t|d|v|k|oC|oD|oT|coords)\[(\d+)\])"),
        sample(R"(\b(shader_sample2?|texbem|bem)\(u, (\d+)u?, )");
    std::array<unsigned, 5> used = {};   // r, t, d, oC and oT
    const char *const constants = pixel ? "pk[" : "vk[";
    std::array<std::string, 16> integers, booleans;
    std::string body;
    // Between the braces of the function.
    size_t at = msl.find("\n{\n") + 3;
    const size_t end = msl.rfind('}');
    while (at < end)
    {
        const size_t next = msl.find('\n', at);
        std::string line = msl.substr(at, next - at);
        at = next + 1;
        line.erase(0, line.find_first_not_of(' '));
        if (!line.compare(0, 6, "(void)") || !line.compare(0, 9, "for (uint") || !line.compare(0, 9, "constant ") ||
            std::regex_match(line, declaration))
            continue;
        unsigned n = 0;
        int i[4];
        std::array<float, 4> f;
        if (sscanf(line.c_str(), "k[%u] = float4(%f, %f, %f, %f);", &n, &f[0], &f[1], &f[2], &f[3]) == 5) { out.defines.push_back({n, f}); continue; }
        if (sscanf(line.c_str(), "ki[%u] = int4(%d, %d, %d, %d);", &n, i, i + 1, i + 2, i + 3) == 5)
        {
            integers[n & 15] = "ivec4(" + std::to_string(i[0]) + "," + std::to_string(i[1]) + "," + std::to_string(i[2]) + "," + std::to_string(i[3]) + ")";
            continue;
        }
        if (sscanf(line.c_str(), "kb[%u] = %uu;", &n, reinterpret_cast<unsigned *>(i)) == 2) { booleans[n & 15] = i[0] ? "1.0" : "0.0"; continue; }
        if (!line.compare(0, 7, "return ")) line.replace(0, 7, "current=");
        // GLSL 1.20 clamps numbers with a point only.
        line = Each(line, relative, [&](const std::smatch &m) {
            out.relative = true;
            out.constants = std::max(out.constants, unsigned(std::stoul(m[3])) + 1);
            return constants + ("int(clamp(float(" + m[1].str() + "+" + m[2].str() + "),0.0,float(K_LAST)))]");
        });
        line = Each(line, sample, [&](const std::smatch &m) {
            out.samplers |= 1u << (std::stoul(m[2]) & 7);
            out.bump |= m[1] == "texbem" || m[1] == "bem";
            return m[1].str() + "_" + m[2].str() + "(";
        });
        line = Each(line, indexed, [&](const std::smatch &m) {
            const std::string name = m[1];
            const unsigned k = unsigned(std::stoul(m[2]));
            if (name == "k") { out.constants = std::max(out.constants, k + 1); return constants + m[2].str() + "]"; }
            if (name == "coords") { out.coords |= 1u << k; return "texcoord" + m[2].str(); }
            if (name == "v") { out.inputs |= 1u << k; return (pixel ? "v" : "v_") + m[2].str(); }
            if (name != "oD") used[name == "r" ? 0 : name == "t" ? 1 : name == "d" ? 2 : name == "oC" ? 3 : 4] |= 1u << k;
            return name + "_" + m[2].str();
        });
        for (unsigned k = 0; k < 16; ++k)
        {
            const std::string b = "kb[" + std::to_string(k) + "]", c = "ki[" + std::to_string(k) + "]";
            if (!booleans[k].empty()) { Replace(line, b + " != 0u", booleans[k] + " != 0.0"); Replace(line, b, booleans[k]); }
            if (!integers[k].empty()) Replace(line, c, integers[k]);
        }
        Replace(line, ", TEXTURE_NAMES)", ")");
        Replace(line, ", 0u)", ", 0)");
        Replace(line, ", 1u)", ", 1)");
        Replace(line, ", 2u)", ", 2)");
        Replace(line, "float4", "vec4");
        Replace(line, "float3", "vec3");
        Replace(line, "int4", "ivec4");
        Replace(line, "dfdx(", "dFdx(");
        Replace(line, "dfdy(", "dFdy(");
        Replace(line, "discard_fragment();", "discard;");
        body += Calls(line) + "\n";
    }
    out.coords |= used[1];
    out.outputs = used[4];
    out.flow = body.find("ki[") != std::string::npos || body.find("kb[") != std::string::npos;
    static const char *const declare[] = {"vec4 r_#=vec4(0.0);\n", "vec4 t_#=texcoord#;\n", "float d_#=0.0;\n",
                                          "vec4 oC_#=vec4(0.0);\n", "vec4 oT_#=vec4(0.0,0.0,0.0,1.0);\n"};
    for (unsigned kind = 0; kind < 5; ++kind)
        for (unsigned n = 0; n < 32; ++n)
            if (used[kind] & (1u << n))
            {
                std::string one = declare[kind];
                Replace(one, "#", std::to_string(n));
                out.body += one;
            }
    out.body += body;
    return true;
}
std::string Flow120(const std::string &body, const int (*integers)[4], const unsigned *booleans)
{
    static const std::regex constant(R"(\bk([ib])\[(\d+)\]( != 0u)?)");
    return Each(body, constant, [&](const std::smatch &m) {
        const unsigned n = unsigned(std::stoul(m[2])) & 15;
        if (m[1] == "b") return std::string(booleans[n] ? "1.0" : "0.0") + (m[3].matched ? " != 0.0" : "");
        std::string all = "ivec4(";
        for (unsigned i = 0; i < 4; ++i) all += std::to_string(integers[n][i]) + (i < 3 ? "," : ")");
        return all;
    });
}
// What those statements call. GLSL 1.20 has no infinity.
const char Helpers120[] = R"(float saturate(float x){return clamp(x,0.0,1.0);}
vec2 saturate(vec2 x){return clamp(x,0.0,1.0);}
vec3 saturate(vec3 x){return clamp(x,0.0,1.0);}
vec4 saturate(vec4 x){return clamp(x,0.0,1.0);}
float vs_rcp(float x){return x==0.0?1e38:1.0/x;}
float vs_rsq(float x){float a=abs(x);return a==0.0?1e38:inversesqrt(a);}
float vs_log(float x){float a=abs(x);return a==0.0?-1e38:log2(a);}
vec4 vs_expp(float x){float f=floor(x);return vec4(exp2(f),x-f,exp2(x),1.0);}
vec4 vs_logp(float x){float a=abs(x);if(a==0.0)return vec4(-1e38,1,-1e38,1);float e=floor(log2(a));return vec4(e,a/exp2(e),log2(a),1);}
vec4 vs_lit(vec4 s){vec4 d=vec4(1,0,0,1);if(s.x>0){d.y=s.x;d.z=s.y>0?pow(s.y,clamp(s.w,-128.0,128.0)):0;}return d;}
vec4 vs_nrm(vec4 v){float l=length(v.xyz);return l>0?v/l:v;}
vec3 reflect_eye(vec3 n,vec3 e){float nn=dot(n,n);return nn!=0?2*dot(n,e)/nn*n-e:-e;}
vec4 rint(vec4 x){return floor(x+0.5);}
)";
} // namespace HostOpenGL::Program
