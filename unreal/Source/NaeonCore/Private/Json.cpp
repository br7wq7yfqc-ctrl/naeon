#include "Json.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace Naeon::Json
{
namespace
{
constexpr int MaxDepth = 32;

class Parser
{
public:
	Parser(std::string_view InText, std::string& InError) : Text(InText), Error(InError) {}

	bool Run(Value& Out)
	{
		SkipSpace();
		if (!ParseValue(Out, 0))
		{
			return false;
		}
		SkipSpace();
		return Pos == Text.size() || Fail("unexpected text after the document");
	}

private:
	bool Fail(const char* Message)
	{
		const auto Line = 1 + std::count(Text.begin(), Text.begin() + static_cast<std::ptrdiff_t>(std::min(Pos, Text.size())), '\n');
		Error = "line " + std::to_string(Line) + ": " + Message;
		return false;
	}

	void SkipSpace()
	{
		while (Pos < Text.size() && (Text[Pos] == ' ' || Text[Pos] == '\t' || Text[Pos] == '\n' || Text[Pos] == '\r'))
		{
			++Pos;
		}
	}

	bool Take(char C)
	{
		SkipSpace();
		if (Pos < Text.size() && Text[Pos] == C)
		{
			++Pos;
			return true;
		}
		return false;
	}

	bool TakeWord(std::string_view Word)
	{
		if (Text.substr(Pos, Word.size()) == Word)
		{
			Pos += Word.size();
			return true;
		}
		return false;
	}

	bool ParseValue(Value& Out, int Depth)
	{
		if (Depth > MaxDepth)
		{
			return Fail("nesting is too deep");
		}
		SkipSpace();
		if (Pos >= Text.size())
		{
			return Fail("unexpected end of file");
		}
		switch (Text[Pos])
		{
		case '{': return ParseObject(Out, Depth);
		case '[': return ParseArray(Out, Depth);
		case '"':
			Out.Type = Kind::String;
			return ParseString(Out.String);
		case 't':
		case 'f':
			Out.Type = Kind::Bool;
			Out.Bool = Text[Pos] == 't';
			return TakeWord(Out.Bool ? "true" : "false") || Fail("unknown literal");
		case 'n':
			Out.Type = Kind::Null;
			return TakeWord("null") || Fail("unknown literal");
		default: return ParseNumber(Out);
		}
	}

	bool ParseNumber(Value& Out)
	{
		const char* Begin = Text.data() + Pos;
		const auto [End, Code] = std::from_chars(Begin, Text.data() + Text.size(), Out.Number);
		// from_chars also takes NaN and infinity, JSON has neither.
		if (Code != std::errc() || !std::isfinite(Out.Number))
		{
			return Fail("expected a value");
		}
		Out.Type = Kind::Number;
		Pos += static_cast<std::size_t>(End - Begin);
		return true;
	}

	bool ParseString(std::string& Out)
	{
		++Pos;
		Out.clear();
		while (Pos < Text.size() && Text[Pos] != '"')
		{
			char C = Text[Pos++];
			if (static_cast<unsigned char>(C) < 0x20)
			{
				return Fail("control character inside a string");
			}
			if (C == '\\')
			{
				const char Escaped = Pos < Text.size() ? Text[Pos++] : '\0';
				switch (Escaped)
				{
				case '"':
				case '\\':
				case '/': C = Escaped; break;
				case 'n': C = '\n'; break;
				case 't': C = '\t'; break;
				default: return Fail("unsupported escape sequence");
				}
			}
			Out.push_back(C);
		}
		if (Pos >= Text.size())
		{
			return Fail("string is not closed");
		}
		++Pos;
		return true;
	}

	bool ParseArray(Value& Out, int Depth)
	{
		++Pos;
		Out.Type = Kind::Array;
		if (Take(']'))
		{
			return true;
		}
		do
		{
			if (!ParseValue(Out.Items.emplace_back(), Depth + 1))
			{
				return false;
			}
		} while (Take(','));
		return Take(']') || Fail("expected ',' or ']'");
	}

	bool ParseObject(Value& Out, int Depth)
	{
		++Pos;
		Out.Type = Kind::Object;
		if (Take('}'))
		{
			return true;
		}
		do
		{
			SkipSpace();
			std::string Key;
			if (Pos >= Text.size() || Text[Pos] != '"')
			{
				return Fail("expected a field name");
			}
			if (!ParseString(Key))
			{
				return false;
			}
			if (std::find(Out.Keys.begin(), Out.Keys.end(), Key) != Out.Keys.end())
			{
				return Fail("duplicate field");
			}
			if (!Take(':'))
			{
				return Fail("expected ':'");
			}
			Out.Keys.push_back(std::move(Key));
			if (!ParseValue(Out.Items.emplace_back(), Depth + 1))
			{
				return false;
			}
		} while (Take(','));
		return Take('}') || Fail("expected ',' or '}'");
	}

	std::string_view Text;
	std::string& Error;
	std::size_t Pos = 0;
};
}

bool Parse(std::string_view Text, Value& Out, std::string& Error)
{
	return Parser(Text, Error).Run(Out);
}
}
