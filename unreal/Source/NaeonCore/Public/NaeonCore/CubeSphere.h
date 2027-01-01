#pragma once

#include "NaeonCore/Math.h"
#include "NaeonCore/Terrain.h"

#include <cstdint>
#include <vector>

namespace Naeon
{
// A square cell of one cube face, projected on the sphere. Level 0 is the whole face.
struct PatchId
{
	std::uint8_t Face = 0;
	std::uint8_t Level = 0;
	std::uint32_t X = 0;
	std::uint32_t Y = 0;

	constexpr bool operator==(const PatchId&) const = default;

	constexpr std::uint64_t Key() const
	{
		return (static_cast<std::uint64_t>(Face) << 61) | (static_cast<std::uint64_t>(Level) << 56) |
			(static_cast<std::uint64_t>(X) << 28) | static_cast<std::uint64_t>(Y);
	}

	constexpr PatchId Child(int Index) const
	{
		return {Face, static_cast<std::uint8_t>(Level + 1), X * 2u + static_cast<std::uint32_t>(Index & 1), Y * 2u + static_cast<std::uint32_t>(Index >> 1)};
	}
};

inline constexpr int CubeFaces = 6;
inline constexpr int MaxPatchLevel = 20;

// U and V run over [0, 1] inside the patch; values slightly outside are allowed and continue the surface.
NAEONCORE_API Vec3 PatchDirection(const PatchId& Id, double U, double V);

NAEONCORE_API PatchId PatchAt(const Vec3& UnitDirection, int Level);

inline double PatchEdgeM(double RadiusM, int Level) { return RadiusM * (Pi / 2.0) / static_cast<double>(1u << Level); }

// How far the skirt hangs below the border of a patch.
inline double PatchSkirtM(double RadiusM, int Level) { return 1.0 + 0.04 * PatchEdgeM(RadiusM, Level); }

struct PatchMesh
{
	// Body-frame centre in metres; positions are relative to it so that they survive the cast to float.
	Vec3 Center;
	std::vector<Vec3> Positions;
	std::vector<Vec3> Normals;
};

// (Quads + 1)^2 grid vertices, then a skirt of 4 * Quads vertices that hides cracks between levels of detail.
NAEONCORE_API PatchMesh BuildPatchMesh(const Terrain& Ground, const PatchId& Id, int Quads);

// Shared by all patches. Winding follows Unreal: for a triangle ABC, (C - A) x (B - A) points outwards.
NAEONCORE_API std::vector<std::uint32_t> BuildPatchIndices(int Quads);
}
