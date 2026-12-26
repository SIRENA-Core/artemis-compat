// iet_indented_lua_regressions.cpp — synthetic fixture for indented [/lua].
#include "script/asb_parser.h"
#include "script/preprocess.h"

#include <iostream>
#include <string>

namespace {
int g_failures = 0;
void Check(bool ok, const std::string &what) {
    if (!ok) { ++g_failures; std::cerr << "FAIL: " << what << "\n"; }
}
} // namespace

int main() {
    // Real game scripts commonly indent the closing tag with a tab or spaces.
    const char *kFixture =
        "[lua]\n"
        "function foo()\n"
        "  return 1\n"
        "end\n"
        "  [/lua]\n"
        "[afterClose x=\"1\"]\n";
    artc::AsbScript script;
    Check(artc::ParseIetScript(artc::PreprocessScript(kFixture), &script),
          "parse indented [/lua] fixture");

    int lua_blocks = 0;
    bool code_ok = false, code_has_close = false, after_ok = false;
    for (const auto &ln : script.lines) {
        if (ln.command == "\x02LUA") {
            ++lua_blocks;
            for (const auto &kv : ln.attrs) if (kv.first == "code") {
                code_ok = kv.second.find("function foo()") != std::string::npos;
                if (kv.second.find("[/lua]") != std::string::npos) code_has_close = true;
            }
        }
        if (ln.command == "afterClose") after_ok = true;
    }
    Check(lua_blocks == 1, "exactly one LUA block for indented [/lua]");
    Check(code_ok, "indented [/lua] block has intended code");
    Check(!code_has_close, "closing [/lua] is not swallowed into the chunk");
    Check(after_ok, "tag after indented [/lua] is parsed as a tag");

    if (g_failures) {
        std::cerr << g_failures << " iet indented-lua regression failure(s)\n";
        return 1;
    }
    std::cout << "iet_indented_lua_regressions: ok\n";
    return 0;
}
