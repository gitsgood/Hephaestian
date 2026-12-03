/**
 * @file TerrainMesh.cpp
 * @brief The regular grid (notes 11.4), the Delaunay triangulation (delaunator-cpp) and the vertex normals.
 */
#include "Hephaestian/Assets/TerrainMesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

#include <delaunator.hpp>

#include <Vulkanised/Logger.h>

namespace Hephaestian::Assets
{

namespace
{
	constexpr std::array<std::string_view, static_cast<std::size_t>(TerrainTriangulation::Count)> c_TerrainTriangulationNames{ "regular", "delaunay" };	///< Indexed by TerrainTriangulation
}

std::optional<TerrainTriangulation> parseTerrainTriangulationName(std::string_view TriangulationName)
{
	for (std::size_t CurrentTriangulationIndex{ 0 }; CurrentTriangulationIndex < c_TerrainTriangulationNames.size(); ++CurrentTriangulationIndex)
	{
		if (c_TerrainTriangulationNames[CurrentTriangulationIndex] == TriangulationName)
		{
			return static_cast<TerrainTriangulation>(CurrentTriangulationIndex);
		}
	}
	return std::nullopt;
}

std::string_view getTerrainTriangulationName(TerrainTriangulation Triangulation)
{
	const std::size_t TriangulationIndex = static_cast<std::size_t>(Triangulation);
	return TriangulationIndex < c_TerrainTriangulationNames.size() ? c_TerrainTriangulationNames[TriangulationIndex] : std::string_view{ "unknown" };
}

RegularTerrainGrid buildRegularTerrainGrid(const std::vector<glm::dvec3>& LocalPoints, double CellSizeInMetres, double MaximumFillDistanceInMetres)
{
	RegularTerrainGrid Grid{};
	Grid.m_CellSizeInMetres = std::max(CellSizeInMetres, 0.01);
	if (LocalPoints.empty())
	{
		return Grid;
	}

	// 1. The bounding rectangle, cut into square cells (at least one each way)
	glm::dvec2 MinimumCorner{ std::numeric_limits<double>::max() };
	glm::dvec2 MaximumCorner{ std::numeric_limits<double>::lowest() };
	for (const glm::dvec3& CurrentPoint : LocalPoints)
	{
		MinimumCorner = glm::min(MinimumCorner, glm::dvec2(CurrentPoint));
		MaximumCorner = glm::max(MaximumCorner, glm::dvec2(CurrentPoint));
	}
	Grid.m_MinimumCorner = MinimumCorner;
	Grid.m_ColumnCount = std::max<std::size_t>(static_cast<std::size_t>(std::ceil((MaximumCorner.x - MinimumCorner.x) / Grid.m_CellSizeInMetres)), 1);
	Grid.m_RowCount = std::max<std::size_t>(static_cast<std::size_t>(std::ceil((MaximumCorner.y - MinimumCorner.y) / Grid.m_CellSizeInMetres)), 1);
	const std::size_t CellCount = Grid.m_ColumnCount * Grid.m_RowCount;

	// 2. Every point into its cell: the sum of heights and the count, so the average comes out at the end
	std::vector<double> HeightSumPerCell(CellCount, 0.0);
	Grid.m_PointCountPerCell.assign(CellCount, 0);
	for (const glm::dvec3& CurrentPoint : LocalPoints)
	{
		// The points on the maximum edge belong to the last cell, not to one past it
		const std::size_t Column = std::min(static_cast<std::size_t>((CurrentPoint.x - MinimumCorner.x) / Grid.m_CellSizeInMetres), Grid.m_ColumnCount - 1);
		const std::size_t Row = std::min(static_cast<std::size_t>((CurrentPoint.y - MinimumCorner.y) / Grid.m_CellSizeInMetres), Grid.m_RowCount - 1);
		const std::size_t CellIndex = Row * Grid.m_ColumnCount + Column;
		HeightSumPerCell[CellIndex] += CurrentPoint.z;
		++Grid.m_PointCountPerCell[CellIndex];
	}

	// 3. The average height of each cell that has points
	Grid.m_CellHeights.assign(CellCount, 0.0);
	std::vector<bool> IsCellHeightKnown(CellCount, false);
	std::size_t UnknownCellCount{ 0 };
	for (std::size_t CurrentCellIndex{ 0 }; CurrentCellIndex < CellCount; ++CurrentCellIndex)
	{
		if (Grid.m_PointCountPerCell[CurrentCellIndex] > 0)
		{
			Grid.m_CellHeights[CurrentCellIndex] = HeightSumPerCell[CurrentCellIndex] / static_cast<double>(Grid.m_PointCountPerCell[CurrentCellIndex]);
			IsCellHeightKnown[CurrentCellIndex] = true;
		}
		else
		{
			++UnknownCellCount;
		}
	}

	// 4. Empty cells: each pass gives every empty cell touching known cells (8 neighbours) their average. The pass reads only
	//    heights known BEFORE it, so the result doesn't depend on the order the cells are visited in. Holes fill from their
	//    edges inwards, one cell per pass, for at most MaximumFillDistanceInMetres: small gaps close, while the cells far from
	//    any point (outside the scanned area, inside big holes) stay off the terrain and get no triangles.
	const std::size_t MaximumFillPassCount = static_cast<std::size_t>(std::ceil(std::max(MaximumFillDistanceInMetres, 0.0) / Grid.m_CellSizeInMetres));
	std::vector<std::size_t> CellsFilledThisPass;
	std::vector<double> HeightsFilledThisPass;
	for (std::size_t CurrentPass{ 0 }; CurrentPass < MaximumFillPassCount && UnknownCellCount > 0; ++CurrentPass)
	{
		CellsFilledThisPass.clear();
		HeightsFilledThisPass.clear();
		for (std::size_t Row{ 0 }; Row < Grid.m_RowCount; ++Row)
		{
			for (std::size_t Column{ 0 }; Column < Grid.m_ColumnCount; ++Column)
			{
				const std::size_t CellIndex = Row * Grid.m_ColumnCount + Column;
				if (IsCellHeightKnown[CellIndex])
				{
					continue;
				}
				double NeighbourHeightSum{ 0.0 };
				std::size_t KnownNeighbourCount{ 0 };
				for (int RowOffset{ -1 }; RowOffset <= 1; ++RowOffset)
				{
					for (int ColumnOffset{ -1 }; ColumnOffset <= 1; ++ColumnOffset)
					{
						const std::ptrdiff_t NeighbourRow = static_cast<std::ptrdiff_t>(Row) + RowOffset;
						const std::ptrdiff_t NeighbourColumn = static_cast<std::ptrdiff_t>(Column) + ColumnOffset;
						if ((RowOffset == 0 && ColumnOffset == 0) || NeighbourRow < 0 || NeighbourColumn < 0
							|| NeighbourRow >= static_cast<std::ptrdiff_t>(Grid.m_RowCount) || NeighbourColumn >= static_cast<std::ptrdiff_t>(Grid.m_ColumnCount))
						{
							continue;
						}
						const std::size_t NeighbourIndex = static_cast<std::size_t>(NeighbourRow) * Grid.m_ColumnCount + static_cast<std::size_t>(NeighbourColumn);
						if (IsCellHeightKnown[NeighbourIndex])
						{
							NeighbourHeightSum += Grid.m_CellHeights[NeighbourIndex];
							++KnownNeighbourCount;
						}
					}
				}
				if (KnownNeighbourCount > 0)
				{
					CellsFilledThisPass.push_back(CellIndex);
					HeightsFilledThisPass.push_back(NeighbourHeightSum / static_cast<double>(KnownNeighbourCount));
				}
			}
		}

		for (std::size_t CurrentFilledIndex{ 0 }; CurrentFilledIndex < CellsFilledThisPass.size(); ++CurrentFilledIndex)
		{
			Grid.m_CellHeights[CellsFilledThisPass[CurrentFilledIndex]] = HeightsFilledThisPass[CurrentFilledIndex];
			IsCellHeightKnown[CellsFilledThisPass[CurrentFilledIndex]] = true;
		}
		UnknownCellCount -= CellsFilledThisPass.size();
		Grid.m_FilledInCellCount += CellsFilledThisPass.size();
	}

	// 5. What's left is off the terrain. Its height is never used (no triangle touches it): the lowest known height, so the
	//    unused vertices stay inside the mesh's bounds
	Grid.m_IsCellOnTerrain.assign(IsCellHeightKnown.begin(), IsCellHeightKnown.end());
	Grid.m_OffTerrainCellCount = UnknownCellCount;
	double LowestKnownHeight{ std::numeric_limits<double>::max() };
	for (std::size_t CurrentCellIndex{ 0 }; CurrentCellIndex < CellCount; ++CurrentCellIndex)
	{
		if (IsCellHeightKnown[CurrentCellIndex])
		{
			LowestKnownHeight = std::min(LowestKnownHeight, Grid.m_CellHeights[CurrentCellIndex]);
		}
	}
	for (std::size_t CurrentCellIndex{ 0 }; CurrentCellIndex < CellCount; ++CurrentCellIndex)
	{
		if (!IsCellHeightKnown[CurrentCellIndex])
		{
			Grid.m_CellHeights[CurrentCellIndex] = LowestKnownHeight;
		}
	}

	return Grid;
}

TerrainMeshGeometry buildRegularTriangulation(const RegularTerrainGrid& Grid)
{
	TerrainMeshGeometry Geometry{};
	Geometry.m_VertexPositions.reserve(Grid.m_ColumnCount * Grid.m_RowCount);
	for (std::size_t Row{ 0 }; Row < Grid.m_RowCount; ++Row)
	{
		for (std::size_t Column{ 0 }; Column < Grid.m_ColumnCount; ++Column)
		{
			Geometry.m_VertexPositions.push_back(Grid.getCellMidpoint(Column, Row));
		}
	}

	if (Grid.m_ColumnCount < 2 || Grid.m_RowCount < 2)
	{
		return Geometry;	// No square between midpoints
	}

	Geometry.m_TriangleIndices.reserve((Grid.m_ColumnCount - 1) * (Grid.m_RowCount - 1) * 6);
	for (std::size_t Row{ 0 }; Row + 1 < Grid.m_RowCount; ++Row)
	{
		for (std::size_t Column{ 0 }; Column + 1 < Grid.m_ColumnCount; ++Column)
		{
			const std::uint32_t LowerLeft = static_cast<std::uint32_t>(Row * Grid.m_ColumnCount + Column);
			const std::uint32_t LowerRight = LowerLeft + 1;
			const std::uint32_t UpperLeft = LowerLeft + static_cast<std::uint32_t>(Grid.m_ColumnCount);
			const std::uint32_t UpperRight = UpperLeft + 1;
			// Both counter-clockwise seen from above (x right, y up). A triangle with a corner off the terrain is left out.
			const bool IsDiagonalOnTerrain = Grid.m_IsCellOnTerrain[LowerLeft] != 0 && Grid.m_IsCellOnTerrain[UpperRight] != 0;
			if (IsDiagonalOnTerrain && Grid.m_IsCellOnTerrain[LowerRight] != 0)
			{
				Geometry.m_TriangleIndices.insert(Geometry.m_TriangleIndices.end(), { LowerLeft, LowerRight, UpperRight });	// Lower: u >= v
			}
			if (IsDiagonalOnTerrain && Grid.m_IsCellOnTerrain[UpperLeft] != 0)
			{
				Geometry.m_TriangleIndices.insert(Geometry.m_TriangleIndices.end(), { LowerLeft, UpperRight, UpperLeft });	// Upper: u < v
			}
		}
	}
	return Geometry;
}

TerrainMeshGeometry buildDelaunayTriangulation(const std::vector<glm::dvec3>& LocalPoints, double MaximumEdgeLengthInMetres, std::size_t& OutDroppedTriangleCount)
{
	OutDroppedTriangleCount = 0;
	TerrainMeshGeometry Geometry{};
	Geometry.m_VertexPositions = LocalPoints;
	if (LocalPoints.size() < 3)
	{
		return Geometry;
	}

	// delaunator wants x0, y0, x1, y1, ...
	std::vector<double> HorizontalCoordinates;
	HorizontalCoordinates.reserve(LocalPoints.size() * 2);
	for (const glm::dvec3& CurrentPoint : LocalPoints)
	{
		HorizontalCoordinates.push_back(CurrentPoint.x);
		HorizontalCoordinates.push_back(CurrentPoint.y);
	}

	try
	{
		const delaunator::Delaunator Triangulation(HorizontalCoordinates);	// Duplicate (x, y) points are skipped by it: they're left unused

		const double MaximumEdgeLengthSquared = MaximumEdgeLengthInMetres * MaximumEdgeLengthInMetres;
		auto getHorizontalLengthSquared = [&LocalPoints](std::size_t FirstVertex, std::size_t SecondVertex)
		{
			const glm::dvec2 Edge = glm::dvec2(LocalPoints[SecondVertex]) - glm::dvec2(LocalPoints[FirstVertex]);
			return glm::dot(Edge, Edge);
		};

		Geometry.m_TriangleIndices.reserve(Triangulation.triangles.size());
		for (std::size_t CurrentTriangleStart{ 0 }; CurrentTriangleStart + 2 < Triangulation.triangles.size(); CurrentTriangleStart += 3)
		{
			const std::size_t FirstCorner = Triangulation.triangles[CurrentTriangleStart];
			const std::size_t SecondCorner = Triangulation.triangles[CurrentTriangleStart + 1];
			const std::size_t ThirdCorner = Triangulation.triangles[CurrentTriangleStart + 2];
			if (MaximumEdgeLengthInMetres > 0.0 && (getHorizontalLengthSquared(FirstCorner, SecondCorner) > MaximumEdgeLengthSquared
				|| getHorizontalLengthSquared(SecondCorner, ThirdCorner) > MaximumEdgeLengthSquared || getHorizontalLengthSquared(ThirdCorner, FirstCorner) > MaximumEdgeLengthSquared))
			{
				++OutDroppedTriangleCount;
				continue;
			}
			Geometry.m_TriangleIndices.insert(Geometry.m_TriangleIndices.end(),
				{ static_cast<std::uint32_t>(FirstCorner), static_cast<std::uint32_t>(SecondCorner), static_cast<std::uint32_t>(ThirdCorner) });
		}
	}
	catch (const std::exception& TriangulationError)
	{
		LOGE("Delaunay triangulation failed: {}", TriangulationError.what());
		Geometry.m_TriangleIndices.clear();
		return Geometry;
	}

	makeTerrainTrianglesFaceUp(Geometry);	// delaunator's triangles are clockwise with y up
	return Geometry;
}

void makeTerrainTrianglesFaceUp(TerrainMeshGeometry& Geometry)
{
	for (std::size_t CurrentTriangleStart{ 0 }; CurrentTriangleStart + 2 < Geometry.m_TriangleIndices.size(); CurrentTriangleStart += 3)
	{
		const glm::dvec3& FirstCorner = Geometry.m_VertexPositions[Geometry.m_TriangleIndices[CurrentTriangleStart]];
		const glm::dvec3& SecondCorner = Geometry.m_VertexPositions[Geometry.m_TriangleIndices[CurrentTriangleStart + 1]];
		const glm::dvec3& ThirdCorner = Geometry.m_VertexPositions[Geometry.m_TriangleIndices[CurrentTriangleStart + 2]];
		// Only the z component of the cross product matters: is it counter-clockwise in the xy plane?
		const double WindingZ = (SecondCorner.x - FirstCorner.x) * (ThirdCorner.y - FirstCorner.y) - (SecondCorner.y - FirstCorner.y) * (ThirdCorner.x - FirstCorner.x);
		if (WindingZ < 0.0)
		{
			std::swap(Geometry.m_TriangleIndices[CurrentTriangleStart + 1], Geometry.m_TriangleIndices[CurrentTriangleStart + 2]);
		}
	}
}

std::vector<glm::dvec3> calculateTerrainVertexNormals(const TerrainMeshGeometry& Geometry)
{
	std::vector<glm::dvec3> VertexNormals(Geometry.m_VertexPositions.size(), glm::dvec3(0.0));
	for (std::size_t CurrentTriangleStart{ 0 }; CurrentTriangleStart + 2 < Geometry.m_TriangleIndices.size(); CurrentTriangleStart += 3)
	{
		const std::uint32_t FirstCorner = Geometry.m_TriangleIndices[CurrentTriangleStart];
		const std::uint32_t SecondCorner = Geometry.m_TriangleIndices[CurrentTriangleStart + 1];
		const std::uint32_t ThirdCorner = Geometry.m_TriangleIndices[CurrentTriangleStart + 2];
		// (B - A) x (C - A): perpendicular to the triangle, pointing up for a counter-clockwise one, |.| = twice its area
		const glm::dvec3 TriangleNormal = glm::cross(Geometry.m_VertexPositions[SecondCorner] - Geometry.m_VertexPositions[FirstCorner],
			Geometry.m_VertexPositions[ThirdCorner] - Geometry.m_VertexPositions[FirstCorner]);
		VertexNormals[FirstCorner] += TriangleNormal;
		VertexNormals[SecondCorner] += TriangleNormal;
		VertexNormals[ThirdCorner] += TriangleNormal;
	}
	for (glm::dvec3& CurrentNormal : VertexNormals)
	{
		const double NormalLength = glm::length(CurrentNormal);
		CurrentNormal = NormalLength > 0.0 ? CurrentNormal / NormalLength : glm::dvec3(0.0, 0.0, 1.0);
	}
	return VertexNormals;
}

}
