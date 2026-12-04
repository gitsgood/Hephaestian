/**
 * @file TerrainSurfaceQuery.cpp
 * @brief Finding the terrain triangle under a point with barycentric coordinates (notes 9.6 step 1, 9.8.1), and its normal.
 */
#include "Hephaestian/BallSimulation/TerrainSurfaceQuery.h"

#include <cmath>

namespace Hephaestian::BallSimulation
{

namespace
{
	/// How far below 0 a barycentric coordinate may be and still count as inside: a point exactly on an edge must land in
	/// one of the two triangles despite rounding, and both then give the same height.
	constexpr double c_BarycentricTolerance{ 1e-9 };

	/**
	 * @brief The 2D cross product a x b = ax by - ay bx (the z of the 3D cross product of two vectors in the xy plane).
	 * @param FirstVector a.
	 * @param SecondVector b.
	 * @return ax by - ay bx.
	 */
	[[nodiscard]] double calculateCrossProductInXyPlane(const glm::dvec2& FirstVector, const glm::dvec2& SecondVector) noexcept
	{
		return FirstVector.x * SecondVector.y - FirstVector.y * SecondVector.x;
	}

	/**
	 * @brief Fills in a TerrainTriangle for a point if the point is inside it.
	 * @param Corners P0, P1, P2, counter-clockwise from above.
	 * @param TriangleIndex Its index (see TerrainTriangle::m_TriangleIndex).
	 * @param PointXY The point.
	 * @return The triangle, or std::nullopt if the point is outside it.
	 */
	[[nodiscard]] std::optional<TerrainTriangle> tryTriangle(const std::array<glm::dvec3, 3>& Corners, std::uint32_t TriangleIndex, const glm::dvec2& PointXY)
	{
		const std::optional<glm::dvec3> BarycentricCoordinates = calculateBarycentricCoordinatesInXyPlane(PointXY, glm::dvec2(Corners[0]), glm::dvec2(Corners[1]), glm::dvec2(Corners[2]));
		if (!BarycentricCoordinates.has_value() || BarycentricCoordinates->x < -c_BarycentricTolerance || BarycentricCoordinates->y < -c_BarycentricTolerance
			|| BarycentricCoordinates->z < -c_BarycentricTolerance)
		{
			return std::nullopt;
		}

		TerrainTriangle FoundTriangle{};
		FoundTriangle.m_TriangleIndex = TriangleIndex;
		FoundTriangle.m_Corners = Corners;
		FoundTriangle.m_UnitNormal = calculateTriangleUnitNormal(Corners);
		FoundTriangle.m_BarycentricCoordinates = BarycentricCoordinates.value();
		// Height under the point: the corners' heights weighted by the barycentric coordinates
		FoundTriangle.m_SurfaceHeight = BarycentricCoordinates->x * Corners[0].z + BarycentricCoordinates->y * Corners[1].z + BarycentricCoordinates->z * Corners[2].z;
		return FoundTriangle;
	}
}

std::optional<glm::dvec3> calculateBarycentricCoordinatesInXyPlane(const glm::dvec2& PointXY, const glm::dvec2& FirstCorner, const glm::dvec2& SecondCorner, const glm::dvec2& ThirdCorner)
{
	// A = (P1 - P0) x (P2 - P0): twice the triangle's signed area
	const double DoubleTriangleArea = calculateCrossProductInXyPlane(SecondCorner - FirstCorner, ThirdCorner - FirstCorner);
	if (std::abs(DoubleTriangleArea) < 1e-12)
	{
		return std::nullopt;
	}

	// Each coordinate is the area of the sub-triangle the point makes with the OTHER two corners, divided by the whole area
	const glm::dvec2 ToFirstCorner = FirstCorner - PointXY;
	const glm::dvec2 ToSecondCorner = SecondCorner - PointXY;
	const glm::dvec2 ToThirdCorner = ThirdCorner - PointXY;
	return glm::dvec3(calculateCrossProductInXyPlane(ToSecondCorner, ToThirdCorner) / DoubleTriangleArea,
		calculateCrossProductInXyPlane(ToThirdCorner, ToFirstCorner) / DoubleTriangleArea,
		calculateCrossProductInXyPlane(ToFirstCorner, ToSecondCorner) / DoubleTriangleArea);
}

glm::dvec3 calculateTriangleUnitNormal(const std::array<glm::dvec3, 3>& Corners)
{
	// N = v0v1 x v0v2 = (v1 - v0) x (v2 - v0) (notes 9.6 step 2), then |n| = 1 as eq. 9.14 needs
	const glm::dvec3 Normal = glm::cross(Corners[1] - Corners[0], Corners[2] - Corners[0]);
	const double NormalLength = glm::length(Normal);
	return NormalLength > 0.0 ? Normal / NormalLength : glm::dvec3(0.0, 0.0, 1.0);
}

std::optional<TerrainTriangle> findTerrainTriangleUnderPoint(const Assets::RegularTerrainGrid& Grid, const glm::dvec2& PointXY)
{
	if (Grid.m_ColumnCount < 2 || Grid.m_RowCount < 2 || Grid.m_CellHeights.empty())
	{
		return std::nullopt;	// No square between midpoints
	}

	// 1. The square: measured from the first midpoint (x0 + h/2, y0 + h/2), in cells
	const double ColumnPosition = (PointXY.x - Grid.m_MinimumCorner.x) / Grid.m_CellSizeInMetres - 0.5;
	const double RowPosition = (PointXY.y - Grid.m_MinimumCorner.y) / Grid.m_CellSizeInMetres - 0.5;
	const double SquareColumn = std::floor(ColumnPosition);
	const double SquareRow = std::floor(RowPosition);
	if (SquareColumn < 0.0 || SquareRow < 0.0 || SquareColumn >= static_cast<double>(Grid.m_ColumnCount - 1) || SquareRow >= static_cast<double>(Grid.m_RowCount - 1))
	{
		return std::nullopt;	// Outside the midpoints: no triangle there
	}
	const std::size_t Column = static_cast<std::size_t>(SquareColumn);
	const std::size_t Row = static_cast<std::size_t>(SquareRow);

	// No triangle where a corner is off the terrain (the mesh leaves them out too)
	if (!Grid.isCellOnTerrain(Column, Row) || !Grid.isCellOnTerrain(Column + 1, Row + 1))
	{
		return std::nullopt;
	}

	const glm::dvec3 LowerLeft = Grid.getCellMidpoint(Column, Row);
	const glm::dvec3 LowerRight = Grid.getCellMidpoint(Column + 1, Row);
	const glm::dvec3 UpperRight = Grid.getCellMidpoint(Column + 1, Row + 1);
	const glm::dvec3 UpperLeft = Grid.getCellMidpoint(Column, Row + 1);
	const std::uint32_t LowerTriangleIndex = static_cast<std::uint32_t>((Row * (Grid.m_ColumnCount - 1) + Column) * 2);

	// 2. Barycentric coordinates in both triangles of the square: the one where they're all >= 0 holds the point.
	//    (Inside the square, u >= v already says which one, with (u, v) measured from (C, R); the barycentric test is what
	//    the notes use, and it gives the height at the same time.)
	if (Grid.isCellOnTerrain(Column + 1, Row))
	{
		if (std::optional<TerrainTriangle> LowerTriangle = tryTriangle({ LowerLeft, LowerRight, UpperRight }, LowerTriangleIndex, PointXY))
		{
			return LowerTriangle;
		}
	}
	if (Grid.isCellOnTerrain(Column, Row + 1))
	{
		if (std::optional<TerrainTriangle> UpperTriangle = tryTriangle({ LowerLeft, UpperRight, UpperLeft }, LowerTriangleIndex + 1, PointXY))
		{
			return UpperTriangle;
		}
	}
	return std::nullopt;	// In the half of the square whose triangle is off the terrain
}

std::uint32_t getTerrainTriangleIndexCount(const Assets::RegularTerrainGrid& Grid)
{
	if (Grid.m_ColumnCount < 2 || Grid.m_RowCount < 2 || Grid.m_CellHeights.empty())
	{
		return 0;
	}
	return static_cast<std::uint32_t>((Grid.m_ColumnCount - 1) * (Grid.m_RowCount - 1) * 2);
}

std::optional<std::array<glm::dvec3, 3>> getTerrainTriangleCorners(const Assets::RegularTerrainGrid& Grid, std::uint32_t TriangleIndex)
{
	if (TriangleIndex >= getTerrainTriangleIndexCount(Grid))
	{
		return std::nullopt;
	}

	// Undo TriangleIndex = (Row (columns - 1) + Column) 2 (+ 1): the square, then which half
	const std::size_t SquareIndex = TriangleIndex / 2;
	const bool IsUpperTriangle = (TriangleIndex % 2) == 1;
	const std::size_t Column = SquareIndex % (Grid.m_ColumnCount - 1);
	const std::size_t Row = SquareIndex / (Grid.m_ColumnCount - 1);

	// Same rule as findTerrainTriangleUnderPoint and the mesh: every corner on the terrain
	const std::size_t ThirdCornerColumn = IsUpperTriangle ? Column : Column + 1;
	const std::size_t ThirdCornerRow = IsUpperTriangle ? Row + 1 : Row;
	if (!Grid.isCellOnTerrain(Column, Row) || !Grid.isCellOnTerrain(Column + 1, Row + 1) || !Grid.isCellOnTerrain(ThirdCornerColumn, ThirdCornerRow))
	{
		return std::nullopt;
	}

	const glm::dvec3 LowerLeft = Grid.getCellMidpoint(Column, Row);
	const glm::dvec3 UpperRight = Grid.getCellMidpoint(Column + 1, Row + 1);
	if (IsUpperTriangle)
	{
		return std::array<glm::dvec3, 3>{ LowerLeft, UpperRight, Grid.getCellMidpoint(Column, Row + 1) };	// (LL, UR, UL)
	}
	return std::array<glm::dvec3, 3>{ LowerLeft, Grid.getCellMidpoint(Column + 1, Row), UpperRight };		// (LL, LR, UR)
}

double calculateSignedDistanceToTrianglePlane(const glm::dvec3& Point, const TerrainTriangle& Triangle)
{
	// y = (P - P0) . n: the projection of P - P0 onto the unit normal (eq. 9.9), any corner works as P0
	return glm::dot(Point - Triangle.m_Corners[0], Triangle.m_UnitNormal);
}

}
