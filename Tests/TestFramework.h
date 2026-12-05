// Tiny dependency-free test framework (so CI needs nothing but a C++17 compiler + CMake).
//
//   TEST(name) { CHECK(cond); CHECK_NEAR(a, b, eps); CHECK_EQ(a, b); }
//
// The runner prints one line per test and a final machine-readable summary:
//   RESULT: passed=N failed=M total=T
// which scripts/make_badges.py parses.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace TF
{
	struct Case
	{
		const char* Name;
		void (*Fn)();
	};

	inline std::vector<Case>& Registry()
	{
		static std::vector<Case> R;
		return R;
	}

	inline int& CurrentFailures()
	{
		static int F = 0;
		return F;
	}

	struct Registrar
	{
		Registrar(const char* Name, void (*Fn)()) { Registry().push_back({ Name, Fn }); }
	};

	inline void Fail(const char* File, int Line, const char* Expr)
	{
		++CurrentFailures();
		std::printf("    %s:%d: check failed: %s\n", File, Line, Expr);
	}

	inline int Run(int Argc, char** Argv)
	{
		const char* Filter = nullptr;
		bool bList = false;
		for (int i = 1; i < Argc; ++i)
		{
			if (std::strcmp(Argv[i], "--list") == 0) { bList = true; }
			else if (std::strcmp(Argv[i], "--filter") == 0 && i + 1 < Argc) { Filter = Argv[++i]; }
		}

		int Passed = 0, Failed = 0;
		for (const Case& C : Registry())
		{
			if (Filter && !std::strstr(C.Name, Filter)) { continue; }
			if (bList) { std::printf("%s\n", C.Name); continue; }

			CurrentFailures() = 0;
			C.Fn();
			if (CurrentFailures() == 0)
			{
				++Passed;
				std::printf("[ PASS ] %s\n", C.Name);
			}
			else
			{
				++Failed;
				std::printf("[ FAIL ] %s\n", C.Name);
			}
		}
		if (bList) { return 0; }

		std::printf("\nRESULT: passed=%d failed=%d total=%d\n", Passed, Failed, Passed + Failed);
		return Failed == 0 ? 0 : 1;
	}
}

#define TEST(Name) \
	static void Name(); \
	static TF::Registrar Registrar_##Name(#Name, Name); \
	static void Name()

#define CHECK(Cond) do { if (!(Cond)) { TF::Fail(__FILE__, __LINE__, #Cond); } } while (0)
#define CHECK_EQ(A, B) do { if (!((A) == (B))) { TF::Fail(__FILE__, __LINE__, #A " == " #B); } } while (0)
#define CHECK_NEAR(A, B, Eps) do { if (!(std::fabs(static_cast<double>(A) - static_cast<double>(B)) <= (Eps))) { TF::Fail(__FILE__, __LINE__, #A " ~= " #B); } } while (0)
