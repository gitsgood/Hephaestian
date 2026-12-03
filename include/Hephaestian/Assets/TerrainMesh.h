/**
 * @file TerrainMesh.h
 * @brief Triangulated terrain from a point cloud: the regular grid (lecture notes 11.4) and Delaunay (delaunator-cpp).
 *
 * Everything works in the point cloud's local frame (z up, metres, after T(-origin): see PointCloud.h), in double precision.
 * The meshes are drawn with the same -90 degree rotation around x as the point cloud.
 *
 * REGULAR (notes 11.4, "regular triangulation with smoothing"):
 *  1. the bounding rectangle of the points is divided into square cells of a chosen size,
 *  2. every point goes into the cell it falls in, and each cell's height is the average of its points,
 *  3. each cell's vertex is its MIDPOINT (x, y) at that average height,
 *  4. cells without any point get the average of their filled neighbours, pass after pass, up to a maximum distance; cells
 *     still empty after that (outside the scanned area) are off the terrain,
 *  5. neighbouring midpoints make squares, each split into two triangles along the same diagonal (left out where a corner
 *     is off the terrain).
 *
 * DELAUNAY: every point is a vertex. The (x, y) positions are triangulated by delaunator-cpp (no point inside any triangle's
 * circumcircle), then lifted back to their heights. Triangles with an edge longer than a limit (measured horizontally) are
 * dropped: those are the long slivers along the convex hull and across holes in the data.
 *
 * Both get the same vertex normals: the sum of the cross products of the triangles around each vertex (so bigger triangles
 * count more), normalised.
 */
#ifndef HEPHAESTIAN_TERRAINMESH_H
#define HEPHAESTIAN_TERRAINMESH_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

namespace Hephaestian::Assets
{

/**
 * @brief How a terrain is triangulated. The names are what scene files use ("triangulation": "delaunay").
 */
enum class TerrainTriangulation : int
{
	Regular = 0,	///< "regular": the grid of notes 11.4 (what the ball simulation uses)
	Delaunay,		///< "delaunay": every point is a vertex
	Count			///< How many triangulations there are (not a triangulation)
};

/**
 * @brief Reads a triangulation's scene file name.
 * @param TriangulationName "regular" or "delaunay".
 * @return The triangulation, or std::nullopt for anything else.
 */
[[nodiscard]] std::optional<TerrainTriangulation> parseTerrainTriangulationName(std::string_view TriangulationName);
/**
 * @brief A triangulation's scene file name.
 * @param Triangulation The triangulation.
 * @return "regular" or "delaunay".
 */
[[nodiscard]] std::string_view getTerrainTriangulationName(TerrainTriangulation Triangulation);

/**
 * @brief The regular grid of notes 11.4: one height per cell, at the cell's midpoint.
 *
 * Cell (Column, Row) covers x in [x0 + Column * h, x0 + (Column + 1) * h), y likewise, with (x0, y0) = m_MinimumCorner and
 * h = m_CellSizeInMetres. Kept after the mesh is built: the ball simulation finds its triangle in it.
 */
struct RegularTerrainGrid
{
	glm::dvec2 m_MinimumCorner{ 0.0 };					///< (x0, y0): the corner of cell (0, 0), local frame
	double m_CellSizeInMetres{ 1.0 };					///< h
	std::size_t m_ColumnCount{ 0 };						///< Cells along x
	std::size_t m_RowCount{ 0 };						///< Cells along y
	std::vector<double> m_CellHeights;					///< Per cell, row by row (index = Row * m_ColumnCount + Column)
	std::vector<std::uint32_t> m_PointCountPerCell;		///< How many points each cell's average was made of (0 = filled in)
	std::size_t m_FilledInCellCount{ 0 };				///< Cells that had no point and got their neighbours' average
	std::vector<std::uint8_t> m_IsCellOnTerrain;		///< Per cell: 1 if it has a height (its points, or filled in), 0 if it's off the terrain
	std::size_t m_OffTerrainCellCount{ 0 };				///< Cells too far from any point to be filled in (no triangle touches them)

	/**
	 * @brief Whether a cell is part of the terrain (the ball falls off where it isn't).
	 * @param Column Along x.
	 * @param Row Along y.
	 * @return True if the cell has a height.
	 */
	[[nodiscard]] bool isCellOnTerrain(std::size_t Column, std::size_t Row) const noexcept
	{
		return m_IsCellOnTerrain[Row * m_ColumnCount + Column] != 0;
	}

