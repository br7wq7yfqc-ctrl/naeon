#pragma once

#include "NaeonCore/Math.h"

namespace Naeon
{
// Where a walker looks on a round body. The heading is carried along the ground as "up" turns, so it neither
// spins near the poles nor depends on a world axis.
struct SurfaceView
{
	static constexpr double MaxPitchDeg = 85.0;

	Vec3 Forward{1.0, 0.0, 0.0};
	double PitchDeg = 0.0;

	void Update(const Vec3& Up, double TurnDeg, double TiltDeg)
	{
		Forward = Normalized(RejectFrom(Forward, Up), Normalized(RejectFrom({1.0, 0.0, 0.0}, Up), {0.0, 1.0, 0.0}));
		const double Turn = Radians(TurnDeg);
		Forward = Forward * std::cos(Turn) + Cross(Up, Forward) * std::sin(Turn);
		PitchDeg = std::clamp(PitchDeg + TiltDeg, -MaxPitchDeg, MaxPitchDeg);
	}

	Vec3 LookDirection(const Vec3& Up) const
	{
		return Forward * std::cos(Radians(PitchDeg)) + Up * std::sin(Radians(PitchDeg));
	}
};
}
