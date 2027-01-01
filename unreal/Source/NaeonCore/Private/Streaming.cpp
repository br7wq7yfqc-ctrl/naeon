#include "NaeonCore/Streaming.h"

namespace Naeon
{
LocationStreamer::Changes LocationStreamer::Update(const StarSystem& System, const std::vector<Viewer>& Viewers)
{
	Changes Out;
	const auto& Anchors = System.Anchors();
	Wanted.resize(Anchors.size(), false);
	for (std::size_t Index = 0; Index < Anchors.size(); ++Index)
	{
		const LocationDef& Location = System.Def().Locations[Index];
		const bool bNeeded = std::any_of(Viewers.begin(), Viewers.end(), [&](const Viewer& Eye) {
			const Vec3 ToAnchor = Anchors[Index].Position - Eye.Position;
			const double ClosingMs = std::max(0.0, Dot(Eye.Velocity, Normalized(ToAnchor)));
			return Length(ToAnchor) - std::min(ClosingMs * LeadTimeS, MaxLeadM) < (Wanted[Index] ? Location.UnloadRadiusM : Location.LoadRadiusM);
		});
		if (bNeeded != Wanted[Index])
		{
			Wanted[Index] = bNeeded;
			(bNeeded ? Out.Load : Out.Unload).push_back(static_cast<int>(Index));
		}
	}
	return Out;
}

bool LocationStreamer::IsWanted(int Location) const
{
	const auto Index = static_cast<std::size_t>(Location);
	return Index < Wanted.size() && Wanted[Index];
}
}
