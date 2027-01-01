#include "Test.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

namespace
{
struct Entry
{
	const char* Name;
	Test::Function Run;
};

std::vector<Entry>& Entries()
{
	static std::vector<Entry> List;
	return List;
}

int Failures = 0;
}

namespace Test
{
Registration::Registration(const char* Name, Function Run) { Entries().push_back({Name, Run}); }

void Fail(const char* File, int Line, const char* Expression)
{
	// A broken invariant inside a loop would otherwise flood the log.
	if (++Failures <= 20)
	{
		std::printf("    %s:%d: %s\n", File, Line, Expression);
	}
}

std::string ReadData(const char* RelativePath)
{
	std::ifstream Stream(std::string(NAEON_DATA_DIR) + "/" + RelativePath, std::ios::binary);
	return {std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>()};
}

Naeon::SystemDef LoadArk()
{
	Naeon::SystemDef System;
	std::string Error;
	if (!Naeon::LoadSystem(ReadData("Systems/ark.json"), System, Error))
	{
		std::printf("ark.json: %s\n", Error.c_str());
		std::exit(1);
	}
	return System;
}
}

int main(int ArgCount, char** Args)
{
	int Run = 0;
	for (const Entry& Item : Entries())
	{
		if (ArgCount > 1 && !std::strstr(Item.Name, Args[1]))
		{
			continue;
		}
		const int Before = Failures;
		const auto Start = std::chrono::steady_clock::now();
		Item.Run();
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
		std::printf("%s %s (%.0f ms)\n", Failures == Before ? "ok  " : "FAIL", Item.Name, Ms);
		++Run;
	}
	std::printf("%d tests, %d failed checks\n", Run, Failures);
	return Failures == 0 && Run > 0 ? 0 : 1;
}
