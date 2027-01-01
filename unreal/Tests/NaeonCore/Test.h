#pragma once

#include "NaeonCore/StarSystem.h"

#include <cstdio>

namespace Test
{
using Function = void (*)();

struct Registration
{
	Registration(const char* Name, Function Run);
};

void Fail(const char* File, int Line, const char* Expression);

Naeon::SystemDef LoadArk();
std::string ReadData(const char* RelativePath);
}

#define NAEON_TEST(Name) \
	static void Name(); \
	static const Test::Registration Register##Name(#Name, &Name); \
	static void Name()

#define CHECK(Expression) \
	do { if (!(Expression)) { Test::Fail(__FILE__, __LINE__, #Expression); } } while (false)

#define CHECK_NEAR(Actual, Expected, Tolerance) \
	do { \
		const double ActualValue = (Actual); \
		const double ExpectedValue = (Expected); \
		if (!(std::abs(ActualValue - ExpectedValue) <= (Tolerance))) \
		{ \
			std::printf("    %s = %.9g, expected %.9g\n", #Actual, ActualValue, ExpectedValue); \
			Test::Fail(__FILE__, __LINE__, #Actual " is near " #Expected); \
		} \
	} while (false)
