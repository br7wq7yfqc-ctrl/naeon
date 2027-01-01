#include "Test.h"

#include "NaeonCore/CubeSphere.h"
#include "NaeonCore/Frames.h"
#include "NaeonCore/PlanetLod.h"

#include <algorithm>
#include <map>
#include <random>

using namespace Naeon;

namespace
{
constexpr int Quads = 32;

Vec3 RandomDirection(std::mt19937& Random)
{
	std::normal_distribution<double> Axis;
	return Normalized({Axis(Random), Axis(Random), Axis(Random)});
}

// Mirrors what the client has on screen, from the deltas alone.
class Screen
{
public:
	explicit Screen(const Terrain& Ground) : Lod(Ground)
	{
		for (const PatchId& Root : PlanetLod::Roots())
		{
			CHECK(Lod.MarkReady(Root));
			Meshes[Root.Key()] = {Root, true, false};
		}
	}

	void Tick(const std::vector<Vec3>& Viewers, std::mt19937& Random, std::size_t MaxBuilds)
	{
		std::shuffle(Queue.begin(), Queue.end(), Random);
		for (std::size_t Done = 0; Done < MaxBuilds && !Queue.empty(); ++Done)
		{
			const PatchId Id = Queue.back();
			Queue.pop_back();
			const auto It = Meshes.find(Id.Key());
			CHECK(Lod.MarkReady(Id) == (It != Meshes.end()));
			if (It != Meshes.end())
			{
				It->second.bReady = true;
			}
			else
			{
				++LateBuilds;
			}
		}
		const PlanetLod::Changes Changes = Lod.Update(Viewers);
		for (const PatchId& Id : Changes.Build)
		{
			CHECK(Meshes.emplace(Id.Key(), Mesh{Id, false, false}).second);
			Queue.push_back(Id);
		}
		for (const PatchId& Id : Changes.Hide)
		{
			CHECK(Meshes.at(Id.Key()).bVisible);
			Meshes.at(Id.Key()).bVisible = false;
		}
		for (const PatchId& Id : Changes.Show)
		{
			CHECK(Meshes.at(Id.Key()).bReady);
			Meshes.at(Id.Key()).bVisible = true;
		}
		for (const PatchId& Id : Changes.Release)
		{
			CHECK(!Meshes.at(Id.Key()).bVisible);
			Meshes.erase(Id.Key());
		}
		CheckCoverage();
	}

	bool Idle() const { return Queue.empty(); }

	std::size_t Visible() const
	{
		return static_cast<std::size_t>(std::count_if(Meshes.begin(), Meshes.end(), [](const auto& Item) { return Item.second.bVisible; }));
	}

	PlanetLod Lod;
	// Builds that finished after the patch had been released.
	int LateBuilds = 0;

private:
	struct Mesh
	{
		PatchId Id;
		bool bReady = false;
		bool bVisible = false;
	};

	// Areas in units of the finest patch: equal sums and no overlaps mean every point is covered once.
	void CheckCoverage() const
	{
		std::uint64_t Area = 0;
		for (const auto& [Key, Item] : Meshes)
		{
			if (Item.bVisible)
			{
				Area += std::uint64_t{1} << (2 * (MaxPatchLevel - Item.Id.Level));
				for (PatchId Parent = Item.Id; Parent.Level > 0;)
				{
					Parent = {Parent.Face, static_cast<std::uint8_t>(Parent.Level - 1), Parent.X / 2, Parent.Y / 2};
					const auto It = Meshes.find(Parent.Key());
					CHECK(It != Meshes.end() && !It->second.bVisible);
				}
			}
		}
		CHECK(Area == CubeFaces * (std::uint64_t{1} << (2 * MaxPatchLevel)));
	}

	std::map<std::uint64_t, Mesh> Meshes;
	std::vector<PatchId> Queue;
};
}

NAEON_TEST(PatchLookupMatchesProjection)
{
	std::mt19937 Random(1);
	for (int Index = 0; Index < 4000; ++Index)
	{
		const Vec3 Direction = RandomDirection(Random);
		const int Level = Index % (MaxPatchLevel + 1);
		const PatchId Id = PatchAt(Direction, Level);
		const Vec3 Middle = PatchDirection(Id, 0.5, 0.5);
		CHECK(PatchAt(Middle, Level) == Id);
		CHECK(Distance(Middle, Direction) < PatchEdgeM(1.0, Level));
	}
}

