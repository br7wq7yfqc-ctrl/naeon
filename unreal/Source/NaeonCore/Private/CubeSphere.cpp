#include "NaeonCore/CubeSphere.h"

#include "NaeonCore/Frames.h"

#include <array>

namespace Naeon
{
namespace
{
struct FaceAxes
{
	Vec3 Normal;
	Vec3 U;
	Vec3 V;
};

// U x V == Normal on every face, which keeps one winding for the whole sphere.
constexpr std::array<FaceAxes, CubeFaces> Faces = {{
	{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
	{{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
	{{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},
	{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
	{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
	{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}},
}};

// Border vertices counter-clockwise: bottom, right, top, left.
std::uint32_t BorderVertex(int Index, int Quads)
{
	const int Side = Index / Quads;
	const int Step = Index % Quads;
	const int Row = Quads + 1;
	switch (Side)
	{
	case 0: return static_cast<std::uint32_t>(Step);
	case 1: return static_cast<std::uint32_t>(Step * Row + Quads);
	case 2: return static_cast<std::uint32_t>(Quads * Row + Quads - Step);
	default: return static_cast<std::uint32_t>((Quads - Step) * Row);
	}
}
}

Vec3 PatchDirection(const PatchId& Id, double U, double V)
{
	const double Cells = static_cast<double>(1u << Id.Level);
	// The tangent warp keeps patches of one level close in area.
	const double A = std::tan((2.0 * (Id.X + U) / Cells - 1.0) * (Pi / 4.0));
	const double B = std::tan((2.0 * (Id.Y + V) / Cells - 1.0) * (Pi / 4.0));
	const FaceAxes& Face = Faces[Id.Face];
	return Normalized(Face.Normal + Face.U * A + Face.V * B);
}

PatchId PatchAt(const Vec3& UnitDirection, int Level)
{
	PatchId Result;
	double Best = -1.0;
	for (std::uint8_t Face = 0; Face < CubeFaces; ++Face)
	{
		const double Facing = Dot(UnitDirection, Faces[Face].Normal);
		if (Facing > Best)
		{
			Best = Facing;
			Result.Face = Face;
		}
	}
	const FaceAxes& Face = Faces[Result.Face];
	const double Cells = static_cast<double>(1u << Level);
	const auto Cell = [&](const Vec3& Axis) {
		const double Unit = std::atan(Dot(UnitDirection, Axis) / Best) / (Pi / 2.0) + 0.5;
		return static_cast<std::uint32_t>(std::clamp(Unit * Cells, 0.0, Cells - 1.0));
	};
	Result.Level = static_cast<std::uint8_t>(Level);
	Result.X = Cell(Face.U);
	Result.Y = Cell(Face.V);
	return Result;
}

PatchMesh BuildPatchMesh(const Terrain& Ground, const PatchId& Id, int Quads)
{
	// One extra ring outside the patch gives border normals that match the neighbours.
	const int Ring = Quads + 3;
	std::vector<Vec3> Points(static_cast<std::size_t>(Ring * Ring));
	for (int J = 0; J < Ring; ++J)
	{
		for (int I = 0; I < Ring; ++I)
		{
			const Vec3 Direction = PatchDirection(Id, static_cast<double>(I - 1) / Quads, static_cast<double>(J - 1) / Quads);
			Points[static_cast<std::size_t>(J * Ring + I)] = Direction * (Ground.RadiusM() + Ground.Height(Direction));
		}
	}

	PatchMesh Mesh;
	const Vec3 Middle = PatchDirection(Id, 0.5, 0.5);
	Mesh.Center = Middle * (Ground.RadiusM() + Ground.Height(Middle));
	const auto VertexCount = static_cast<std::size_t>((Quads + 1) * (Quads + 1) + 4 * Quads);
	Mesh.Positions.reserve(VertexCount);
	Mesh.Normals.reserve(VertexCount);
	for (int J = 1; J <= Quads + 1; ++J)
	{
		for (int I = 1; I <= Quads + 1; ++I)
		{
			const auto At = [&](int DI, int DJ) { return Points[static_cast<std::size_t>((J + DJ) * Ring + I + DI)]; };
			Mesh.Positions.push_back(At(0, 0) - Mesh.Center);
			Mesh.Normals.push_back(Normalized(Cross(At(1, 0) - At(-1, 0), At(0, 1) - At(0, -1)), Middle));
		}
	}

	const double SkirtM = PatchSkirtM(Ground.RadiusM(), Id.Level);
	for (int Index = 0; Index < 4 * Quads; ++Index)
	{
		const std::uint32_t Top = BorderVertex(Index, Quads);
		Mesh.Positions.push_back(Mesh.Positions[Top] - Normalized(Mesh.Center + Mesh.Positions[Top]) * SkirtM);
		Mesh.Normals.push_back(Mesh.Normals[Top]);
	}
	return Mesh;
}

std::vector<std::uint32_t> BuildPatchIndices(int Quads)
{
	std::vector<std::uint32_t> Indices;
	Indices.reserve(static_cast<std::size_t>(6 * Quads * Quads + 24 * Quads));
	const auto Row = static_cast<std::uint32_t>(Quads + 1);
	for (std::uint32_t J = 0; J + 1 < Row; ++J)
	{
		for (std::uint32_t I = 0; I + 1 < Row; ++I)
		{
			const std::uint32_t P00 = J * Row + I;
			const std::uint32_t P10 = P00 + 1;
			const std::uint32_t P01 = P00 + Row;
			const std::uint32_t P11 = P01 + 1;
			Indices.insert(Indices.end(), {P00, P01, P10, P10, P01, P11});
		}
	}
	const std::uint32_t FirstSkirt = Row * Row;
	for (int Index = 0; Index < 4 * Quads; ++Index)
	{
		const int Next = (Index + 1) % (4 * Quads);
		const std::uint32_t TopA = BorderVertex(Index, Quads);
		const std::uint32_t TopB = BorderVertex(Next, Quads);
		const std::uint32_t LowA = FirstSkirt + static_cast<std::uint32_t>(Index);
		const std::uint32_t LowB = FirstSkirt + static_cast<std::uint32_t>(Next);
		Indices.insert(Indices.end(), {TopA, TopB, LowA, TopB, LowB, LowA});
	}
	return Indices;
}
}
