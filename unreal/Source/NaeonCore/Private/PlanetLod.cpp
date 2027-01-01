#include "NaeonCore/PlanetLod.h"

namespace Naeon
{
PlanetLod::PlanetLod(const Terrain& InGround, const LodSettings& InSettings)
	: Ground(InGround), Settings(InSettings)
{
	while (FinestLevel < MaxPatchLevel && PatchEdgeM(Ground.RadiusM(), FinestLevel) > Settings.FinestPatchM)
	{
		++FinestLevel;
	}
	for (const PatchId& Root : Roots())
	{
		Faces[Root.Face] = MakeNode(Root);
	}
}

std::array<PatchId, CubeFaces> PlanetLod::Roots()
{
	std::array<PatchId, CubeFaces> Result;
	for (std::uint8_t Face = 0; Face < CubeFaces; ++Face)
	{
		Result[Face].Face = Face;
	}
	return Result;
}

PlanetLod::Node PlanetLod::MakeNode(const PatchId& Id) const
{
	Node Result;
	Result.Id = Id;
	const Vec3 Middle = PatchDirection(Id, 0.5, 0.5);
	Result.Center = Middle * (Ground.RadiusM() + Ground.Height(Middle));
	Result.EdgeM = PatchEdgeM(Ground.RadiusM(), Id.Level);
	return Result;
}

bool PlanetLod::MarkReady(const PatchId& Id)
{
	Node* Patch = &Faces[Id.Face];
	for (int Level = Id.Level; Level > 0; --Level)
	{
		if (!Patch->Children)
		{
			return false;
		}
		const int Shift = Level - 1;
		const std::uint32_t Index = ((Id.X >> Shift) & 1u) | (((Id.Y >> Shift) & 1u) << 1);
		Patch = &(*Patch->Children)[Index];
	}
	Patch->bReady = true;
	return true;
}

bool PlanetLod::WantsSplit(const Node& Patch, const std::vector<Vec3>& BodyViewers) const
{
	if (Patch.Id.Level >= FinestLevel)
	{
		return false;
	}
	const double Factor = Patch.Children ? Settings.MergeFactor : Settings.SplitFactor;
	return std::any_of(BodyViewers.begin(), BodyViewers.end(), [&](const Vec3& Viewer) {
		return Distance(Viewer, Patch.Center) < Factor * Patch.EdgeM;
	});
}

PlanetLod::Changes PlanetLod::Update(const std::vector<Vec3>& BodyViewers)
{
	Changes Out;
	for (Node& Face : Faces)
	{
		if (Face.bReady)
		{
			Visit(Face, BodyViewers, Out);
		}
	}
	return Out;
}

void PlanetLod::Visit(Node& Patch, const std::vector<Vec3>& BodyViewers, Changes& Out)
{
	if (!WantsSplit(Patch, BodyViewers))
	{
		DropChildren(Patch, Out);
		SetVisible(Patch, true, Out);
		return;
	}

	if (!Patch.Children)
	{
		Patch.Children = std::make_unique<std::array<Node, 4>>();
		for (int Index = 0; Index < 4; ++Index)
		{
			Node& Child = (*Patch.Children)[static_cast<std::size_t>(Index)];
			Child = MakeNode(Patch.Id.Child(Index));
			Out.Build.push_back(Child.Id);
		}
	}

	const bool bChildrenReady = std::all_of(Patch.Children->begin(), Patch.Children->end(), [](const Node& Child) { return Child.bReady; });
	SetVisible(Patch, !bChildrenReady, Out);
	if (bChildrenReady)
	{
		for (Node& Child : *Patch.Children)
		{
			Visit(Child, BodyViewers, Out);
		}
	}
}

void PlanetLod::SetVisible(Node& Patch, bool bVisible, Changes& Out)
{
	if (Patch.bVisible != bVisible)
	{
		Patch.bVisible = bVisible;
		(bVisible ? Out.Show : Out.Hide).push_back(Patch.Id);
	}
}

void PlanetLod::DropChildren(Node& Patch, Changes& Out)
{
	if (Patch.Children)
	{
		for (Node& Child : *Patch.Children)
		{
			DropChildren(Child, Out);
			SetVisible(Child, false, Out);
			Out.Release.push_back(Child.Id);
		}
		Patch.Children.reset();
	}
}

int PlanetLod::VisibleLevelAt(const Vec3& UnitDirection) const
{
	const PatchId Deepest = PatchAt(UnitDirection, FinestLevel);
	const Node* Patch = &Faces[Deepest.Face];
	for (int Shift = FinestLevel - 1; Shift >= 0 && !Patch->bVisible && Patch->Children; --Shift)
	{
		const std::uint32_t Index = ((Deepest.X >> Shift) & 1u) | (((Deepest.Y >> Shift) & 1u) << 1);
		Patch = &(*Patch->Children)[Index];
	}
	return Patch->bVisible ? Patch->Id.Level : -1;
}
}
