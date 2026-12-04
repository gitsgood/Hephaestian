/**
 * @file BallTrace.cpp
 * @brief Task 2.6: clamped uniform knot vector, knot interval (Listing 7.4), de Boor's algorithm (Algorithm 7.1).
 */
#include "Hephaestian/BallSimulation/BallTrace.h"

#include <algorithm>

namespace Hephaestian::BallSimulation
{

std::vector<double> makeClampedUniformKnotVector(std::size_t ControlPointCount, std::uint32_t Degree)
{
	// n + d + 1 knots: d + 1 zeros, then 1, 2, ..., then d + 1 times n - d
	const std::size_t KnotCount = ControlPointCount + Degree + 1;
	const double LastKnot = static_cast<double>(ControlPointCount) - static_cast<double>(Degree);
	std::vector<double> Knots(KnotCount);
	for (std::size_t KnotIndex{ 0 }; KnotIndex < KnotCount; ++KnotIndex)
	{
		Knots[KnotIndex] = std::clamp(static_cast<double>(KnotIndex) - static_cast<double>(Degree), 0.0, LastKnot);
	}
	return Knots;
}

std::size_t findKnotInterval(std::span<const double> Knots, std::size_t ControlPointCount, std::uint32_t Degree, double Parameter)
{
	// Listing 7.4: start at the last control point's index and walk down until t_mu <= x (never below d)
	std::size_t KnotInterval = ControlPointCount - 1;
	while (Parameter < Knots[KnotInterval] && KnotInterval > Degree)
	{
		--KnotInterval;
	}
	return KnotInterval;
}

glm::dvec3 evaluateBSplineCurve(std::span<const glm::dvec3> ControlPoints, std::span<const double> Knots, std::uint32_t Degree, double Parameter)
{
	const std::size_t KnotInterval = findKnotInterval(Knots, ControlPoints.size(), Degree, Parameter);	// mu

	// Algorithm 7.1: a_{d-j} = c_{mu-j}, the d + 1 control points that are active on [t_mu, t_{mu+1})
	std::vector<glm::dvec3> Blended(Degree + 1);
	for (std::size_t j{ 0 }; j <= Degree; ++j)
	{
		Blended[Degree - j] = ControlPoints[KnotInterval - j];
	}
	// d rounds of blending neighbours, like de Casteljau's algorithm but with the weights w from the knots
	for (std::size_t k{ Degree }; k > 0; --k)
	{
		std::size_t j = KnotInterval - k;
		for (std::size_t i{ 0 }; i < k; ++i)
		{
			++j;
			const double KnotSpan = Knots[j + k] - Knots[j];
			const double Weight = KnotSpan > 0.0 ? (Parameter - Knots[j]) / KnotSpan : 0.0;	// w = (x - t_j) / (t_{j+k} - t_j)
			Blended[i] = Blended[i] * (1.0 - Weight) + Blended[i + 1] * Weight;
		}
	}
	return Blended[0];
}

std::vector<glm::vec3> sampleBSplineCurve(std::span<const glm::dvec3> ControlPoints, std::uint32_t Degree, std::uint32_t PointsPerKnotInterval)
{
	std::vector<glm::vec3> CurvePoints;
	if (ControlPoints.size() < static_cast<std::size_t>(Degree) + 1 || PointsPerKnotInterval == 0)
	{
		return CurvePoints;	// Not enough control points for a curve of this degree yet
	}

	const std::vector<double> Knots = makeClampedUniformKnotVector(ControlPoints.size(), Degree);
	const std::size_t KnotIntervalCount = ControlPoints.size() - Degree;	// The parameter runs from 0 to n - d
	CurvePoints.reserve(KnotIntervalCount * PointsPerKnotInterval + 1);
	for (std::size_t PointIndex{ 0 }; PointIndex <= KnotIntervalCount * PointsPerKnotInterval; ++PointIndex)
	{
		const double Parameter = static_cast<double>(PointIndex) / static_cast<double>(PointsPerKnotInterval);
		CurvePoints.push_back(glm::vec3(evaluateBSplineCurve(ControlPoints, Knots, Degree, Parameter)));
	}
	return CurvePoints;
}

glm::vec3 calculateComplementaryColour(const glm::vec3& Colour)
{
	// Turning the hue by 180 degrees with the same saturation and value (HSV) swaps each channel around the middle of
	// the largest and smallest: c' = max + min - c
	const float LargestChannel = std::max({ Colour.r, Colour.g, Colour.b });
	const float SmallestChannel = std::min({ Colour.r, Colour.g, Colour.b });
	return glm::vec3(LargestChannel + SmallestChannel) - Colour;
}

}
