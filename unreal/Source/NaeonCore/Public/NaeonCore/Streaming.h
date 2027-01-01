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

// Decides which locations must be in memory. A fast viewer gets them earlier, by MaxLeadM at most: ten seconds of CRUISE
// take a ship across half of the system. The gap between the load and the unload radius keeps a location from flickering
// on the border.
class NAEONCORE_API LocationStreamer
{
public:
	struct Changes
	{
		std::vector<int> Load;
		std::vector<int> Unload;
	};

	explicit LocationStreamer(double InLeadTimeS = 10.0, double InMaxLeadM = 10000.0) : LeadTimeS(InLeadTimeS), MaxLeadM(InMaxLeadM) {}

	Changes Update(const StarSystem& System, const std::vector<Viewer>& Viewers);
	bool IsWanted(int Location) const;

private:
	double LeadTimeS;
	double MaxLeadM;
	std::vector<bool> Wanted;
};
}
