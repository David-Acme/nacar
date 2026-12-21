#include "gates/banned-gate.hxx"
#include "gates/violation.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
using nacar::gates::checkBanned;
using nacar::gates::Violation;

std::vector<Violation> check(std::string_view path, std::string_view text)
{
  return checkBanned(path, text);
}

std::size_t countOf(std::string_view path, std::string_view text)
{
  return check(path, text).size();
}

struct ReportsLineSpec
{
  std::string_view path;
  std::string_view text;
  std::size_t line;
};

bool reportsLine(ReportsLineSpec spec)
{
  for (const auto& violation : check(spec.path, spec.text)) {
    if (violation.line == spec.line) {
      return true;
    }
  }
  return false;
}
}

TEST_CASE("a banned keyword on its own line is reported on that line")
{
  const auto violations = check("src/a.cc", "int a;\nthrow x;\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "src/a.cc");
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message == "throw is not allowed");
}

TEST_CASE("throw try and catch are banned in library code")
{
  CHECK(countOf("src/a.cc", "void f() { throw 1; }\n") == 1);
  CHECK(countOf("src/a.cc", "void f() { try {} catch (int) {} }\n") == 2);
}

TEST_CASE("throw try and catch are banned in tests too")
{
  CHECK(countOf("tests/unit/a-test.cc", "void f() { throw 1; }\n") == 1);
  CHECK(countOf("tests/unit/a-test.cc",
                "void f() { try {} catch (...) {} }\n") == 2);
}

TEST_CASE("banned keywords inside a string or a comment are not reported")
{
  CHECK(countOf("src/a.cc", "auto s = \"throw try catch\";\n") == 0);
  CHECK(countOf("src/a.cc", "// throw\n/* try */\n") == 0);
}

TEST_CASE("a banned word inside a longer identifier is not reported")
{
  CHECK(countOf("src/a.cc", "int my_printf_helper(int retry_catcher);\n") == 0);
  CHECK(countOf("src/a.cc", "void f() { obj.try_lock(); }\n") == 0);
}

TEST_CASE("dynamic_cast and typeid are banned")
{
  CHECK(countOf("src/a.cc", "auto p = dynamic_cast<int*>(q);\n") == 1);
  CHECK(countOf("src/a.cc", "auto t = typeid(int);\n") == 1);
}

TEST_CASE("goto NULL rand srand and time_t are banned")
{
  CHECK(countOf("src/a.cc", "goto end;\n") == 1);
  CHECK(countOf("src/a.cc", "int* p = NULL;\n") == 1);
  CHECK(countOf("src/a.cc", "int x = rand();\n") == 1);
  CHECK(countOf("src/a.cc", "void srand(unsigned);\n") == 1);
  CHECK(countOf("src/a.cc", "time_t now;\n") == 1);
}

TEST_CASE("mktime strftime and char8_t are banned")
{
  CHECK(countOf("src/a.cc", "auto t = mktime(&x);\n") == 1);
  CHECK(countOf("src/a.cc", "strftime(b, n, f, &x);\n") == 1);
  CHECK(countOf("src/a.cc", "char8_t c;\n") == 1);
}

