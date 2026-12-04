/**
 * @file TerrainSurfaceQuery.h
 * @brief Task 2.1, step 1 of the algorithm in notes 9.6: which triangle of the regular terrain is under a point, found with
 * barycentric coordinates (notes 9.8.1), and step 2: that triangle's normal.
 *
 * Everything is in the terrain's local frame (z up, metres, after T(-origin): see Assets/PointCloud.h), in double precision,
 * which is also the frame of the notes' equations.
 *
 * HOW THE TRIANGLE IS FOUND
 * The regular grid (Assets/TerrainMesh.h) has one vertex per cell, at the cell's midpoint. Four neighbouring midpoints make a
 * square, split along the diagonal from (C, R) to (C + 1, R + 1):
 *  - lower triangle: (C, R), (C + 1, R), (C + 1, R + 1)
 *  - upper triangle: (C, R), (C + 1, R + 1), (C, R + 1)
 *
 *  1. The square under (x, y) is found by division: with (x0, y0) the grid's minimum corner and h the cell size, the first
 *     midpoint is at (x0 + h/2, y0 + h/2), so C = floor((x - x0 - h/2) / h) and R likewise. No search is needed.
 *  2. The barycentric coordinates (l0, l1, l2) of (x, y) are computed for that square's triangles in the xy plane (the
 *     projection of the surface, notes 9.8.1). The point is in the triangle where all three are >= 0, and l0 + l1 + l2 = 1.
 *  3. The surface height under the point is l0 z0 + l1 z1 + l2 z2.
 *
 * Barycentric coordinates in the xy plane, for a point P and a triangle P0, P1, P2 (2D cross product: a x b = ax by - ay bx):
 *     A  = (P1 - P0) x (P2 - P0)      (twice the triangle's signed area, > 0 for a counter-clockwise triangle)
 *     l0 = (P1 - P) x (P2 - P) / A    (the sub-triangle opposite P0)
 *     l1 = (P2 - P) x (P0 - P) / A
 *     l2 = (P0 - P) x (P1 - P) / A
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_TERRAINSURFACEQUERY_H
#define HEPHAESTIAN_BALLSIMULATION_TERRAINSURFACEQUERY_H

#include <array>
#include <cstdint>
#include <optional>

#include <glm/glm.hpp>

#include "Hephaestian/Assets/TerrainMesh.h"

namespace Hephaestian::BallSimulation
{

/**
 * @brief One triangle of the regular terrain, as seen from a point above or below it.
 */
struct TerrainTriangle
{
	std::uint32_t m_TriangleIndex{ 0 };				///< Unique per triangle: (Row * (ColumnCount - 1) + Column) * 2, + 1 for the upper one
	std::array<glm::dvec3, 3> m_Corners{};			///< Counter-clockwise seen from above (the order the mesh uses)
	glm::dvec3 m_UnitNormal{ 0.0, 0.0, 1.0 };		///< n = (P1 - P0) x (P2 - P0) / |...| (notes 9.6 step 2), pointing up
	glm::dvec3 m_BarycentricCoordinates{ 0.0 };		///< (l0, l1, l2) of the queried point, all >= 0, sum 1
	double m_SurfaceHeight{ 0.0 };					///< l0 z0 + l1 z1 + l2 z2: the surface's z under the queried point
};

/**
 * @brief Barycentric coordinates of a point in a triangle, in the xy plane (see the file's description).
 * @param PointXY The point (only x and y are used).
 * @param FirstCorner P0 (only x and y are used).
 * @param SecondCorner P1.
 * @param ThirdCorner P2.
 * @return (l0, l1, l2), or std::nullopt for a degenerate triangle (zero area in the xy plane).
 */
[[nodiscard]] std::optional<glm::dvec3> calculateBarycentricCoordinatesInXyPlane(const glm::dvec2& PointXY, const glm::dvec2& FirstCorner,
	const glm::dvec2& SecondCorner, const glm::dvec2& ThirdCorner);

/**
 * @brief The unit normal of a triangle: n = (P1 - P0) x (P2 - P0), normalised (notes 9.6, step 2).
 * @param Corners P0, P1, P2, counter-clockwise seen from above.
 * @return The unit normal (pointing up for a counter-clockwise triangle).
 */
[[nodiscard]] glm::dvec3 calculateTriangleUnitNormal(const std::array<glm::dvec3, 3>& Corners);

/**
 * @brief Which terrain triangle is under (x, y) (notes 9.6 step 1 and 9.8.1).
 * @param Grid The regular terrain.
 * @param PointXY The point, local frame (only x and y matter: the surface is searched in its projection).
 * @return The triangle, or std::nullopt when the point isn't over the terrain: outside the grid's midpoints, or over a
 * triangle with a corner off the terrain (Assets::RegularTerrainGrid::isCellOnTerrain), which isn't drawn either.
 */
[[nodiscard]] std::optional<TerrainTriangle> findTerrainTriangleUnderPoint(const Assets::RegularTerrainGrid& Grid, const glm::dvec2& PointXY);

/**
 * @brief How many triangle indices the grid has: two per square between midpoints, (columns - 1) (rows - 1) 2. Some of them
 * have no triangle (a corner off the terrain): see getTerrainTriangleCorners.
 * @param Grid The regular terrain.
 * @return The count (0 for a grid smaller than 2 x 2).
 */
[[nodiscard]] std::uint32_t getTerrainTriangleIndexCount(const Assets::RegularTerrainGrid& Grid);

/**
 * @brief A triangle's corners by its index (the same numbering as TerrainTriangle::m_TriangleIndex, task 2.3 walks every
 * triangle with it to find the ones in a friction area).
 * @param Grid The regular terrain.
 * @param TriangleIndex (Row (columns - 1) + Column) 2, + 1 for the square's upper triangle.
 * @return The corners, counter-clockwise seen from above, or std::nullopt if the index is out of range or the triangle has
 * a corner off the terrain (no triangle there).
 */
[[nodiscard]] std::optional<std::array<glm::dvec3, 3>> getTerrainTriangleCorners(const Assets::RegularTerrainGrid& Grid, std::uint32_t TriangleIndex);

/**
 * @brief The signed distance from a point to a triangle's plane, along its normal: y = (P - P0) . n (notes 9.7.2, eq. 9.9).
 * @param Point The point (e.g. the ball's centre).
 * @param Triangle The triangle.
 * @return Positive above the plane, negative below.
 */
[[nodiscard]] double calculateSignedDistanceToTrianglePlane(const glm::dvec3& Point, const TerrainTriangle& Triangle);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_TERRAINSURFACEQUERY_H
