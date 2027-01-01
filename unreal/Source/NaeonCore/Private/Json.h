#pragma once

#include <string>
#include <string_view>
#include <vector>

// The engine has FJsonSerializer, but system files must also load in CI where the engine is absent,
// and both sides have to run the same loader.
namespace Naeon::Json
{
enum class Kind { Null, Bool, Number, String, Array, Object };

struct Value
{
	Kind Type = Kind::Null;
	bool Bool = false;
	double Number = 0.0;
	std::string String;
	// Elements of an array or values of an object. Keys[i] names Items[i] in an object.
	std::vector<Value> Items;
	std::vector<std::string> Keys;
};

bool Parse(std::string_view Text, Value& Out, std::string& Error);
}