NAEON_TEST(PatchMeshesFaceOutwardsAndMeetAtBorders)
{
	const StarSystem Ark(Test::LoadArk());
	const Terrain& Ground = Ark.Bodies()[0].Ground;
	const std::vector<std::uint32_t> Indices = BuildPatchIndices(Quads);
	CHECK(Indices.size() == static_cast<std::size_t>(6 * Quads * Quads + 24 * Quads));
	const std::size_t GridIndices = static_cast<std::size_t>(6 * Quads * Quads);

	for (const PatchId& Id : {PatchId{0, 0, 0, 0}, PatchId{1, 3, 7, 0}, PatchId{2, 9, 100, 511}, PatchId{3, 1, 1, 1}, PatchId{4, 15, 20000, 3}, PatchId{5, 6, 0, 63}})
	{
		const PatchMesh Mesh = BuildPatchMesh(Ground, Id, Quads);
		CHECK(Mesh.Positions.size() == Mesh.Normals.size());
		const Vec3 Up = Normalized(Mesh.Center);
		for (std::size_t Index = 0; Index < Indices.size(); Index += 3)
		{
			const Vec3& A = Mesh.Positions[Indices[Index]];
			const Vec3& B = Mesh.Positions[Indices[Index + 1]];
			const Vec3& C = Mesh.Positions[Indices[Index + 2]];
			const Vec3 Facing = Cross(C - A, B - A);
			CHECK(Dot(Facing, Index < GridIndices ? Normalized(Mesh.Center + A) : RejectFrom(A + B + C, Up)) > 0.0);
		}
		for (const Vec3& Normal : Mesh.Normals)
		{
			CHECK_NEAR(Length(Normal), 1.0, 1e-9);
		}
	}

	// Two faces of the cube share an edge; the meshes must agree on it to the millimetre.
	const PatchMesh Left = BuildPatchMesh(Ground, {0, 0, 0, 0}, Quads);
	const PatchMesh Right = BuildPatchMesh(Ground, {2, 0, 0, 0}, Quads);
	int Shared = 0;
	for (std::size_t A = 0; A < static_cast<std::size_t>((Quads + 1) * (Quads + 1)); ++A)
	{
		for (std::size_t B = 0; B < static_cast<std::size_t>((Quads + 1) * (Quads + 1)); ++B)
		{
			Shared += Distance(Left.Center + Left.Positions[A], Right.Center + Right.Positions[B]) < 0.001 ? 1 : 0;
		}
	}
	CHECK(Shared == Quads + 1);
}

// Same numbers from clang, gcc and MSVC: client and server may be built by different compilers.
NAEON_TEST(TerrainIsReproducible)
{
	const StarSystem Ark(Test::LoadArk());
	struct Sample { std::size_t Body; double Lat; double Lon; double HeightM; };
	for (const Sample& Point : {Sample{0, 12.0, 205.0, -221.7273}, Sample{0, -33.3, 10.0, 414.5856}, Sample{1, 47.0, 120.0, -70.4583}, Sample{2, 5.0, 301.0, 428.1751}})
	{
		CHECK_NEAR(Ark.Bodies()[Point.Body].Ground.Height(DirectionFromLatLon(Point.Lat, Point.Lon)), Point.HeightM, 0.001);
	}
}

NAEON_TEST(TerrainStaysWithinRelief)
{
	const StarSystem Ark(Test::LoadArk());
	std::mt19937 Random(2);
	for (const StarSystem::Body& Body : Ark.Bodies())
	{
		double Lowest = 0.0;
		double Highest = 0.0;
		for (int Index = 0; Index < 20000; ++Index)
		{
			const double Height = Body.Ground.Height(RandomDirection(Random));
			Lowest = std::min(Lowest, Height);
			Highest = std::max(Highest, Height);
		}
		std::printf("    %s: %.0f .. %.0f m\n", Body.Def.Id.c_str(), Lowest, Highest);
		CHECK(Lowest > -Body.Def.Terrain.ReliefM && Highest < 1.2 * Body.Def.Terrain.ReliefM);
		CHECK(Highest - Lowest > 0.5 * Body.Def.Terrain.ReliefM);
	}
}

