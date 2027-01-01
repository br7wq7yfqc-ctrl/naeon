#pragma once

#include "NaeonCore/Catalog.h"
#include "NaeonCore/Math.h"

// Frames, from the outside in:
//   system  - metres, the star is at the origin; canonical position for saves, network and server handoff;
//   body    - system axes, origin at the centre of the body (bodies do not rotate yet);
//   surface - forward is the heading, right, up is away from the centre of the body.
namespace Naeon
{
inline Vec3 OrbitPosition(const OrbitDef& Orbit)
{
	const double Angle = Radians(Orbit.AngleDeg);
	const double Inclination = Radians(Orbit.InclinationDeg);
	return Vec3{std::cos(Angle) * std::cos(Inclination), std::sin(Angle) * std::cos(Inclination), std::sin(Inclination)} * Orbit.RadiusM;
}

// Y is negated because the axes are left-handed: east stays on the right hand when facing north.
inline Vec3 DirectionFromLatLon(double LatDeg, double LonDeg)
{
	const double Lat = Radians(LatDeg);
	const double Lon = Radians(LonDeg);
	return {std::cos(Lat) * std::cos(Lon), -std::cos(Lat) * std::sin(Lon), std::sin(Lat)};
}

// Heading is clockwise from north. At the poles "north" falls back to the X axis.
inline Basis SurfaceBasis(const Vec3& Up, double HeadingDeg)
{
	const Vec3 North = Normalized(RejectFrom({0.0, 0.0, 1.0}, Up), Normalized(RejectFrom({1.0, 0.0, 0.0}, Up)));
	const Vec3 East = Cross(Up, North);
	const double Heading = Radians(HeadingDeg);
	const Vec3 Forward = North * std::cos(Heading) + East * std::sin(Heading);
	return {Forward, Cross(Up, Forward), Up};
}

inline double AngleBetween(const Vec3& UnitA, const Vec3& UnitB) { return std::atan2(Length(Cross(UnitA, UnitB)), Dot(UnitA, UnitB)); }

inline double SurfaceDistance(double RadiusM, const Vec3& UnitA, const Vec3& UnitB) { return RadiusM * AngleBetween(UnitA, UnitB); }

inline double MassLockRadius(const BodyDef& Body) { return MassLockFactor * (Body.RadiusM + Body.AtmosphereM); }
}
