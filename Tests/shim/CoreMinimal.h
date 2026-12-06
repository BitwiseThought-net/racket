// Minimal stand-in for Unreal's CoreMinimal.h, providing only the types the engine-independent
// sources (RacketSim, DriveAudio) use. It exists so the unit tests build with a plain C++17
// compiler on Windows and Linux, with no Unreal Engine installation. It is NOT used by the game.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

typedef int32_t int32;
#define INDEX_NONE (-1)

struct FVector2D
{
	double X = 0.0, Y = 0.0;
	FVector2D() = default;
	FVector2D(double InX, double InY) : X(InX), Y(InY) {}
	static const FVector2D ZeroVector;

	FVector2D operator+(const FVector2D& O) const { return { X + O.X, Y + O.Y }; }
	FVector2D operator-(const FVector2D& O) const { return { X - O.X, Y - O.Y }; }
	FVector2D operator*(double S) const { return { X * S, Y * S }; }
	FVector2D operator/(double S) const { return { X / S, Y / S }; }
	FVector2D& operator+=(const FVector2D& O) { X += O.X; Y += O.Y; return *this; }
	FVector2D& operator-=(const FVector2D& O) { X -= O.X; Y -= O.Y; return *this; }
	FVector2D& operator*=(double S) { X *= S; Y *= S; return *this; }

	double SizeSquared() const { return X * X + Y * Y; }
	double Size() const { return std::sqrt(SizeSquared()); }
	bool IsZero() const { return X == 0.0 && Y == 0.0; }
	FVector2D GetSafeNormal() const { const double S = Size(); return S > 1e-12 ? *this / S : FVector2D(); }
	static double DotProduct(const FVector2D& A, const FVector2D& B) { return A.X * B.X + A.Y * B.Y; }
	static double DistSquared(const FVector2D& A, const FVector2D& B) { return (A - B).SizeSquared(); }
};
inline const FVector2D FVector2D::ZeroVector{ 0.0, 0.0 };

namespace FMath
{
	template <class T> T Clamp(T V, T Lo, T Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
	template <class T> T Max(T A, T B) { return A > B ? A : B; }
	template <class T> T Min(T A, T B) { return A < B ? A : B; }
	template <class T> T Abs(T A) { return A < 0 ? -A : A; }
	template <class T> T Square(T A) { return A * A; }
	inline double Sqrt(double X) { return std::sqrt(X); }
	inline double Sin(double X) { return std::sin(X); }
	inline double Pow(double A, double B) { return std::pow(A, B); }
	inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }
}

template <class T>
struct TArray : std::vector<T>
{
	void Add(const T& V) { this->push_back(V); }
	int32 Num() const { return static_cast<int32>(this->size()); }
	void Reset() { this->clear(); }
	void Init(const T& V, int32 N) { this->assign(static_cast<size_t>(N), V); }
	template <class P> void Sort(P Pred) { std::sort(this->begin(), this->end(), Pred); }
	void RemoveAt(int32 I) { this->erase(this->begin() + I); }
	void RemoveAtSwap(int32 I) { (*this)[static_cast<size_t>(I)] = this->back(); this->pop_back(); }
};
