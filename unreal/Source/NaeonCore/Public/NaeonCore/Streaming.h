#pragma once

#include "NaeonCore/StarSystem.h"

#include <vector>

namespace Naeon
{
struct Viewer
{
	Vec3 Position;
	Vec3 Velocity;
};

// Decides which locations must be in memory. A fast viewer gets them earlier; the gap between the load and the
// unload radius keeps a location from flickering on the border.
class NAEONCORE_API LocationStreamer
{
public:
	struct Changes
	{
		std::vector<int> Load;
		std::vector<int> Unload;
	};

	explicit LocationStreamer(double InLeadTimeS = 10.0) : LeadTimeS(InLeadTimeS) {}

	Changes Update(const StarSystem& System, const std::vector<Viewer>& Viewers);
	bool IsWanted(int Location) const;

private:
	double LeadTimeS;
	std::vector<bool> Wanted;
};
}
