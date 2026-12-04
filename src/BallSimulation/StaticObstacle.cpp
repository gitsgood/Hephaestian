/**
 * @file StaticObstacle.cpp
 * @brief Task 2.4: ball-obstacle collision detection (closest point of an upright box) and response (eq. 9.18).
 */
#include "Hephaestian/BallSimulation/StaticObstacle.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "Hephaestian/BallSimulation/TerrainSurfaceQuery.h"

namespace Hephaestian::BallSimulation
{

namespace
{
	/**
	 * @brief A world xy vector in the box's own frame: turned by -angle around z.
	 * @param WorldVector The vector.
	 * @param AngleInRadians The box's angle.
	 * @return The vector in the box's frame.
	 */
	[[nodiscard]] glm::dvec2 rotateIntoObstacleFrame(const glm::dvec2& WorldVector, double AngleInRadians)
	{
		const double Cosine = std::cos(AngleInRadians);
		const double Sine = std::sin(AngleInRadians);
		return { Cosine * WorldVector.x + Sine * WorldVector.y, -Sine * WorldVector.x + Cosine * WorldVector.y };
	}

	/**
	 * @brief A vector of the box's frame back in world xy: turned by +angle around z.
	 * @param ObstacleVector The vector.
	 * @param AngleInRadians The box's angle.
	 * @return The vector in the world (terrain's local) frame.
	 */
	[[nodiscard]] glm::dvec2 rotateOutOfObstacleFrame(const glm::dvec2& ObstacleVector, double AngleInRadians)
	{
		const double Cosine = std::cos(AngleInRadians);
		const double Sine = std::sin(AngleInRadians);
		return { Cosine * ObstacleVector.x - Sine * ObstacleVector.y, Sine * ObstacleVector.x + Cosine * ObstacleVector.y };
	}
}

std::optional<ObstacleContact> detectObstacleContact(const glm::dvec3& CentrePosition, double RadiusInMetres, const StaticObstacle& Obstacle)
{
	// 1. The centre in the box's frame, 2. the box's closest point (clamped per axis), 3. their distance
	const glm::dvec2 CentreInObstacleFrame = rotateIntoObstacleFrame(glm::dvec2(CentrePosition) - Obstacle.m_CentreXY, Obstacle.m_AngleAroundVerticalInRadians);
	const glm::dvec2 ClosestPointOfBox = glm::clamp(CentreInObstacleFrame, -Obstacle.m_HalfSizeXY, Obstacle.m_HalfSizeXY);
	const glm::dvec2 FromBoxToCentre = CentreInObstacleFrame - ClosestPointOfBox;
	const double DistanceToBox = glm::length(FromBoxToCentre);
	if (DistanceToBox > RadiusInMetres)
	{
		return std::nullopt;
	}

	ObstacleContact Contact{};
	if (DistanceToBox > 0.0)
	{
		// Outside the box: n = d / |d| (a wall's normal in front of a wall, from the corner beside a corner)
		Contact.m_HorizontalUnitNormal = glm::dvec3(rotateOutOfObstacleFrame(FromBoxToCentre / DistanceToBox, Obstacle.m_AngleAroundVerticalInRadians), 0.0);
		Contact.m_DistanceToBox = DistanceToBox;
		return Contact;
	}

	// The centre is inside the box (only if something put it there): out through the nearest wall, y = minus the depth
	const double DepthToXWall = Obstacle.m_HalfSizeXY.x - std::abs(CentreInObstacleFrame.x);
	const double DepthToYWall = Obstacle.m_HalfSizeXY.y - std::abs(CentreInObstacleFrame.y);
	const glm::dvec2 OutwardInObstacleFrame = DepthToXWall <= DepthToYWall ? glm::dvec2(CentreInObstacleFrame.x >= 0.0 ? 1.0 : -1.0, 0.0)
		: glm::dvec2(0.0, CentreInObstacleFrame.y >= 0.0 ? 1.0 : -1.0);
	Contact.m_HorizontalUnitNormal = glm::dvec3(rotateOutOfObstacleFrame(OutwardInObstacleFrame, Obstacle.m_AngleAroundVerticalInRadians), 0.0);
	Contact.m_DistanceToBox = -std::min(DepthToXWall, DepthToYWall);
	return Contact;
}

glm::dvec3 projectWallNormalIntoTrianglePlane(const glm::dvec3& HorizontalUnitNormal, const glm::dvec3& TriangleUnitNormal)
{
	// n - (n . m) m: n with its part along m removed (projection, eq. 9.9), then normalised
	const glm::dvec3 InPlaneNormal = HorizontalUnitNormal - glm::dot(HorizontalUnitNormal, TriangleUnitNormal) * TriangleUnitNormal;
	const double InPlaneNormalLength = glm::length(InPlaneNormal);
	return InPlaneNormalLength > 1e-12 ? InPlaneNormal / InPlaneNormalLength : HorizontalUnitNormal;
}

bool respondToObstacleContact(glm::dvec3& CentrePosition, glm::dvec3& Velocity, double RadiusInMetres, const ObstacleContact& Contact, const glm::dvec3& TriangleUnitNormal)
{
	const glm::dvec3 WallNormalInPlane = projectWallNormalIntoTrianglePlane(Contact.m_HorizontalUnitNormal, TriangleUnitNormal);

	// Velocity: reflected (eq. 9.18) only if it points into the wall
	const bool IsMovingIntoWall = glm::dot(Velocity, WallNormalInPlane) < 0.0;
	if (IsMovingIntoWall)
	{
		Velocity -= 2.0 * glm::dot(Velocity, WallNormalInPlane) * WallNormalInPlane;
	}

	// Position: (r - y) further away horizontally, moving along the plane (n_p . n is n_p's horizontal part, > 0)
	const double HorizontalPartOfInPlaneNormal = glm::dot(WallNormalInPlane, Contact.m_HorizontalUnitNormal);
	if (HorizontalPartOfInPlaneNormal > 1e-12)
	{
		CentrePosition += (RadiusInMetres - Contact.m_DistanceToBox) / HorizontalPartOfInPlaneNormal * WallNormalInPlane;
	}
	return IsMovingIntoWall;
}

std::optional<glm::dvec2> findTerrainHeightRangeUnderObstacle(const Assets::RegularTerrainGrid& Grid, const StaticObstacle& Obstacle)
{
	double LowestHeight = std::numeric_limits<double>::max();
	double HighestHeight = std::numeric_limits<double>::lowest();
	const auto includeHeight = [&LowestHeight, &HighestHeight](double Height)
	{
		LowestHeight = std::min(LowestHeight, Height);
		HighestHeight = std::max(HighestHeight, Height);
	};

	// The surface under the centre and the four corners
	const std::array<glm::dvec2, 5> FootprintPointsInObstacleFrame{ glm::dvec2(0.0), Obstacle.m_HalfSizeXY, -Obstacle.m_HalfSizeXY,
		glm::dvec2(Obstacle.m_HalfSizeXY.x, -Obstacle.m_HalfSizeXY.y), glm::dvec2(-Obstacle.m_HalfSizeXY.x, Obstacle.m_HalfSizeXY.y) };
	for (const glm::dvec2& FootprintPoint : FootprintPointsInObstacleFrame)
	{
		const glm::dvec2 WorldPoint = Obstacle.m_CentreXY + rotateOutOfObstacleFrame(FootprintPoint, Obstacle.m_AngleAroundVerticalInRadians);
		if (const std::optional<TerrainTriangle> TriangleUnderPoint = findTerrainTriangleUnderPoint(Grid, WorldPoint))
		{
			includeHeight(TriangleUnderPoint->m_SurfaceHeight);
		}
	}

	// Every grid vertex (cell midpoint) inside the footprint: the terrain's bumps between the corners
	for (std::size_t Row{ 0 }; Row < Grid.m_RowCount; ++Row)
	{
		for (std::size_t Column{ 0 }; Column < Grid.m_ColumnCount; ++Column)
		{
			if (!Grid.isCellOnTerrain(Column, Row))
			{
				continue;
			}
			const glm::dvec3 Midpoint = Grid.getCellMidpoint(Column, Row);
			const glm::dvec2 MidpointInObstacleFrame = rotateIntoObstacleFrame(glm::dvec2(Midpoint) - Obstacle.m_CentreXY, Obstacle.m_AngleAroundVerticalInRadians);
			if (std::abs(MidpointInObstacleFrame.x) <= Obstacle.m_HalfSizeXY.x && std::abs(MidpointInObstacleFrame.y) <= Obstacle.m_HalfSizeXY.y)
			{
				includeHeight(Midpoint.z);
			}
		}
	}

	if (LowestHeight > HighestHeight)
	{
		return std::nullopt;
	}
	return glm::dvec2(LowestHeight, HighestHeight);
}

}