TEST_CASE("the printf and scanf families are banned")
{
  CHECK(countOf("src/a.cc", "std::printf(\"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "fprintf(f, \"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "sprintf(b, \"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "snprintf(b, 1, \"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "vprintf(f, a);\n") == 1);
  CHECK(countOf("src/a.cc", "vfprintf(f, f2, a);\n") == 1);
  CHECK(countOf("src/a.cc", "vsprintf(b, f, a);\n") == 1);
  CHECK(countOf("src/a.cc", "vsnprintf(b, 1, f, a);\n") == 1);
  CHECK(countOf("src/a.cc", "wprintf(L\"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "fwprintf(f, L\"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "swprintf(b, 1, L\"x\");\n") == 1);
  CHECK(countOf("src/a.cc", "scanf(\"%d\", &x);\n") == 1);
  CHECK(countOf("src/a.cc", "fscanf(f, \"%d\", &x);\n") == 1);
  CHECK(countOf("src/a.cc", "sscanf(s, \"%d\", &x);\n") == 1);
  CHECK(countOf("src/a.cc", "vscanf(f, a);\n") == 1);
  CHECK(countOf("src/a.cc", "vfscanf(f, f2, a);\n") == 1);
  CHECK(countOf("src/a.cc", "vsscanf(s, f, a);\n") == 1);
}

TEST_CASE("environment writers are banned and reads are not")
{
  CHECK(countOf("src/a.cc", "int x = setenv(\"TZ\", \"UTC\", 1);\n") == 1);
  CHECK(countOf("src/a.cc", "unsetenv(\"TZ\");\n") == 1);
  CHECK(countOf("src/a.cc", "putenv(s);\n") == 1);
  CHECK(countOf("src/a.cc", "clearenv();\n") == 1);
  CHECK(countOf("src/a.cc", "_putenv(s);\n") == 1);
  CHECK(countOf("src/a.cc", "_putenv_s(\"TZ\", \"UTC\");\n") == 1);
  CHECK(countOf("src/a.cc", "_wputenv(s);\n") == 1);
  CHECK(countOf("src/a.cc", "_wputenv_s(\"TZ\", \"UTC\");\n") == 1);
  CHECK(countOf("src/a.cc", "SetEnvironmentVariableA(\"TZ\", v);\n") == 1);
  CHECK(countOf("src/a.cc", "SetEnvironmentVariableW(L\"TZ\", v);\n") == 1);
  CHECK(countOf("src/a.cc", "SetEnvironmentVariable(L\"TZ\", v);\n") == 1);
  CHECK(countOf("src/a.cc", "SetEnvironmentStrings(e);\n") == 1);
  CHECK(countOf("src/a.cc", "SetEnvironmentStringsA(e);\n") == 1);
  CHECK(countOf("src/a.cc", "SetEnvironmentStringsW(e);\n") == 1);
  CHECK(countOf("src/a.cc", "_tputenv(s);\n") == 1);
  CHECK(countOf("src/a.cc", "_tputenv_s(\"TZ\", \"UTC\");\n") == 1);
  CHECK(countOf("src/a.cc", "auto v = std::getenv(\"TZ\");\n") == 0);
  CHECK(countOf("src/a.cc", "auto v = GetEnvironmentVariableW(n, b, 1);\n") ==
        0);
}

TEST_CASE("localtime and gmtime families are banned by prefix")
{
  CHECK(countOf("src/a.cc", "auto t = localtime(&x);\n") == 1);
  CHECK(countOf("src/a.cc", "localtime_r(&x, &y);\n") == 1);
  CHECK(countOf("src/a.cc", "gmtime_s(&x, &y);\n") == 1);
  CHECK(countOf("src/a.cc", "auto t = gmtime(&x);\n") == 1);
  CHECK(countOf("src/a.cc", "int mygmtimes = 1;\n") == 0);
}

TEST_CASE(
    "std bind endl regex future async and tm are banned in the std namespace")
{
  CHECK(countOf("src/a.cc", "auto f = std::bind(g);\n") == 1);
  CHECK(countOf("src/a.cc", "std::cout << std::endl;\n") == 1);
  CHECK(countOf("src/a.cc", "std::regex r;\n") == 1);
  CHECK(countOf("src/a.cc", "std::future<int> f;\n") == 1);
  CHECK(countOf("src/a.cc", "auto f = std::async(g);\n") == 1);
  CHECK(countOf("src/a.cc", "std::tm t;\n") == 1);
  CHECK(countOf("src/a.cc", "struct tm t;\n") == 1);
}

TEST_CASE("a local variable named like a banned std name is not reported")
{
  CHECK(countOf("src/a.cc", "auto tm = 1;\nint bind = 2;\nint endl = 3;\n") ==
        0);
}

TEST_CASE("a std name not in the banned list is not reported")
{
  CHECK(countOf("src/a.cc", "std::string s;\nauto v = std::vector<int>{};\n") ==
        0);
}

TEST_CASE("typedef is banned in C++ files and allowed in C files")
{
  CHECK(countOf("src/a.cc", "typedef int Handle;\n") == 1);
  CHECK(countOf("include/nacar/nacar.h", "typedef int Handle;\n") == 1);
  CHECK(countOf("tests/abi/abi-c-test.c", "typedef int Handle;\n") == 0);
}

TEST_CASE("new is banned and placement of operator new is allowed")
{
  CHECK(countOf("src/a.cc", "auto p = new int{3};\n") == 1);
  CHECK(countOf("src/a.cc", "void* operator new(unsigned long n);\n") == 0);
}

TEST_CASE("delete is banned and a deleted function is allowed")
{
  CHECK(countOf("src/a.cc", "delete p;\n") == 1);
  CHECK(countOf("src/a.cc", "void operator delete(void* p) noexcept;\n") == 0);
  CHECK(countOf("src/a.cc", "struct A { A(const A&) = delete; };\n") == 0);
}

TEST_CASE("system_clock::now is allowed only in the SystemClock source")
{
  CHECK(countOf("src/base/time/system-clock.cc",
                "auto n = std::chrono::system_clock::now();\n") == 0);
  CHECK(countOf("src/base/time/instant.cc",
                "auto n = std::chrono::system_clock::now();\n") == 1);
  CHECK(countOf("tests/unit/a-test.cc",
                "auto n = std::chrono::system_clock::now();\n") == 1);
}

TEST_CASE("system_clock without now is not reported")
{
  CHECK(countOf("src/a.cc", "using clock = std::chrono::system_clock;\n") == 0);
}

TEST_CASE("sleep_for and sleep_until are banned in tests only")
{
  CHECK(countOf("tests/unit/a-test.cc", "std::this_thread::sleep_for(d);\n") ==
        1);
  CHECK(countOf("tests/unit/a-test.cc", "sleep_until(t);\n") == 1);
  CHECK(countOf("src/a.cc", "std::this_thread::sleep_for(d);\n") == 0);
}

TEST_CASE("a u8 literal is banned in the public API only")
{
  CHECK(countOf("include/nacar/a.hxx", "auto s = u8\"x\";\n") == 1);
  CHECK(countOf("include/nacar/a.hxx", "auto s = u8R\"(x)\";\n") == 1);
  CHECK(countOf("src/a.cc", "auto s = u8\"x\";\n") == 0);
}

TEST_CASE("UTF-16 literals are banned outside Windows sources")
{
  CHECK(countOf("src/a.cc", "auto s = u\"x\";\n") == 1);
  CHECK(countOf("src/a.cc", "auto s = uR\"(x)\";\n") == 1);
  CHECK(countOf("src/base/io-windows.cc", "auto s = u\"x\";\n") == 0);
  CHECK(countOf("src/a.cc", "auto s = U\"x\";\n") == 0);
}

TEST_CASE("char16_t and u16string are banned outside Windows sources")
{
  CHECK(countOf("src/a.cc", "char16_t c;\n") == 1);
  CHECK(countOf("src/a.cc", "std::u16string s;\n") == 1);
  CHECK(countOf("src/a.cc", "std::u16string_view s;\n") == 1);
  CHECK(countOf("src/base/io-windows.cc", "char16_t c;\n") == 0);
}

TEST_CASE("UTF-16 is allowed in ICU sources but not in their headers")
{
  CHECK(countOf("src/base/locale/foo-icu.cc", "std::u16string s;\n") == 0);
  CHECK(countOf("src/base/locale/foo-icu.cc", "auto s = u\"x\";\n") == 0);
  CHECK(countOf("src/base/locale/foo-icu.hxx", "std::u16string s;\n") == 1);
  CHECK(countOf("src/a.cc", "std::u16string s;\n") == 1);
}

TEST_CASE("a C array declaration is banned")
{
  CHECK(countOf("src/a.cc", "int values[3];\n") == 1);
  CHECK(countOf("src/a.cc", "static char name[] = \"x\";\n") == 1);
  CHECK(countOf("src/a.cc", "using Row = int[3];\n") == 1);
  CHECK(countOf("src/a.cc", "char* buffer[4];\n") == 0);
}

TEST_CASE("indexing an existing value is not a C array")
{
  CHECK(countOf("src/a.cc", "int f(int* v, int i) { return v[i]; }\n") == 0);
  CHECK(countOf("src/a.cc", "int g(int* v) { int x = v[0]; return x; }\n") ==
        0);
  CHECK(countOf("src/a.cc", "auto [a, b] = pair;\n") == 0);
  CHECK(countOf("src/a.cc", "struct S { int operator[](int i); };\n") == 0);
  CHECK(countOf("src/a.cc",
                "auto f = [](int) { return 1; };\nint z = a[1] + b[2];\n") ==
        0);
  CHECK(countOf("src/a.cc", "class [[nodiscard]] h;\n") == 0);
}

TEST_CASE("C arrays are allowed in C files")
{
  CHECK(countOf("tests/abi/abi-c-test.c", "int values[3];\n") == 0);
}

TEST_CASE("a C-style cast is banned")
{
  CHECK(countOf("src/a.cc", "auto x = (int)value;\n") == 1);
  CHECK(countOf("src/a.cc", "auto x = (char*)buffer;\n") == 1);
  CHECK(countOf("src/a.cc", "auto x = (std::size_t) n;\n") == 1);
  CHECK(countOf("src/a.cc", "(void)value;\n") == 1);
  CHECK(countOf("src/a.cc", "auto x = (int)(y);\n") == 1);
  CHECK(countOf("src/a.cc", "auto x = (int)-1;\n") == 1);
  CHECK(countOf("src/a.cc", "auto x = (int)&y;\n") == 1);
}

TEST_CASE("a parenthesized expression or call is not a C-style cast")
{
  CHECK(countOf("src/a.cc", "auto x = (a * b) - c;\n") == 0);
  CHECK(countOf("src/a.cc", "auto x = (a) + b;\n") == 0);
  CHECK(countOf("src/a.cc", "auto x = static_cast<int>(value);\n") == 0);
  CHECK(countOf("src/a.cc", "auto x = f(a) + b;\n") == 0);
  CHECK(countOf("src/a.cc", "if (ready) return;\n") == 0);
  CHECK(countOf("src/a.cc", "while (x) y();\n") == 0);
  CHECK(countOf("src/a.cc", "auto f = [](int x) -> int { return x; };\n") == 0);
  CHECK(countOf("src/a.cc", "auto f = [](int) mutable { return 1; };\n") == 0);
  CHECK(countOf("src/a.cc", "void g(int) noexcept;\n") == 0);
  CHECK(countOf("src/a.cc", "int h(int) const;\n") == 0);
  CHECK(countOf("src/a.cc", "auto x = sizeof(int) * 2;\n") == 0);
  CHECK(countOf("src/a.cc", "auto x = (int)\n;\n") == 0);
}

TEST_CASE("C-style casts are allowed in C files")
{
  CHECK(countOf("tests/abi/abi-c-test.c", "auto x = (int)value;\n") == 0);
}

TEST_CASE(
    "a directive other than include pragma define or conditional is banned")
{
  CHECK(countOf("src/a.cc", "#error no\n") == 1);
  CHECK(countOf("src/a.cc", "#pragma message(\"x\")\n") == 1);
  CHECK(countOf("src/a.cc", "#import <x>\n") == 1);
  CHECK(countOf("src/a.cc", "#\n") == 0);
  CHECK(countOf("src/a.cc", "#1\n") == 1);
}

TEST_CASE("pragma once and include are allowed everywhere")
{
  CHECK(countOf("src/a.hxx", "#pragma once\n#include <nacar/x.hxx>\n") == 0);
  CHECK(countOf("src/a.cc", "#include \"a.hxx\"\n") == 0);
  CHECK(countOf("src/a.cc", "#include <iostream>\n") == 1);
  CHECK(countOf("src/a.cc", "#include <iostream.h>\n") == 0);
}

TEST_CASE("include of iostream is reported on the include line")
{
  CHECK(reportsLine(ReportsLineSpec{.path = "src/a.cc",
                                    .text = "int x;\n#include <iostream>\n",
                                    .line = 2}));
}

TEST_CASE("pragma other than once is banned")
{
  CHECK(countOf("src/a.hxx", "#pragma GCC system_header\n") == 1);
  CHECK(countOf("src/a.hxx", "#pragma\n") == 1);
}

TEST_CASE("a define with a NACAR name is allowed and any other name is banned")
{
  CHECK(countOf("include/nacar/nacar.h", "#define NACAR_API x\n") == 0);
  CHECK(countOf("include/nacar/nacar.h", "#define MAX 3\n") == 1);
  CHECK(countOf("src/a.cc", "#undef NACAR_X\n") == 0);
  CHECK(countOf("src/a.cc", "#undef MAX\n") == 1);
  CHECK(countOf("src/a.cc", "#define\n") == 1);
  CHECK(countOf("src/a.cc", "#define 1\n") == 1);
}

TEST_CASE("a NACAR conditional is allowed and its else and endif match it")
{
  CHECK(countOf("src/a.cc",
                "#ifdef NACAR_X\nint a;\n#else\nint b;\n#endif\n") == 0);
  CHECK(countOf("src/a.cc", "#ifndef NACAR_X\n#endif\n") == 0);
  CHECK(countOf("src/a.cc",
                "#if defined(NACAR_A) && defined(NACAR_B)\n#endif\n") == 0);
}

TEST_CASE("a conditional on a macro that is not a NACAR name is banned")
{
  CHECK(countOf("src/a.cc", "#ifdef DEBUG\n#endif\n") == 1);
  CHECK(countOf("src/a.cc", "#if defined(_WIN32)\n#endif\n") == 1);
  CHECK(countOf("src/a.cc", "#if 0\n#endif\n") == 1);
  CHECK(countOf("src/a.cc", "#ifdef\n#endif\n") == 1);
}

TEST_CASE("a conditional with a mixed condition is banned")
{
  CHECK(countOf("src/a.cc", "#if defined(NACAR_A) && defined(B)\n#endif\n") ==
        1);
}

TEST_CASE(
    "an elif on a NACAR name is allowed and an elif on another name is banned")
{
  CHECK(countOf("src/a.cc",
                "#ifdef NACAR_A\n#elif defined(NACAR_B)\n#endif\n") == 0);
  CHECK(countOf("src/a.cc", "#ifdef NACAR_A\n#elif defined(B)\n#endif\n") == 1);
}

TEST_CASE("else elif and endif without an opening conditional are banned")
{
  CHECK(countOf("src/a.cc", "#else\n") == 1);
  CHECK(countOf("src/a.cc", "#endif\n") == 1);
  CHECK(countOf("src/a.cc", "#elif defined(NACAR_A)\n") == 1);
}

TEST_CASE("an allowed conditional without endif is reported at its opener")
{
  const auto violations = check("src/a.cc", "int a;\n#ifdef NACAR_A\nint b;\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message == "conditional without #endif");
}

TEST_CASE("nacar.h may test the cplusplus macro and any other header may not")
{
  CHECK(countOf("include/nacar/nacar.h",
                "#ifdef __cplusplus\nextern \"C\" {\n#endif\n") == 0);
  CHECK(countOf("include/nacar/other.h", "#ifdef __cplusplus\n#endif\n") == 1);
}

TEST_CASE("nacar.h may select its export macro on the windows macro")
{
  CHECK(countOf("include/nacar/nacar.h",
                "#if defined(_WIN32)\n#define NACAR_API x\n#endif\n") == 0);
  CHECK(countOf("include/nacar/other.h", "#if defined(_WIN32)\n#endif\n") == 1);
}

TEST_CASE("a directive on a continued line is recognised")
{
  CHECK(countOf("src/a.cc", "#define NACAR_X \\\n  1\n") == 0);
}

TEST_CASE("a scan failure is reported as a violation on the failing line")
{
  const auto violations = check("src/a.cc", "int a;\n/* open\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message == "Unterminated block comment");
}

TEST_CASE("markdown code and other files are not checked by the banned gate")
{
  CHECK(countOf("docs/a.md", "throw\n") == 0);
  CHECK(countOf("src/a.in", "#cmakedefine X\n") == 0);
  CHECK(countOf("CMakeLists.txt", "throw\n") == 0);
}

TEST_CASE(
    "a header file in a .in template is checked only for compiler builtins")
{
  CHECK(countOf("src/base/log/log-config.hxx.in", "#cmakedefine NACAR_X\n") ==
        0);
  CHECK(countOf("src/base/log/log-config.hxx.in",
                "inline constexpr auto X = __builtin_expect(a, 1);\n") == 1);
}

TEST_CASE("a compiler builtin is banned and the message says MSVC lacks it")
{
  const auto violations =
      check("src/a.cc",
            "bool f() { return __builtin_add_overflow(a, b, &r); }\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message ==
        "__builtin_add_overflow is a compiler builtin that does not exist in "
        "MSVC; use std::numeric_limits checks before the operation");
}

TEST_CASE("a compiler builtin names its standard alternative")
{
  const auto bitCast =
      check("src/a.cc", "auto b = __builtin_bit_cast(int, f);\n");
  REQUIRE(bitCast.size() == 1);
  CHECK(bitCast.front().message ==
        "__builtin_bit_cast is a compiler builtin that does not exist in MSVC; "
        "use std::bit_cast");

  const auto expect = check("src/a.cc", "if (__builtin_expect(x, 1)) {}\n");
  REQUIRE(expect.size() == 1);
  CHECK(expect.front().message ==
        "__builtin_expect is a compiler builtin that does not exist in MSVC; "
        "use [[likely]] or [[unlikely]]");

  const auto unreachable = check("src/a.cc", "__builtin_unreachable();\n");
  REQUIRE(unreachable.size() == 1);
  CHECK(unreachable.front().message ==
        "__builtin_unreachable is a compiler builtin that does not exist in "
        "MSVC; use a standard C++ alternative");
}

TEST_CASE("every compiler builtin family is banned")
{
  CHECK(countOf("src/a.cc", "int c = __builtin_popcount(x);\n") == 1);
  CHECK(countOf("src/a.cc", "int c = __builtin_clzll(x);\n") == 1);
  CHECK(countOf("src/a.cc", "int c = __builtin_ctz(x);\n") == 1);
  CHECK(countOf("src/a.cc", "bool b = __builtin_sub_overflow(a, b, &c);\n") ==
        1);
  CHECK(countOf("src/a.cc", "bool b = __builtin_mul_overflow(a, b, &c);\n") ==
        1);
}

TEST_CASE("a compiler builtin is banned in C files too")
{
  CHECK(countOf("tests/abi/abi-c-test.c",
                "int x = __builtin_expect(y, 1);\n") == 1);
}

TEST_CASE("a compiler builtin name in a string or a longer identifier is not "
          "reported")
{
  CHECK(countOf("src/a.cc", "auto s = \"__builtin_expect\";\n") == 0);
  CHECK(countOf("src/a.cc", "int my__builtin_flag = 1;\n") == 0);
  CHECK(countOf("src/a.cc", "// __builtin_expect\n") == 0);
}

TEST_CASE("a clean library file has no violations")
{
  CHECK(countOf("src/a.cc", "#include <nacar/base/error/result.hxx>\n"
                            "namespace nacar\n{\nint add(int a, int b)\n{\n"
                            "  return a + b;\n}\n}\n") == 0);
}

TEST_CASE("a hash in the middle of a line is not a directive")
{
  CHECK(countOf("src/a.cc", "int a = 1; # 2\n") == 0);
}

TEST_CASE(
    "a macro-looking include at the end of a file without newline is scanned")
{
  CHECK(countOf("src/a.cc", "#error") == 1);
}

TEST_CASE("std without a scope operator is not reported")
{
  CHECK(countOf("src/a.cc", "int x = std;\n") == 0);
  CHECK(countOf("src/a.cc", "int y = std ;\n") == 0);
  CHECK(countOf("src/a.cc", "std") == 0);
  CHECK(countOf("src/a.cc", "std:") == 0);
}

TEST_CASE(
    "std followed by a scope operator at the end of a file is not reported")
{
  CHECK(countOf("src/a.cc", "std::") == 0);
}

TEST_CASE("a system_clock scope that is not now is not reported")
{
  CHECK(countOf("src/a.cc",
                "using d = std::chrono::system_clock::duration;\n") == 0);
}

TEST_CASE("tm at the start of a file is not reported")
{
  CHECK(countOf("src/a.cc", "tm\n") == 0);
}

TEST_CASE("an identifier at the end of a file is not a literal prefix")
{
  CHECK(countOf("include/nacar/a.hxx", "#pragma once\nu8") == 0);
  CHECK(countOf("src/a.cc", "u") == 0);
}

TEST_CASE("a lambda after return is not a C array")
{
  CHECK(countOf("src/a.cc", "int g() { return [] { return 1; }(); }\n") == 0);
}

TEST_CASE("an index at the start of a file is not a C array")
{
  CHECK(countOf("src/a.cc", "v[0] = 1;\n") == 0);
}

TEST_CASE("an unmatched parenthesis at the end of a file is not a cast")
{
  CHECK(countOf("src/a.cc", "(int") == 0);
  CHECK(countOf("src/a.cc", "(int)") == 0);
}

TEST_CASE("an empty parenthesis pair is not a cast")
{
  CHECK(countOf("src/a.cc", "x = ();\n") == 0);
}

TEST_CASE("a C-style cast before a number or a literal is reported")
{
  CHECK(countOf("src/a.cc", "auto x = (int)3;\n") == 1);
  CHECK(countOf("src/a.cc", "auto x = (char)\"\";\n") == 1);
}

TEST_CASE("a directive without a newline at the end of a file is scanned")
{
  CHECK(countOf("src/a.cc", "#error") == 1);
}

TEST_CASE("an ifdef with a non identifier name is banned")
{
  CHECK(countOf("src/a.cc", "#ifdef 1\n#endif\n") == 1);
}

TEST_CASE("an unclosed banned conditional is reported once")
{
  CHECK(countOf("src/a.cc", "#ifdef DEBUG\n") == 1);
}

TEST_CASE("a nacar header conditional on another name is banned")
{
  CHECK(countOf("include/nacar/nacar.h", "#ifdef DEBUG\n#endif\n") == 1);
}

TEST_CASE("system_clock at the end of input is not a clock read")
{
  CHECK(countOf("src/a.cc", "system_clock") == 0);
}

TEST_CASE("system_clock with a single colon is not a clock read")
{
  CHECK(countOf("src/a.cc", "x = system_clock:now;\n") == 0);
}

TEST_CASE("system_clock with colons at the end of input is not a clock read")
{
  CHECK(countOf("src/a.cc", "system_clock::") == 0);
  CHECK(countOf("src/a.cc", "system_clock:") == 0);
}

TEST_CASE("a platform macro name used as an identifier is reported")
{
  const auto violations = check("src/a.cc", "const int OVERFLOW = 1;\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 1);
  CHECK(violations.front().message ==
        "OVERFLOW is a macro on a supported platform");
}

TEST_CASE("every platform macro name is reported as an identifier")
{
  CHECK(countOf("src/a.cc", "int far = 1;\n") == 1);
  CHECK(countOf("src/a.cc", "int IN = 1;\n") == 1);
  CHECK(countOf("src/a.cc", "int small = 1;\n") == 1);
  CHECK(countOf("src/a.cc", "int cdecl = 1;\n") == 1);
}

TEST_CASE("a platform macro name inside a longer identifier is not reported")
{
  CHECK(countOf("src/a.cc", "int OVERFLOWS = 1;\n") == 0);
  CHECK(countOf("src/a.cc", "int far_end = 1;\n") == 0);
  CHECK(countOf("src/a.cc", "int ARITHMETIC_OVERFLOW = 1;\n") == 0);
}

TEST_CASE("a platform macro name inside a string or a comment is not reported")
{
  CHECK(countOf("src/a.cc", "auto s = \"OVERFLOW far\";\n") == 0);
  CHECK(countOf("src/a.cc", "// OVERFLOW\n/* far */\n") == 0);
}

TEST_CASE("min and max with a scope qualifier are not reported")
{
  CHECK(countOf("src/a.cc", "auto a = std::max(1, 2);\n") == 0);
  CHECK(countOf("src/a.cc", "auto b = (std::min)(1, 2);\n") == 0);
  CHECK(countOf("src/a.cc", "auto c = std::numeric_limits<int>::max();\n") ==
        0);
}

TEST_CASE("min and max without a scope qualifier are reported")
{
  CHECK(countOf("src/a.cc", "auto a = max(1, 2);\n") == 1);
  CHECK(countOf("src/a.cc", "auto b = flag ? 1 : max;\n") == 1);
}

TEST_CASE("the std time zone database functions are banned in src")
{
  CHECK(countOf("src/base/time/a.cc",
                "const auto& db = std::chrono::get_tzdb();\n") == 1);
  CHECK(countOf("src/base/time/a.cc",
                "const auto* zone = std::chrono::current_zone();\n") == 1);
  CHECK(countOf("src/base/time/a.cc",
                "const auto* zone = std::chrono::locate_zone(name);\n") == 1);
  CHECK(countOf("src/base/time/a.cc",
                "const auto& db = std::chrono::get_tzdb_list();\n") == 1);
  CHECK(countOf("src/base/time/a.cc", "std::chrono::reload_tzdb();\n") == 1);
  CHECK(countOf("src/base/time/a.cc",
                "const auto v = std::chrono::remote_version();\n") == 1);
  CHECK(countOf("src/base/time/a.cc",
                "std::chrono::zoned_time<std::chrono::seconds> zt{};\n") == 1);
}

TEST_CASE("the std time zone database functions are reported on their line")
{
  CHECK(reportsLine(ReportsLineSpec{
      .path = "src/base/time/a.cc",
      .text = "int x = 1;\nauto* zone = std::chrono::locate_zone(n);\n",
      .line = 2}));
}

TEST_CASE("the std time zone database functions are allowed outside src")
{
  CHECK(countOf("tests/unit/a.cc",
                "const auto* zone = std::chrono::locate_zone(name);\n") == 0);
  CHECK(countOf("tests/unit/a.cc",
                "const auto& db = std::chrono::get_tzdb();\n") == 0);
  CHECK(countOf("tests/unit/a.cc",
                "std::chrono::zoned_time<std::chrono::seconds> zt{};\n") == 0);
  CHECK(countOf("tests/unit/a.cc",
                "const auto& db = std::chrono::get_tzdb_list();\n") == 0);
  CHECK(countOf("tests/unit/a.cc", "std::chrono::reload_tzdb();\n") == 0);
  CHECK(countOf("tests/unit/a.cc",
                "const auto v = std::chrono::remote_version();\n") == 0);
}

TEST_CASE(
    "a time zone database name inside a longer identifier is not reported")
{
  CHECK(countOf("src/base/time/a.cc", "int get_tzdb_count = 0;\n") == 0);
  CHECK(countOf("src/base/time/a.cc", "auto zone = my_current_zone;\n") == 0);
  CHECK(countOf("src/base/time/a.cc", "int reload_tzdb_count = 0;\n") == 0);
  CHECK(countOf("src/base/time/a.cc", "auto v = my_remote_version;\n") == 0);
  CHECK(countOf("src/base/time/a.cc", "using zoned_time_offset = int;\n") == 0);
  CHECK(countOf("src/base/time/a.cc", "int get_tzdb_list_size = 0;\n") == 0);
}

TEST_CASE("std::format and the format header are banned")
{
  CHECK(countOf("src/a.cc", "auto s = std::format(\"{}\", 1);\n") == 1);
  CHECK(countOf("src/a.cc", "using std::format;\n") == 1);
  CHECK(countOf("src/a.cc", "#include <format>\n") == 1);
  CHECK(countOf("src/a.cc", "#include <fmt/format.h>\n") == 0);
}

TEST_CASE("fmt format and a format identifier are allowed")
{
  CHECK(countOf("src/a.cc", "auto s = fmt::format(\"{}\", 1);\n") == 0);
  CHECK(countOf("src/a.cc", "int format = 0;\nint reformat = format;\n") == 0);
  CHECK(countOf("src/a.cc", "auto s = my::format(1);\n") == 0);
}

TEST_CASE("the format header is reported on the include line")
{
  CHECK(reportsLine(ReportsLineSpec{.path = "src/a.cc",
                                    .text = "int x;\n#include <format>\n",
                                    .line = 2}));
  const auto violations = check("src/a.cc", "#include <format>\n");
  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message == "<format> is not allowed");
}

TEST_CASE("a member call to detach is banned")
{
  CHECK(countOf("src/a.cc", "void f(std::thread& t) { t.detach(); }\n") == 1);
  CHECK(countOf("src/a.cc", "void f(std::thread* t) { t->detach(); }\n") == 1);
  CHECK(countOf("src/a.cc", "void f(T& t) { t . detach ( ); }\n") == 1);
  CHECK(check("src/a.cc", "void f(std::thread& t) { t.detach(); }\n")
            .front()
            .message ==
        "detach() is not allowed; use std::jthread or TaskScope");
}

TEST_CASE("detach that is not a member call is not reported")
{
  CHECK(countOf("src/a.cc", "void f(Node& n) { n.detachChild(); }\n") == 0);
  CHECK(countOf("src/a.cc", "void f(Node& n) { n.detach_all(); }\n") == 0);
  CHECK(countOf("src/a.cc", "void detach();\n") == 0);
  CHECK(countOf("src/a.cc", "void f() { detach(); }\n") == 0);
  CHECK(countOf("src/a.cc", "auto p = &Node::detach;\n") == 0);
  CHECK(countOf("src/a.cc", "int detach = 1;\nint y = detach;\n") == 0);
  CHECK(countOf("src/a.cc", "void f(T& t) { t.detach; }\n") == 0);
}

TEST_CASE("nodiscard is allowed on a class, struct or enum class declaration")
{
  CHECK(countOf("include/nacar/a.hxx", "class [[nodiscard]] Task;\n") == 0);
  CHECK(countOf("include/nacar/a.hxx",
                "struct [[nodiscard]] Result {\n  int v;\n};\n") == 0);
  CHECK(countOf("include/nacar/a.hxx",
                "enum class [[nodiscard]] Status { ok };\n") == 0);
  CHECK(countOf("src/a.cc",
                "template <class T>\nclass [[nodiscard]] Box {};\n") == 0);
  CHECK(countOf("src/a.cc", "enum class [[nodiscard]] Status { ok };\n") == 0);
  CHECK(countOf("src/a.cc", "struct [[nodiscard]] Result {};\n") == 0);
}

TEST_CASE("nodiscard on a function is reported on its line")
{
  CHECK(countOf("src/a.cc", "[[nodiscard]] int f();\n") == 1);
  CHECK(reportsLine(ReportsLineSpec{.path = "src/a.cc",
                                    .text = "int x;\n[[nodiscard]] int f();\n",
                                    .line = 2}));
  const auto violations = check("src/a.cc", "[[nodiscard]] int f();\n");
  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message ==
        "[[nodiscard]] is only allowed on a class, struct or enum class "
        "declaration");
}

TEST_CASE("nodiscard is banned on methods, constructors and lambdas")
{
  CHECK(countOf("src/a.cc",
                "struct S {\n  [[nodiscard]] int get() const;\n};\n") == 1);
  CHECK(countOf("src/a.cc", "struct S {\n  [[nodiscard]] S();\n};\n") == 1);
  CHECK(countOf("src/a.cc", "auto f = []() [[nodiscard]] { return 1; };\n") ==
        1);
}

TEST_CASE("nodiscard is banned on templates and on specifiers")
{
  CHECK(countOf("src/a.cc", "template <class T>\n[[nodiscard]] T f();\n") == 1);
  CHECK(countOf("src/a.cc", "struct S { static [[nodiscard]] int f(); };\n") ==
        1);
  CHECK(countOf("src/a.cc",
                "constexpr [[nodiscard]] int f() { return 1; }\n") == 1);
  CHECK(countOf("src/a.cc", "inline [[nodiscard]] int f();\n") == 1);
  CHECK(countOf("src/a.cc", "struct S { virtual [[nodiscard]] int f(); };\n") ==
        1);
  CHECK(countOf("src/a.cc", "struct S { friend [[nodiscard]] int f(S); };\n") ==
        1);
}

TEST_CASE("nodiscard with a reason is banned on a function and on a type")
{
  CHECK(countOf("src/a.cc", "[[nodiscard(\"reason\")]] int f();\n") == 1);
  CHECK(countOf("src/a.cc", "class [[nodiscard(\"reason\")]] Task;\n") == 1);
}

TEST_CASE("a nodiscard name without the double bracket is not an attribute")
{
  CHECK(countOf("src/a.cc", "int nodiscard = 1;\nint y = nodiscard;\n") == 0);
  CHECK(countOf("src/a.cc", "auto c = [nodiscard](int) { return 1; };\n") == 0);
}

TEST_CASE("a header named new in an include directive is not a new-expression")
{
  CHECK(countOf("src/base/a.cc", "#include <new>\n") == 0);
  CHECK(countOf("src/base/a.cc", "#include <new>\nint x;\n") == 0);
}

TEST_CASE("a new-expression is still reported after an include directive")
{
  CHECK(countOf("src/base/a.cc", "#include <new>\nauto* p = new int{1};\n") ==
        1);
  CHECK(countOf("src/base/a.cc", "auto* p = new int{1};\n") == 1);
}

TEST_CASE("an operator new declaration is still allowed")
{
  CHECK(countOf("src/base/a.cc", "void* operator new(std::size_t size);\n") ==
        0);
}
