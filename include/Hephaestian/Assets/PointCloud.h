/**
 * @file PointCloud.h
 * @brief Point clouds converted by tools/LazConverter (its JSON output), and how they're placed in the engine.
 *
 * The file keeps the real UTM coordinates (metres, z up) in double precision. A float only has 24 bits of mantissa, so a
 * northing around 6 700 000 m would snap to 0.5 m steps: the points are moved close to the origin FIRST, in double, by
 * the translation matrix T(-origin), and only then converted to float for the GPU.
 *
 * The vertices stay in the file's z-up frame. Turning them into the engine's y-up frame is the entity's own rotation,
 * -90 degrees around x (scene file: "rotationInDegrees": [-90, 0, 0]), which maps (x, y, z) to (x, z, -y).
 */
#ifndef HEPHAESTIAN_POINTCLOUD_H
#define HEPHAESTIAN_POINTCLOUD_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "glaze/glaze.hpp"

namespace Hephaestian::Assets
{

/**
 * @brief What a point cloud's colours show. The names are what scene files use ("pointCloudColouring": "intensity").
 */
enum class PointCloudColouring : int
{
	Height = 0,	///< "height": low = dark green, middle = brown, high = pale (the relief)
	Intensity,	///< "intensity": dark to white with the laser return's strength (what the ground is made of)
	Count		///< How many colourings there are (not a colouring)
};

/**
 * @brief Reads a colouring's scene file name.
 * @param ColouringName "height" or "intensity".
 * @return The colouring, or std::nullopt for anything else.
 */
[[nodiscard]] std::optional<PointCloudColouring> parsePointCloudColouringName(std::string_view ColouringName);
/**
 * @brief A colouring's scene file name.
 * @param Colouring The colouring.
 * @return "height" or "intensity".
 */
[[nodiscard]] std::string_view getPointCloudColouringName(PointCloudColouring Colouring);

/**
 * @brief One point as tools/LazConverter writes it.
 */
struct PointCloudFilePoint
{
	double m_X{ 0.0 };				///< "x": easting, metres
	double m_Y{ 0.0 };				///< "y": northing, metres
	double m_Z{ 0.0 };				///< "z": height, metres
	double m_Intensity{ 0.0 };		///< "intensity": the laser return's strength, 0 to 1
};

/**
 * @brief A whole file from tools/LazConverter (JSON).
 */
struct PointCloudFileContents
{
	std::uint64_t m_PointCount{ 0 };							///< "point_count"
	std::optional<PointCloudFilePoint> m_MaximumCorner;			///< "maximum_dimensions_point": largest x, y and z
	std::optional<PointCloudFilePoint> m_MinimumCorner;			///< "minimum_dimensions_point": smallest x, y and z
	std::optional<PointCloudFilePoint> m_MeanPoint;				///< "mean_dimensions_point"
	std::vector<PointCloudFilePoint> m_Points;					///< "points"
};

/**
 * @brief A point cloud file's points moved to the local frame (T(-origin), double precision), before anything is uploaded.
 *
 * What the point cloud meshes and the terrain triangulations are all made from (AssetLibrary reads each file once).
 */
struct PointCloudLocalPoints
{
	glm::dvec3 m_OriginInFileCoordinates{ 0.0 };	///< What was subtracted from every point (UTM, metres)
	glm::dmat4 m_FileToLocalMatrix{ 1.0 };			///< T(-origin): file coordinates to local coordinates
	std::vector<glm::dvec3> m_LocalPositions;		///< Every point, local frame (z up, metres)
	std::vector<double> m_Intensities;				///< Every point's intensity (0 to 1), same order
	glm::dvec3 m_LocalMinimumCorner{ 0.0 };			///< Bounding box of the local positions
	glm::dvec3 m_LocalMaximumCorner{ 0.0 };			///< Bounding box of the local positions
};

/**
 * @brief Reads a point cloud file and moves its points to the local frame: p_local = T(-origin) p_file, in double.
 * @param PointCloudFilePath The JSON file (absolute).
 * @return The local points, or std::nullopt (and logged) if the file couldn't be read or has no points.
 */
[[nodiscard]] std::optional<PointCloudLocalPoints> loadPointCloudLocalPoints(const std::filesystem::path& PointCloudFilePath);

/**
 * @brief The height colour ramp: dark green (lowest), brown (middle), pale (highest).
 * @param RelativeHeight 0 at the lowest point, 1 at the highest.
 * @return The colour (linear RGB).
 */
[[nodiscard]] glm::vec3 calculateHeightRampColour(float RelativeHeight);

/**
 * @brief A point cloud uploaded to the renderer, with what it takes to go back to the file's coordinates.
 */
struct LoadedPointCloud
{
	std::uint32_t m_ModelIdentifier{ 0 };			///< The renderer's model (draw it with RenderInstanceFlags::c_DrawAsPoints)
	std::size_t m_PointCount{ 0 };					///< How many points were uploaded
	glm::dvec3 m_OriginInFileCoordinates{ 0.0 };	///< What was subtracted from every point (UTM, metres)
	glm::dmat4 m_FileToLocalMatrix{ 1.0 };			///< T(-origin): file coordinates to the vertices' coordinates
	glm::dvec3 m_LocalMinimumCorner{ 0.0 };			///< Bounding box of the vertices (z up, metres)
	glm::dvec3 m_LocalMaximumCorner{ 0.0 };			///< Bounding box of the vertices (z up, metres)
};

/**
 * @brief Reads a point cloud file from tools/LazConverter.
 * @param PointCloudFilePath The JSON file (absolute).
 * @return Its contents, or std::nullopt (and logged) if it couldn't be read or has no points.
 */
[[nodiscard]] std::optional<PointCloudFileContents> readPointCloudFile(const std::filesystem::path& PointCloudFilePath);

/**
 * @brief Where a point cloud's local origin goes: the middle of its bounding box horizontally, its lowest point
 * vertically, both rounded down to whole metres (so the origin is a round number that's easy to write down in the report).
 * @param PointCloud The file's contents (its minimum and maximum corners, or the points themselves if they're missing).
 * @return The origin, in the file's coordinates.
 */
[[nodiscard]] glm::dvec3 choosePointCloudOrigin(const PointCloudFileContents& PointCloud);

/**
 * @brief The translation matrix that moves the origin to (0, 0, 0): T(-Origin).
 * @param OriginInFileCoordinates The origin.
 * @return The 4x4 matrix, in double precision.
 */
[[nodiscard]] glm::dmat4 buildPointCloudOriginTranslationMatrix(const glm::dvec3& OriginInFileCoordinates);

}

/// @cond GLAZE_META
// The key names tools/LazConverter writes
template <>
struct glz::meta<Hephaestian::Assets::PointCloudFilePoint>
{
	using T = Hephaestian::Assets::PointCloudFilePoint;
	static constexpr auto value = glz::object("x", &T::m_X, "y", &T::m_Y, "z", &T::m_Z, "intensity", &T::m_Intensity);
};

template <>
struct glz::meta<Hephaestian::Assets::PointCloudFileContents>
{
	using T = Hephaestian::Assets::PointCloudFileContents;
	static constexpr auto value = glz::object(
		"point_count", &T::m_PointCount,
		"maximum_dimensions_point", &T::m_MaximumCorner,
		"minimum_dimensions_point", &T::m_MinimumCorner,
		"mean_dimensions_point", &T::m_MeanPoint,
		"points", &T::m_Points);
};
/// @endcond

#endif // !HEPHAESTIAN_POINTCLOUD_H
