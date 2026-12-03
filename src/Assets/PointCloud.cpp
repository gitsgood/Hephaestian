/**
 * @file PointCloud.cpp
 * @brief Reading tools/LazConverter's JSON, and the origin translation (double precision).
 */
#include "Hephaestian/Assets/PointCloud.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

#include <Vulkanised/Logger.h>

namespace Hephaestian::Assets
{

namespace
{
	constexpr std::array<std::string_view, static_cast<std::size_t>(PointCloudColouring::Count)> c_PointCloudColouringNames{ "height", "intensity" };	///< Indexed by PointCloudColouring
}

std::optional<PointCloudColouring> parsePointCloudColouringName(std::string_view ColouringName)
{
	for (std::size_t CurrentColouringIndex{ 0 }; CurrentColouringIndex < c_PointCloudColouringNames.size(); ++CurrentColouringIndex)
	{
		if (c_PointCloudColouringNames[CurrentColouringIndex] == ColouringName)
		{
			return static_cast<PointCloudColouring>(CurrentColouringIndex);
		}
	}
	return std::nullopt;
}

std::string_view getPointCloudColouringName(PointCloudColouring Colouring)
{
	const std::size_t ColouringIndex = static_cast<std::size_t>(Colouring);
	return ColouringIndex < c_PointCloudColouringNames.size() ? c_PointCloudColouringNames[ColouringIndex] : std::string_view{ "unknown" };
}

std::optional<PointCloudFileContents> readPointCloudFile(const std::filesystem::path& PointCloudFilePath)
{
	PointCloudFileContents ReadPointCloud{};
	std::string PointCloudFileBuffer;
	const glz::error_ctx PointCloudReadError = glz::read_file_json<glz::opts{ .error_on_unknown_keys = false }>(ReadPointCloud, PointCloudFilePath.string(), PointCloudFileBuffer);
	if (PointCloudReadError)
	{
		LOGE("Couldn't read point cloud {}:\n{}", PointCloudFilePath.string(), glz::format_error(PointCloudReadError, PointCloudFileBuffer));
		return std::nullopt;
	}
	if (ReadPointCloud.m_Points.empty())
	{
		LOGE("Point cloud {} has no points.", PointCloudFilePath.string());
		return std::nullopt;
	}
	if (ReadPointCloud.m_PointCount != ReadPointCloud.m_Points.size())
	{
		LOGW("Point cloud {} says it has {} points but holds {}: using the points it holds.", PointCloudFilePath.string(), ReadPointCloud.m_PointCount, ReadPointCloud.m_Points.size());
	}
	return ReadPointCloud;
}

glm::dvec3 choosePointCloudOrigin(const PointCloudFileContents& PointCloud)
{
	glm::dvec3 MinimumCorner{ std::numeric_limits<double>::max() };
	glm::dvec3 MaximumCorner{ std::numeric_limits<double>::lowest() };
	if (PointCloud.m_MinimumCorner.has_value() && PointCloud.m_MaximumCorner.has_value())
	{
		MinimumCorner = { PointCloud.m_MinimumCorner->m_X, PointCloud.m_MinimumCorner->m_Y, PointCloud.m_MinimumCorner->m_Z };
		MaximumCorner = { PointCloud.m_MaximumCorner->m_X, PointCloud.m_MaximumCorner->m_Y, PointCloud.m_MaximumCorner->m_Z };
	}
	else
	{
		for (const PointCloudFilePoint& CurrentPoint : PointCloud.m_Points)
		{
			const glm::dvec3 CurrentPosition{ CurrentPoint.m_X, CurrentPoint.m_Y, CurrentPoint.m_Z };
			MinimumCorner = glm::min(MinimumCorner, CurrentPosition);
			MaximumCorner = glm::max(MaximumCorner, CurrentPosition);
		}
	}

	return { std::floor((MinimumCorner.x + MaximumCorner.x) * 0.5), std::floor((MinimumCorner.y + MaximumCorner.y) * 0.5), std::floor(MinimumCorner.z) };
}

std::optional<PointCloudLocalPoints> loadPointCloudLocalPoints(const std::filesystem::path& PointCloudFilePath)
{
	const std::optional<PointCloudFileContents> PointCloudFile = readPointCloudFile(PointCloudFilePath);	// Logs its own problems
	if (!PointCloudFile.has_value())
	{
		return std::nullopt;
	}

	PointCloudLocalPoints LocalPoints{};
	LocalPoints.m_OriginInFileCoordinates = choosePointCloudOrigin(PointCloudFile.value());
	LocalPoints.m_FileToLocalMatrix = buildPointCloudOriginTranslationMatrix(LocalPoints.m_OriginInFileCoordinates);
	LocalPoints.m_LocalPositions.reserve(PointCloudFile->m_Points.size());
	LocalPoints.m_Intensities.reserve(PointCloudFile->m_Points.size());
	LocalPoints.m_LocalMinimumCorner = glm::dvec3(std::numeric_limits<double>::max());
	LocalPoints.m_LocalMaximumCorner = glm::dvec3(std::numeric_limits<double>::lowest());

	// Every point through T(-origin), still in double: only these small local coordinates are ever turned into floats
	for (const PointCloudFilePoint& CurrentFilePoint : PointCloudFile->m_Points)
	{
		const glm::dvec3 LocalPosition = glm::dvec3(LocalPoints.m_FileToLocalMatrix * glm::dvec4(CurrentFilePoint.m_X, CurrentFilePoint.m_Y, CurrentFilePoint.m_Z, 1.0));
		LocalPoints.m_LocalPositions.push_back(LocalPosition);
		LocalPoints.m_Intensities.push_back(CurrentFilePoint.m_Intensity);
		LocalPoints.m_LocalMinimumCorner = glm::min(LocalPoints.m_LocalMinimumCorner, LocalPosition);
		LocalPoints.m_LocalMaximumCorner = glm::max(LocalPoints.m_LocalMaximumCorner, LocalPosition);
	}
	return LocalPoints;
}

glm::vec3 calculateHeightRampColour(float RelativeHeight)
{
	constexpr glm::vec3 c_LowColour{ 0.05f, 0.25f, 0.05f };
	constexpr glm::vec3 c_MiddleColour{ 0.45f, 0.30f, 0.12f };
	constexpr glm::vec3 c_HighColour{ 0.90f, 0.88f, 0.80f };
	const float ClampedHeight = std::clamp(RelativeHeight, 0.0f, 1.0f);
	return ClampedHeight < 0.5f ? glm::mix(c_LowColour, c_MiddleColour, ClampedHeight * 2.0f) : glm::mix(c_MiddleColour, c_HighColour, (ClampedHeight - 0.5f) * 2.0f);
}

glm::dmat4 buildPointCloudOriginTranslationMatrix(const glm::dvec3& OriginInFileCoordinates)
{
	// [1 0 0 -ox]
	// [0 1 0 -oy]
	// [0 0 1 -oz]
	// [0 0 0  1 ]
	return glm::translate(glm::dmat4(1.0), -OriginInFileCoordinates);
}

}
