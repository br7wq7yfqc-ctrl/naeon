#pragma once

#include "NaeonCore/Flight.h"
#include "UObject/Object.h"

#include "NaeonPlayMode.generated.h"

class ANaeonPlayerController;

// One genre in the shared world: flight, walking, later arena or strategy. Lives on the server and gives the player a
// pawn; in the transition context it writes only the fields of its own layer. A plugin adds a genre with a subclass
// and a line in PlayModes of the game mode, see Config/DefaultGame.ini.
UCLASS(Abstract)
class NAEONGAME_API UNaeonPlayMode : public UObject
{
	GENERATED_BODY()

public:
	virtual FName GetLayer() const PURE_VIRTUAL(UNaeonPlayMode::GetLayer, return NAME_None;);

	// The condition that stops the player right now, if there is one.
	virtual Naeon::Refusal CanEnter(const ANaeonPlayerController& Player) const { return {}; }

	// Called only after CanEnter has allowed it. Replaces the pawn.
	virtual void Enter(ANaeonPlayerController& Player) PURE_VIRTUAL(UNaeonPlayMode::Enter, );
};