NAEON_TEST(PadsAreLevelAndReachable)
{
	const StarSystem Ark(Test::LoadArk());
	for (std::size_t Index = 0; Index < Ark.Anchors().size(); ++Index)
	{
		const StarSystem::Anchor& Pad = Ark.Anchors()[Index];
		const LocationDef& Def = Ark.Def().Locations[Index];
		const StarSystem::Body& Body = Ark.Bodies()[static_cast<std::size_t>(Pad.Body)];
		double Steepest = 0.0;
		for (double HeadingDeg = 0.0; HeadingDeg < 360.0; HeadingDeg += 10.0)
		{
			const Vec3 Away = SurfaceBasis(Pad.Frame.Up, HeadingDeg).Forward;
			const auto DirectionAt = [&](double AwayM) { return Normalized(Pad.Frame.Up + Away * (AwayM / Body.Def.RadiusM)); };
			CHECK_NEAR(Body.Ground.Height(DirectionAt(0.95 * Def.FlatRadiusM)), Body.Ground.Height(Pad.Frame.Up), 1e-6);
			for (double AwayM = 0.0; AwayM < Def.FlatRadiusM + Def.BlendRadiusM; AwayM += 5.0)
			{
				const Vec3 Direction = DirectionAt(AwayM);
				Steepest = std::max(Steepest, Degrees(AngleBetween(Body.Ground.Normal(Direction), Direction)));
			}
		}
		std::printf("    %s: steepest slope around %.1f deg\n", Def.Id.c_str(), Steepest);
		// UCharacterMovementComponent walks up to 44.7 degrees by default.
		CHECK(Steepest < 40.0);
	}
}

NAEON_TEST(LodCoversTheBodyOnceInAnyOrder)
{
	const StarSystem Ark(Test::LoadArk());
	const Terrain& Ground = Ark.Bodies()[2].Ground;
	const double Radius = Ground.RadiusM();
	std::mt19937 Random(3);
	Screen View(Ground);
	int Deepest = 0;
	for (int Flight = 0; Flight < 40; ++Flight)
	{
		const Vec3 From = RandomDirection(Random) * (Radius * 3.0);
		const Vec3 Spot = RandomDirection(Random);
		const Vec3 To = Spot * (Radius + Ground.Height(Spot) + 2.0);
		for (int Step = 0; Step <= 120; ++Step)
		{
			const double Alpha = 1.0 - std::pow(1.0 - Step / 120.0, 4.0);
			View.Tick({From + (To - From) * Alpha}, Random, 1 + Random() % 12);
		}
		Deepest = std::max(Deepest, View.Lod.VisibleLevelAt(Spot));
	}
	std::printf("    deepest level %d of %d, %d builds came too late\n", Deepest, View.Lod.MaxLevel(), View.LateBuilds);
	CHECK(Deepest == View.Lod.MaxLevel());
	CHECK(View.LateBuilds > 0);
}

NAEON_TEST(LodReachesFinestPatchesNearEveryViewer)
{
	const StarSystem Ark(Test::LoadArk());
	const Terrain& Ground = Ark.Bodies()[0].Ground;
	std::mt19937 Random(4);
	Screen View(Ground);
	std::vector<Vec3> Viewers;
	for (const double LonDeg : {205.0, 20.0})
	{
		const Vec3 Direction = DirectionFromLatLon(12.0, LonDeg);
		Viewers.push_back(Direction * (Ground.RadiusM() + Ground.Height(Direction) + 2.0));
	}
	int Ticks = 0;
	do
	{
		View.Tick(Viewers, Random, 64);
	} while (!View.Idle() && ++Ticks < 200);
	for (const Vec3& Viewer : Viewers)
	{
		CHECK(View.Lod.VisibleLevelAt(Normalized(Viewer)) == View.Lod.MaxLevel());
	}
	std::printf("    finest level %d, %zu visible patches for two viewers\n", View.Lod.MaxLevel(), View.Visible());
	CHECK(View.Visible() < 800);
}

// A fine patch hangs its skirt over the gap to a coarse neighbour, so the gap has to be smaller than the skirt.
NAEON_TEST(SkirtsCoverCracksBetweenLevels)
{
	const StarSystem Ark(Test::LoadArk());
	std::mt19937 Random(5);
	double Worst = 0.0;
	for (const StarSystem::Body& Body : Ark.Bodies())
	{
		const int Finest = PlanetLod(Body.Ground).MaxLevel();
		const double Radius = Body.Def.RadiusM;
		for (int Level = 0; Level < Finest; ++Level)
		{
			for (int Sample = 0; Sample < 60; ++Sample)
			{
				const PatchId Coarse = PatchAt(RandomDirection(Random), Level);
				const auto PointAt = [&](double U) {
					const Vec3 Direction = PatchDirection(Coarse, U, 0.0);
					return Direction * (Radius + Body.Ground.Height(Direction));
				};
				for (int Quad = 0; Quad < Quads; ++Quad)
				{
					const Vec3 Middle = (PointAt(static_cast<double>(Quad) / Quads) + PointAt((Quad + 1.0) / Quads)) * 0.5;
					const double Gap = std::abs(Length(Middle) - Length(PointAt((Quad + 0.5) / Quads)));
					Worst = std::max(Worst, Gap / PatchSkirtM(Radius, Level + 1));
				}
			}
		}
	}
	std::printf("    worst gap takes %.0f%% of the skirt\n", 100.0 * Worst);
	CHECK(Worst < 1.0);
}
