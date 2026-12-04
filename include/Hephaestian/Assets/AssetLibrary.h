/**
 * @file AssetLibrary.h
 * @brief The one place assets are loaded from: models, textures, primitives, sprite sheets and sounds, each loaded once.
 */
#ifndef HEPHAESTIAN_ASSETLIBRARY_H
#define HEPHAESTIAN_ASSETLIBRARY_H

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <Vulkanised/VulkanRenderer.h>

#include "Hephaestian/Assets/ModelImporter.h"
#include "Hephaestian/Assets/PointCloud.h"
#include "Hephaestian/Assets/TerrainMesh.h"
#include "Hephaestian/Core/HashMap.h"
#include "Hephaestian/Assets/SpriteSheet.h"
#include "Hephaestian/Audio/AudioEngine.h"

namespace Hephaestian::Assets
{

/**
 * @brief Shapes the engine can make without any file. The names are what scene files use ("primitive": "cube").
 */
enum class PrimitiveShape : int
{
	Quad = 0,	///< "quad": 1 x 1 m, lying flat on the XZ plane, facing up (+y): a floor tile
	Cube,		///< "cube": 1 x 1 x 1 m, centred on the origin
	Sphere,		///< "sphere": 1 m across (radius 0.5), centred on the origin
	Sprite,		///< "sprite": 1 x 1 m, standing up in the XY plane, facing +z (towards an unrotated camera): what every sprite draws with
	Count		///< How many shapes there are (not a shape)
};

/**
 * @brief Reads a primitive's scene file name.
 * @param PrimitiveShapeName "quad", "cube", "sphere" or "sprite".
 * @return The shape, or std::nullopt for anything else.
 */
[[nodiscard]] std::optional<PrimitiveShape> parsePrimitiveShapeName(std::string_view PrimitiveShapeName);
/**
 * @brief A primitive's scene file name.
 * @param Shape The shape.
 * @return "quad", "cube", "sphere" or "sprite".
 */
[[nodiscard]] std::string_view getPrimitiveShapeName(PrimitiveShape Shape);

/**
 * @brief Every model, texture, primitive, sprite sheet and sound the engine has loaded, each loaded only ONCE no matter
 * how many scenes (or how many times one scene) ask for it.
 *
 * What a new scene no longer uses is let go when it loads (releaseAssetsUnusedByScene).
 *
 * Paths are relative to the assets folder, e.g. "Models/Duck.glb" or "resources/Hephaestos.png": `<exe folder>/assets`,
 * or in Debug builds the repository's assets folder first (see resolveAssetPath).
 */
class AssetLibrary
{
public:
	/**
	 * @brief An empty library.
	 * @param RendererToUploadInto Where models, textures and sprite sheets are uploaded.
	 * @param AudioEngineToLoadInto What sounds are made with.
	 */
	AssetLibrary(Vulkanised::VulkanRenderer& RendererToUploadInto, Audio::AudioEngine& AudioEngineToLoadInto);

	/**
	 * @brief A model file (.gltf, .glb, .obj, .fbx), loaded on first use.
	 * @param ModelRelativePath Relative to the assets folder (see resolveAssetPath).
	 * @return The model, or std::nullopt (and logged) if the file couldn't be loaded.
	 */
	[[nodiscard]] std::optional<ImportedModel> getOrLoadModel(const std::filesystem::path& ModelRelativePath);
	/**
	 * @brief An image, as a texture, loaded on first use.
	 * @param TextureRelativePath Relative to the assets folder (see resolveAssetPath).
	 * @return The renderer's texture identifier, or std::nullopt (and logged) if the file couldn't be loaded.
	 */
	[[nodiscard]] std::optional<std::uint32_t> getOrLoadTexture(const std::filesystem::path& TextureRelativePath);

	/**
	 * @brief A primitive shape as a model, built on first use, then shared.
	 *
	 * Untextured (white), so a texture override gives them their look.
	 * @param Shape The shape.
	 * @return The renderer's model identifier.
	 */
	[[nodiscard]] std::uint32_t getOrCreatePrimitiveModel(PrimitiveShape Shape);

	/**
	 * @brief A point cloud from tools/LazConverter (JSON), loaded on first use, as a model of one mesh whose vertices are
	 * the points (z up, moved to the origin in double precision: see PointCloud.h).
	 *
	 * The colours are part of the vertices, so each colouring of the same file is its own mesh (loaded once each).
	 * @param PointCloudRelativePath Relative to the assets folder (see resolveAssetPath).
	 * @param Colouring What the colours show.
	 * @return The point cloud, or std::nullopt (and logged) if the file couldn't be loaded.
	 */
	[[nodiscard]] std::optional<LoadedPointCloud> getOrLoadPointCloud(const std::filesystem::path& PointCloudRelativePath, PointCloudColouring Colouring = PointCloudColouring::Height);

	/**
	 * @brief A point cloud's terrain, triangulated (see TerrainMesh.h), loaded on first use as a lit model of one mesh.
	 *
	 * Same local frame as getOrLoadPointCloud (same origin, z up), coloured by height with the same ramp, with vertex normals.
	 * Each combination of file, triangulation and settings is its own mesh (built once each).
	 * @param PointCloudRelativePath Relative to the assets folder (see resolveAssetPath).
	 * @param Triangulation Regular grid or Delaunay.
	 * @param CellSizeInMetres The regular grid's cell size (ignored for Delaunay).
	 * @param MaximumEdgeLengthInMetres Delaunay drops triangles with a longer edge (ignored for the regular grid).
	 * @param MaximumFillDistanceInMetres How far the regular grid fills empty cells from their neighbours (ignored for Delaunay).
	 * @return The mesh, or std::nullopt (and logged) if the file couldn't be loaded or nothing could be triangulated.
	 */
	[[nodiscard]] std::optional<LoadedTerrainMesh> getOrLoadTerrainMesh(const std::filesystem::path& PointCloudRelativePath, TerrainTriangulation Triangulation,
		double CellSizeInMetres, double MaximumEdgeLengthInMetres, double MaximumFillDistanceInMetres);

