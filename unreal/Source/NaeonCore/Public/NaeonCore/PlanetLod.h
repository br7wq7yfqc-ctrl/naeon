#pragma once

#include "NaeonCore/CubeSphere.h"

#include <array>
#include <memory>
#include <vector>

namespace Naeon
{
struct LodSettings
{
	// Splitting stops when a patch is this small: with 32 quads the ground has a vertex every metre.
	double FinestPatchM = 32.0;
	// A patch splits when a viewer is closer than SplitFactor edges and merges back past MergeFactor edges.
	double SplitFactor = 1.5;
	double MergeFactor = 1.75;
};

// Decides which patches of a body exist and which of them are visible. Visible patches cover the whole sphere
// exactly once at any moment: a parent stays on screen until all four children are built.
class NAEONCORE_API PlanetLod
{
public:
	struct Changes
	{
		std::vector<PatchId> Build;
		std::vector<PatchId> Show;
		std::vector<PatchId> Hide;
		// Drop the mesh or cancel the build. A released patch is never visible.
		std::vector<PatchId> Release;
	};

	PlanetLod(const Terrain& InGround, const LodSettings& InSettings = {});

	// The six faces. Build them and mark them ready before the first Update.
	static std::array<PatchId, CubeFaces> Roots();

	// Returns false when the patch is no longer needed and its mesh should be dropped.
	bool MarkReady(const PatchId& Id);

	Changes Update(const std::vector<Vec3>& BodyViewers);

	int MaxLevel() const { return FinestLevel; }

	// Level of the visible patch under the direction, -1 before the roots are shown.
	int VisibleLevelAt(const Vec3& UnitDirection) const;

private:
	struct Node
	{
		PatchId Id;
		Vec3 Center;
		double EdgeM = 0.0;
		bool bReady = false;
		bool bVisible = false;
		std::unique_ptr<std::array<Node, 4>> Children;
	};

	Node MakeNode(const PatchId& Id) const;
	bool WantsSplit(const Node& Patch, const std::vector<Vec3>& BodyViewers) const;
	void Visit(Node& Patch, const std::vector<Vec3>& BodyViewers, Changes& Out);
	static void SetVisible(Node& Patch, bool bVisible, Changes& Out);
	static void DropChildren(Node& Patch, Changes& Out);

	const Terrain& Ground;
	LodSettings Settings;
	int FinestLevel = 0;
	std::array<Node, CubeFaces> Faces;
};
}
