#pragma once

#include <algorithm>
#include <cmath>

// Same axes and handedness as Unreal (X forward, Y right, Z up, left-handed), but in metres.
namespace Naeon
{
inline constexpr double Pi = 3.14159265358979323846;

constexpr double Radians(double AngleDeg) { return AngleDeg * (Pi / 180.0); }
constexpr double Degrees(double AngleRad) { return AngleRad * (180.0 / Pi); }

struct Vec3
{
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;

	constexpr Vec3 operator+(const Vec3& V) const { return {X + V.X, Y + V.Y, Z + V.Z}; }
	constexpr Vec3 operator-(const Vec3& V) const { return {X - V.X, Y - V.Y, Z - V.Z}; }
	constexpr Vec3 operator-() const { return {-X, -Y, -Z}; }
	constexpr Vec3 operator*(double S) const { return {X * S, Y * S, Z * S}; }
	constexpr Vec3 operator/(double S) const { return {X / S, Y / S, Z / S}; }
	constexpr Vec3& operator+=(const Vec3& V) { X += V.X; Y += V.Y; Z += V.Z; return *this; }
};

constexpr double Dot(const Vec3& A, const Vec3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

constexpr Vec3 Cross(const Vec3& A, const Vec3& B)
{
	return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X};
}

inline double Length(const Vec3& V) { return std::sqrt(Dot(V, V)); }
inline double Distance(const Vec3& A, const Vec3& B) { return Length(A - B); }

inline Vec3 Normalized(const Vec3& V, const Vec3& Fallback = {0.0, 0.0, 1.0})
{
	const double L = Length(V);
	return L > 1e-12 ? V / L : Fallback;
}

inline Vec3 RejectFrom(const Vec3& V, const Vec3& UnitAxis) { return V - UnitAxis * Dot(V, UnitAxis); }

inline double SmoothStep(double Edge0, double Edge1, double V)
{
	const double T = std::clamp((V - Edge0) / (Edge1 - Edge0), 0.0, 1.0);
	return T * T * (3.0 - 2.0 * T);
}

struct Basis
{
	Vec3 Forward{1.0, 0.0, 0.0};
	Vec3 Right{0.0, 1.0, 0.0};
	Vec3 Up{0.0, 0.0, 1.0};
};
}
