#pragma once

#include "CoreMinimal.h"
#include "NaeonCore/Math.h"

// The core counts in metres, the engine in centimetres. Axes are the same.
namespace NaeonUnits
{
inline constexpr double CmPerM = 100.0;

inline FVector ToVector(const Naeon::Vec3& V) { return FVector(V.X, V.Y, V.Z); }
inline FVector ToCm(const Naeon::Vec3& Metres) { return ToVector(Metres) * CmPerM; }

inline Naeon::Vec3 ToVec3(const FVector& V) { return {V.X, V.Y, V.Z}; }
inline Naeon::Vec3 ToMetres(const FVector& Cm) { return ToVec3(Cm / CmPerM); }

inline FQuat LookAlong(const FVector& Forward, const FVector& Up) { return FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(); }
inline FQuat ToQuat(const Naeon::Basis& Frame) { return LookAlong(ToVector(Frame.Forward), ToVector(Frame.Up)); }
}
