// A test is a function registered by the TEST macro; CHECK counts failures and goes on.
#pragma once
#include <cstdio>
#include <vector>

struct Test { const char* name; void (*run)(); };
inline std::vector<Test>& tests() { static std::vector<Test> t; return t; }
inline int& failures() { static int n = 0; return n; }
struct AddTest { AddTest(const char* name, void (*run)()) { tests().push_back({name, run}); } };

#define TEST(name) static void name(); static AddTest add_##name(#name, name); static void name()
#define CHECK(x) do { if (!(x)) { ++failures(); std::printf("  %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)