	/**
	 * @brief Where a cell's vertex is.
	 * @param Column Along x.
	 * @param Row Along y.
	 * @return The cell's midpoint, at the cell's height.
	 */
	[[nodiscard]] glm::dvec3 getCellMidpoint(std::size_t Column, std::size_t Row) const noexcept
	{
		return { m_MinimumCorner.x + (static_cast<double>(Column) + 0.5) * m_CellSizeInMetres,
			m_MinimumCorner.y + (static_cast<double>(Row) + 0.5) * m_CellSizeInMetres,
			m_CellHeights[Row * m_ColumnCount + Column] };
	}
};

/**
 * @brief Vertices and triangles, before they become GPU vertices.
 */
struct TerrainMeshGeometry
{
	std::vector<glm::dvec3> m_VertexPositions;		///< Local frame, z up
	std::vector<std::uint32_t> m_TriangleIndices;	///< Three per triangle, counter-clockwise seen from above (+z)
};

/**
 * @brief A terrain mesh uploaded to the renderer (AssetLibrary::getOrLoadTerrainMesh).
 */
struct LoadedTerrainMesh
{
	std::uint32_t m_ModelIdentifier{ 0 };						///< The renderer's model (lit, drawn as triangles)
	TerrainTriangulation m_Triangulation{ TerrainTriangulation::Regular };	///< How it was triangulated
	std::size_t m_VertexCount{ 0 };								///< Vertices uploaded
	std::size_t m_TriangleCount{ 0 };							///< Triangles uploaded
	std::shared_ptr<const RegularTerrainGrid> m_RegularGrid;	///< The grid (regular only, nullptr for Delaunay): what the ball simulation looks up
};

/**
 * @brief Builds the regular grid of notes 11.4 (steps 1 to 4 above).
 * @param LocalPoints The points, local frame.
 * @param CellSizeInMetres h (clamped to at least 1 cm).
 * @param MaximumFillDistanceInMetres How far into an empty area the neighbour average reaches (one cell per pass). Empty cells
 * further from any point are off the terrain.
 * @return The grid.
 */
[[nodiscard]] RegularTerrainGrid buildRegularTerrainGrid(const std::vector<glm::dvec3>& LocalPoints, double CellSizeInMetres, double MaximumFillDistanceInMetres);

/**
 * @brief Triangulates the grid's midpoints (step 5 above).
 *
 * The midpoint of cell (Column, Row) is vertex Row * ColumnCount + Column. Each square between four neighbouring midpoints
 * is split along its diagonal from (Column, Row) to (Column + 1, Row + 1):
 *  - lower triangle: (C, R), (C + 1, R), (C + 1, R + 1)
 *  - upper triangle: (C, R), (C + 1, R + 1), (C, R + 1)
 * Inside the square, with (u, v) in [0, 1] measured from midpoint (C, R): u >= v is the lower one, u < v the upper one.
 * @param Grid The grid.
 * @return The mesh.
 */
[[nodiscard]] TerrainMeshGeometry buildRegularTriangulation(const RegularTerrainGrid& Grid);

/**
 * @brief Delaunay triangulation of every point (see the file's description).
 * @param LocalPoints The points, local frame.
 * @param MaximumEdgeLengthInMetres Triangles with a longer edge (measured horizontally) are dropped. 0 or less keeps them all.
 * @param[out] OutDroppedTriangleCount How many triangles that dropped.
 * @return The mesh.
 */
[[nodiscard]] TerrainMeshGeometry buildDelaunayTriangulation(const std::vector<glm::dvec3>& LocalPoints, double MaximumEdgeLengthInMetres, std::size_t& OutDroppedTriangleCount);

/**
 * @brief Makes every triangle counter-clockwise seen from above (+z), swapping two corners where needed.
 *
 * The renderer hides back faces: a terrain wound the other way would be invisible from above.
 * @param Geometry The mesh, changed in place.
 */
void makeTerrainTrianglesFaceUp(TerrainMeshGeometry& Geometry);

/**
 * @brief Vertex normals: the sum of the (unnormalised) cross products of every triangle using the vertex, normalised.
 *
 * A cross product's length is twice its triangle's area, so bigger triangles weigh more.
 * @param Geometry The mesh.
 * @return One unit normal per vertex ((0, 0, 1) for a vertex no triangle uses).
 */
[[nodiscard]] std::vector<glm::dvec3> calculateTerrainVertexNormals(const TerrainMeshGeometry& Geometry);

}

#endif // !HEPHAESTIAN_TERRAINMESH_H