	/**
	 * @brief A model of one mesh made in code (e.g. task 2.3's friction area overlays), uploaded the first time its key is
	 * asked for, then shared.
	 *
	 * The key must describe everything the geometry was made from: the same key always returns the first upload (so
	 * reloading a scene doesn't upload it again, models are never freed: see releaseAssetsUnusedByScene).
	 * Untextured (white), lit, coloured by its vertices.
	 * @param CacheKey Unique description of the geometry.
	 * @param Vertices The vertices.
	 * @param TriangleIndices Three per triangle.
	 * @return The renderer's model identifier.
	 */
	[[nodiscard]] std::uint32_t getOrCreateMeshModel(const std::string& CacheKey, const std::vector<Vulkanised::Vertex>& Vertices, const std::vector<std::uint32_t>& TriangleIndices);

	/**
	 * @brief A sound file (.mp3, .wav, .flac, .ogg), loaded on first use.
	 *
	 * Decoded whole if it's short, streamed while playing if it's long (see AudioEngine). Shared by everything playing it.
	 * @param SoundRelativePath Relative to the assets folder (see resolveAssetPath).
	 * @return The sound, or nullptr (and logged) if it couldn't be loaded.
	 */
	[[nodiscard]] std::shared_ptr<const Audio::SoundAsset> getOrLoadSound(const std::filesystem::path& SoundRelativePath);

	/**
	 * @brief A sprite sheet (sidecar .spritesheet.json, Aseprite JSON export, or a folder holding a sidecar: see
	 * SpriteSheet.h), loaded on first use.
	 *
	 * Its pages are decoded in parallel and uploaded, its frames and clips are ready. Shared by every sprite using it.
	 * @param SpriteSheetRelativePath Relative to the assets folder (see resolveAssetPath).
	 * @return The sheet, or nullptr (and logged) if it couldn't be loaded.
	 */
	[[nodiscard]] std::shared_ptr<const SpriteSheet> getOrLoadSpriteSheet(const std::filesystem::path& SpriteSheetRelativePath);

	/**
	 * @brief Frees what the scene just loaded doesn't use (Scene::loadFromJsonFile calls this once the new scene is
	 * loaded, so assets both scenes use are never reloaded).
	 *
	 * Frees:
	 * - every sprite sheet and sound nothing holds anymore (only this library's cache does: a playing sound is held by
	 *   its voice),
	 * - every texture from getOrLoadTexture that isn't in TextureIdentifiersStillInUse.
	 *
	 * Models (and the textures they brought along) stay for now: their geometry can't be freed yet.
	 * Built for one scene at a time: a second scene sharing this library would lose the textures only it uses.
	 * @param TextureIdentifiersStillInUse The textures in the new scene's asset table.
	 */
	void releaseAssetsUnusedByScene(std::span<const std::uint32_t> TextureIdentifiersStillInUse);

private:
	/**
	 * @brief A point cloud file's local points, read once and shared by every colouring and triangulation made from it.
	 * @param AbsolutePointCloudPath From convertToAbsoluteAssetPath.
	 * @return The points, or nullptr (and logged) if the file couldn't be read.
	 */
	[[nodiscard]] std::shared_ptr<const PointCloudLocalPoints> getOrLoadPointCloudLocalPoints(const std::filesystem::path& AbsolutePointCloudPath);

	Vulkanised::VulkanRenderer& m_Renderer;	///< Where everything is uploaded
	Audio::AudioEngine& m_AudioEngine;		///< What sounds are made with
	ModelImporter m_ModelImporter;			///< Caches models by path itself
	HashMap<std::string, std::uint32_t> m_TextureIdentifiersByAbsolutePath;	///< Textures from getOrLoadTexture
	std::array<std::optional<std::uint32_t>, static_cast<std::size_t>(PrimitiveShape::Count)> m_PrimitiveModelIdentifiers;	///< One per shape, once built
	HashMap<std::string, std::shared_ptr<const SpriteSheet>> m_SpriteSheetsByAbsolutePath;	///< Sprite sheet cache
	HashMap<std::string, std::shared_ptr<Audio::SoundAsset>> m_SoundsByAbsolutePath;		///< Sound cache
	HashMap<std::string, LoadedPointCloud> m_PointCloudsByAbsolutePathAndColouring;		///< Point cloud cache, "<path>|<colouring>" (their geometry stays, like models)
	HashMap<std::string, std::shared_ptr<const PointCloudLocalPoints>> m_PointCloudLocalPointsByAbsolutePath;	///< Each file's points in the local frame (CPU side)
	HashMap<std::string, LoadedTerrainMesh> m_TerrainMeshesByKey;	///< Terrain mesh cache, "<path>|<triangulation>|<cell size>|<edge length>|<fill distance>"
	HashMap<std::string, std::uint32_t> m_CodeMadeModelIdentifiersByKey;	///< getOrCreateMeshModel's cache
};

}

#endif // !HEPHAESTIAN_ASSETLIBRARY_H
