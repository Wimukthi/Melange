// A very small test framework.  Read-only.
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
struct TestCase { const char* name; void (*fn)(); };
std::vector<TestCase>& allTests();
extern int g_failures;
struct Registrar { Registrar(const char* n, void (*f)()) { allTests().push_back({n, f}); } };
#define TEST(name) static void test_##name(); static Registrar reg_##name(#name, test_##name); static void test_##name()
#define CHECK_MSG(cond, msg) do { if (!(cond)) { ++g_failures; std::printf("  FAIL %s:%d: %s  [%s]\n", __FILE__, __LINE__, #cond, std::string(msg).c_str()); } } while (0)
#define CHECK(cond) CHECK_MSG(cond, "")
#define NEAR(a, b, tol) do { const double a_ = (a), b_ = (b); if (!(std::abs(a_ - b_) <= (tol))) { ++g_failures; std::printf("  FAIL %s:%d: %s = %.9g, expected %.9g (+- %.3g)\n", __FILE__, __LINE__, #a, a_, b_, (double) (tol)); } } while (0)
#define EQ(a, b) do { const std::string a_ = (a), b_ = (b); if (a_ != b_) { ++g_failures; std::printf("  FAIL %s:%d: %s = \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #a, a_.c_str(), b_.c_str()); } } while (0)
#define THROWS(expr) do { bool t_ = false; try { (void) (expr); } catch (const ohm::CircuitError& e) { t_ = e.what()[0] != 0; } if (!t_) { ++g_failures; std::printf("  FAIL %s:%d: %s must throw CircuitError with a message\n", __FILE__, __LINE__, #expr); } } while (0)
