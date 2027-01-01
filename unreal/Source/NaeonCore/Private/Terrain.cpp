#include "NaeonCore/Terrain.h"

#include "NaeonCore/Frames.h"

namespace Naeon
{
namespace
{
std::uint32_t Mix(std::uint32_t Hash)
{
	Hash ^= Hash >> 16;
	Hash *= 0x7feb352du;
	Hash ^= Hash >> 15;
	Hash *= 0x846ca68bu;
	Hash ^= Hash >> 16;
	return Hash;
}

double CornerGradient(std::int32_t X, std::int32_t Y, std::int32_t Z, std::uint32_t Seed, const Vec3& Offset)
{
	const std::uint32_t Hash = Mix(Mix(Mix(Seed + static_cast<std::uint32_t>(X)) + static_cast<std::uint32_t>(Y)) + static_cast<std::uint32_t>(Z));
	const auto Component = [Hash](int Shift) { return static_cast<double>((Hash >> Shift) & 1023u) / 511.5 - 1.0; };
	return Component(0) * Offset.X + Component(10) * Offset.Y + Component(20) * Offset.Z;
}

double Mixed(double A, double B, double Alpha) { return A + (B - A) * Alpha; }

// Gradient noise, roughly in [-1, 1].
double Noise(const Vec3& P, std::uint32_t Seed)
{
	const double FloorX = std::floor(P.X);
	const double FloorY = std::floor(P.Y);
	const double FloorZ = std::floor(P.Z);
	const auto X = static_cast<std::int32_t>(FloorX);
	const auto Y = static_cast<std::int32_t>(FloorY);
	const auto Z = static_cast<std::int32_t>(FloorZ);
	const Vec3 F{P.X - FloorX, P.Y - FloorY, P.Z - FloorZ};
	const auto Fade = [](double T) { return T * T * T * (T * (T * 6.0 - 15.0) + 10.0); };
	const double U = Fade(F.X);
	const double V = Fade(F.Y);
	const double W = Fade(F.Z);
	const auto Corner = [&](int DX, int DY, int DZ) {
		return CornerGradient(X + DX, Y + DY, Z + DZ, Seed, {F.X - DX, F.Y - DY, F.Z - DZ});
	};
	const double Near = Mixed(Mixed(Corner(0, 0, 0), Corner(1, 0, 0), U), Mixed(Corner(0, 1, 0), Corner(1, 1, 0), U), V);
	const double Far = Mixed(Mixed(Corner(0, 0, 1), Corner(1, 0, 1), U), Mixed(Corner(0, 1, 1), Corner(1, 1, 1), U), V);
	return 1.3 * Mixed(Near, Far, W);
}

double Fbm(Vec3 P, int Octaves, std::uint32_t Seed)
{
	double Sum = 0.0;
	double Amplitude = 0.5;
	for (int Octave = 0; Octave < Octaves; ++Octave)
	{
		Sum += Amplitude * Noise(P, Seed + static_cast<std::uint32_t>(Octave));
		P = P * 2.0;
		Amplitude *= 0.5;
	}
	return Sum;
}

// Sharp crests, in [0, 1].
double Ridges(Vec3 P, int Octaves, std::uint32_t Seed)
{
	double Sum = 0.0;
	double Amplitude = 0.5;
	double Previous = 1.0;
	for (int Octave = 0; Octave < Octaves; ++Octave)
	{
		const double Crest = std::max(0.0, 1.0 - std::abs(Noise(P, Seed + static_cast<std::uint32_t>(Octave))));
		const double Ridge = Crest * Crest * Previous;
		Sum += Amplitude * Ridge;
		Previous = Ridge;
		P = P * 2.0;
		Amplitude *= 0.5;
	}
	return Sum;
}

// Wavelengths are metres on the ground, so bodies of any size get features of the same scale.
constexpr double MountainWavelengthM = 24000.0;
constexpr double DetailWavelengthM = 640.0;
}

Terrain::Terrain(const BodyDef& Body, const std::vector<LocationDef>& Locations)
	: Radius(Body.RadiusM), Def(Body.Terrain)
{
	for (const LocationDef& Location : Locations)
	{
		if (Location.Body == Body.Id)
		{
			const Vec3 Direction = DirectionFromLatLon(Location.LatDeg, Location.LonDeg);
			Sites.push_back({Direction, Location.FlatRadiusM, Location.FlatRadiusM + Location.BlendRadiusM, NaturalHeight(Direction)});
		}
	}
}

double Terrain::NaturalHeight(const Vec3& UnitDirection) const
{
	const double Plains = Fbm(UnitDirection * 1.7, 7, Def.Seed);
	const double MountainBelt = SmoothStep(0.02, 0.28, Fbm(UnitDirection * 3.1, 4, Def.Seed + 100u));
	const double Mountains = MountainBelt > 0.0 ? Ridges(UnitDirection * (Radius / MountainWavelengthM), 7, Def.Seed + 200u) : 0.0;
	const double Detail = Fbm(UnitDirection * (Radius / DetailWavelengthM), 6, Def.Seed + 300u);
	return Def.ReliefM * (0.5 * Plains + 0.7 * MountainBelt * Mountains) + Def.DetailM * Detail * (1.0 + 2.0 * MountainBelt);
}

double Terrain::Height(const Vec3& UnitDirection) const
{
	// Loader guarantees that a blend zone never reaches the flat zone of another site, so the order does not matter there.
	double Result = NaturalHeight(UnitDirection);
	for (const Site& Level : Sites)
	{
		const double Gap = Radius * Length(UnitDirection - Level.Direction);
		if (Gap < Level.OuterM)
		{
			Result = Mixed(Level.HeightM, Result, SmoothStep(Level.FlatM, Level.OuterM, Gap));
		}
	}
	return Result;
}

double Terrain::Altitude(const Vec3& BodyPosition) const
{
	return Length(BodyPosition) - Radius - Height(Normalized(BodyPosition));
}

Vec3 Terrain::Normal(const Vec3& UnitDirection, double StepM) const
{
	const Basis Local = SurfaceBasis(UnitDirection, 0.0);
	const auto Point = [&](const Vec3& Offset) {
		const Vec3 Direction = Normalized(UnitDirection + Offset * (StepM / Radius));
		return Direction * (Radius + Height(Direction));
	};
	const Vec3 AlongForward = Point(Local.Forward) - Point(-Local.Forward);
	const Vec3 AlongRight = Point(Local.Right) - Point(-Local.Right);
	return Normalized(Cross(AlongForward, AlongRight), UnitDirection);
}
}
