/**
 * @file FrictionArea.cpp
 * @brief Task 2.3: which triangles belong to a friction area, and the overlay mesh that marks them.
 */
#include "Hephaestian/BallSimulation/FrictionArea.h"

#include <optional>

#include "Hephaestian/BallSimulation/TerrainSurfaceQuery.h"

namespace Hephaestian::BallSimulation
{

bool isTriangleInFrictionArea(const std::array<glm::dvec3, 3>& Corners, const FrictionArea& Area)
{
	// Centroid (P0 + P1 + P2) / 3, compared in the xy plane (squared, no square root needed)
	const glm::dvec2 CentroidXY = (glm::dvec2(Corners[0]) + glm::dvec2(Corners[1]) + glm::dvec2(Corners[2])) / 3.0;
	const glm::dvec2 FromCentre = CentroidXY - Area.m_CentreXY;
	return glm::dot(FromCentre, FromCentre) <= Area.m_RadiusInMetres * Area.m_RadiusInMetres;
}

FrictionCoefficients selectFrictionCoefficientsForTriangle(const std::array<glm::dvec3, 3>& Corners, const FrictionCoefficients& BaseCoefficients,
	std::span<const FrictionArea> Areas)
{
	// Backwards: the last area in the scene file that holds the triangle wins
	for (auto CurrentArea = Areas.rbegin(); CurrentArea != Areas.rend(); ++CurrentArea)
	{
		if (isTriangleInFrictionArea(Corners, *CurrentArea))
		{
			return CurrentArea->m_Coefficients;
		}
	}
	return BaseCoefficients;
}

FrictionAreaOverlayGeometry buildFrictionAreaOverlayGeometry(const Assets::RegularTerrainGrid& Grid, const FrictionArea& Area,
	const glm::dvec3& EntityLocalPosition, const glm::vec3& Colour)
{
	FrictionAreaOverlayGeometry Overlay{};
	const std::uint32_t TriangleIndexCount = getTerrainTriangleIndexCount(Grid);
	for (std::uint32_t CurrentTriangleIndex{ 0 }; CurrentTriangleIndex < TriangleIndexCount; ++CurrentTriangleIndex)
	{
		const std::optional<std::array<glm::dvec3, 3>> Corners = getTerrainTriangleCorners(Grid, CurrentTriangleIndex);
		if (!Corners.has_value() || !isTriangleInFrictionArea(Corners.value(), Area))
		{
			continue;
		}

		// Lifted along the triangle's own normal (still the same plane, just higher), relative to the area entity
		const glm::dvec3 UnitNormal = calculateTriangleUnitNormal(Corners.value());
		const glm::dvec3 Lift = c_FrictionAreaOverlayLiftInMetres * UnitNormal;
		for (const glm::dvec3& Corner : Corners.value())
		{
			Overlay.m_TriangleIndices.push_back(static_cast<std::uint32_t>(Overlay.m_Vertices.size()));
			Overlay.m_Vertices.push_back({ glm::vec3(Corner + Lift - EntityLocalPosition), Colour, glm::vec2(0.0f), glm::vec3(UnitNormal) });
		}
		++Overlay.m_TriangleCount;
	}
	return Overlay;
}

}
