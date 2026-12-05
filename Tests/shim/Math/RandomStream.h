// Stand-in for Unreal's FRandomStream (deterministic per seed).
#pragma once
#include <random>

struct FRandomStream
{
	std::mt19937 Gen;
	void Initialize(int32_t Seed) { Gen.seed(static_cast<uint32_t>(Seed)); }
	double FRand() { return std::uniform_real_distribution<double>(0.0, 1.0)(Gen); }
};
