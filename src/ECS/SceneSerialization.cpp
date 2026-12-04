/**
 * @file SceneSerialization.cpp
 * @brief Scene <-> scene file (the .scene.json files in assets/Scenes): loading, saving, and the environment overrides. The rest of
 * Scene lives in Scene.cpp.
 */
#include "Hephaestian/ECS/Scene.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <utility>

#include <glm/gtc/quaternion.hpp>

#include <Vulkanised/Logger.h>
#include <Vulkanised/utils/FileUtils.h>

#include "Hephaestian/Assets/AssetLibrary.h"
#include "Hephaestian/BallSimulation/FrictionArea.h"
#include "Hephaestian/BallSimulation/RollingBallSimulation.h"
#include "Hephaestian/Core/HashMap.h"
#include "Hephaestian/ECS/Components.h"
#include "Hephaestian/ECS/Systems/SpriteSystems.h"
#include "Hephaestian/Settings/HephaestianSettings.h"

namespace Hephaestian
{

namespace
{
	/**
	 * @brief A scene file's [x, y, z] as a vector.
	 * @param ArrayToConvert The three numbers.
	 * @return The vector.
	 */
	[[nodiscard]] glm::vec3 convertArrayToVector(const std::array<float, 3>& ArrayToConvert) noexcept
	{
		return { ArrayToConvert[0], ArrayToConvert[1], ArrayToConvert[2] };
	}

	/**
	 * @brief Rounds a number for writing into a scene file.
	 *
	 * 4 decimals are plenty for a hand-editable file, and they keep rounding noise like 44.99999 or -0.0000001 out of it.
	 * @param ValueToRound The number.
	 * @return It rounded to 4 decimals (never -0).
	 */
	[[nodiscard]] float roundForSceneFile(float ValueToRound) noexcept
	{
		const float RoundedValue = std::round(ValueToRound * 10000.0f) / 10000.0f;
		return RoundedValue == 0.0f ? 0.0f : RoundedValue;	// No "-0"
	}

	/**
	 * @brief A vector as a scene file's [x, y, z], rounded (see roundForSceneFile).
	 * @param VectorToConvert The vector.
	 * @return The three rounded numbers.
	 */
	[[nodiscard]] std::array<float, 3> convertVectorToArrayForSceneFile(const glm::vec3& VectorToConvert) noexcept
	{
		return { roundForSceneFile(VectorToConvert.x), roundForSceneFile(VectorToConvert.y), roundForSceneFile(VectorToConvert.z) };
	}

	/// Billboard modes as scene files spell them
	constexpr std::array<std::pair<std::string_view, Components::SpriteBillboardMode>, 3> c_SpriteBillboardModeNames{ {
		{ "none", Components::SpriteBillboardMode::None },
		{ "faceCamera", Components::SpriteBillboardMode::FaceCamera },
		{ "faceCameraUpright", Components::SpriteBillboardMode::FaceCameraUpright } } };

	/**
	 * @brief Reads a sprite's "billboard".
	 * @param BillboardModeName "none", "faceCamera" or "faceCameraUpright".
	 * @return The mode, or std::nullopt for anything else.
	 */
	[[nodiscard]] std::optional<Components::SpriteBillboardMode> parseSpriteBillboardModeName(std::string_view BillboardModeName) noexcept
	{
		for (const auto& [CurrentName, CurrentMode] : c_SpriteBillboardModeNames)
		{
			if (CurrentName == BillboardModeName) { return CurrentMode; }
		}
		return std::nullopt;
	}

	/**
	 * @brief Reads an audio block's "falloff".
	 * @param FalloffName "inverse" or "linear".
	 * @return The falloff, or std::nullopt for anything else.
	 */
	[[nodiscard]] std::optional<Audio::DistanceFalloff> parseDistanceFalloffName(std::string_view FalloffName) noexcept
	{
		if (FalloffName == "inverse") { return Audio::DistanceFalloff::Inverse; }
		if (FalloffName == "linear") { return Audio::DistanceFalloff::Linear; }
		return std::nullopt;
	}

	/**
	 * @brief A falloff as scene files spell it.
	 * @param Falloff The falloff.
	 * @return "inverse" or "linear".
	 */
	[[nodiscard]] std::string_view getDistanceFalloffName(Audio::DistanceFalloff Falloff) noexcept
	{
		return Falloff == Audio::DistanceFalloff::Linear ? "linear" : "inverse";
	}

	/**
	 * @brief A billboard mode as scene files spell it.
	 * @param BillboardMode The mode.
	 * @return "none", "faceCamera" or "faceCameraUpright".
	 */
	[[nodiscard]] std::string_view getSpriteBillboardModeName(Components::SpriteBillboardMode BillboardMode) noexcept
	{
		for (const auto& [CurrentName, CurrentMode] : c_SpriteBillboardModeNames)
		{
			if (CurrentMode == BillboardMode) { return CurrentName; }
		}
		return "none";
	}

	/**
	 * @brief Reads a "staticFriction" / "kineticFriction" pair (task 2.3): negatives become 0, and a kinetic coefficient
	 * above the static one is kept but warned about (real materials have mu_k < mu_s, OpenStax University Physics Vol. 1, 6.2).
	 * @param StaticCoefficient mu_s as written.
	 * @param KineticCoefficient mu_k as written.
	 * @param SceneFilePath For the warnings.
	 * @param SceneIdentifier For the warnings.
	 * @return The coefficients.
	 */
	[[nodiscard]] BallSimulation::FrictionCoefficients readFrictionCoefficients(double StaticCoefficient, double KineticCoefficient,
		const std::filesystem::path& SceneFilePath, std::string_view SceneIdentifier)
	{
		if (StaticCoefficient < 0.0 || KineticCoefficient < 0.0)
		{
			LOGW("Scene {}: entity '{}' has a negative friction coefficient, using 0 instead.", SceneFilePath.filename().string(), SceneIdentifier);
		}
		const BallSimulation::FrictionCoefficients Coefficients{ std::max(StaticCoefficient, 0.0), std::max(KineticCoefficient, 0.0) };
		if (Coefficients.m_KineticCoefficient > Coefficients.m_StaticCoefficient)
		{
			LOGW("Scene {}: entity '{}' has kineticFriction {} above staticFriction {} (real surfaces have kinetic < static).", SceneFilePath.filename().string(),
				SceneIdentifier, Coefficients.m_KineticCoefficient, Coefficients.m_StaticCoefficient);
		}
		return Coefficients;
	}
}

void Scene::clear()
{
	m_Registry.clear();
	m_ActiveCameraEntity = entt::null;
	m_HasWarnedAboutMissingActiveCamera = false;
	m_LoadedSceneFilePath.clear();
	m_SceneAssetTable = {};
	m_EnvironmentOverrides = {};
	m_RollingBallSimulation.reset();
}

bool Scene::loadFromJsonFile(const std::filesystem::path& SceneFilePath, Assets::AssetLibrary& AssetLibraryToLoadFrom)
{
	// 0. READ THE FILE. If this fails nothing has been touched yet, so the current scene simply stays.
	SceneFile::SceneFileContents LoadedSceneFile{};
	std::string SceneFileBuffer;
	const glz::error_ctx SceneFileReadError = glz::read_file_json<glz::opts{ .error_on_unknown_keys = false }>(LoadedSceneFile, SceneFilePath.string(), SceneFileBuffer);
	if (SceneFileReadError)
	{
		LOGE("Couldn't load scene {}:\n{}", SceneFilePath.string(), glz::format_error(SceneFileReadError, SceneFileBuffer));
		return false;
	}

	clear();
	m_LoadedSceneFilePath = SceneFilePath;
	m_SceneAssetTable = LoadedSceneFile.m_Assets;
	m_EnvironmentOverrides = { LoadedSceneFile.m_ClearColour, LoadedSceneFile.m_LightWorldPosition, LoadedSceneFile.m_LightColour, LoadedSceneFile.m_AudioVolume, LoadedSceneFile.m_CameraControlScheme };

	// 1. ASSETS: load (or reuse) everything in the asset table once, before any entity needs it
	HashMap<std::string, std::uint32_t> ModelIdentifiersByAssetName;
	for (const auto& [ModelAssetName, ModelRelativePath] : m_SceneAssetTable.m_ModelPathsByName)
	{
		if (const std::optional<Assets::ImportedModel> LoadedModel = AssetLibraryToLoadFrom.getOrLoadModel(ModelRelativePath))
		{
			ModelIdentifiersByAssetName.emplace(ModelAssetName, LoadedModel->m_ModelIdentifier);
		}
		else
		{
			LOGW("Scene {}: model '{}' ({}) couldn't be loaded, entities using it won't be drawn.", SceneFilePath.filename().string(), ModelAssetName, ModelRelativePath);
		}
	}
	HashMap<std::string, std::uint32_t> TextureIdentifiersByAssetName;
	for (const auto& [TextureAssetName, TextureRelativePath] : m_SceneAssetTable.m_TexturePathsByName)
	{
		if (const std::optional<std::uint32_t> LoadedTexture = AssetLibraryToLoadFrom.getOrLoadTexture(TextureRelativePath))
		{
			TextureIdentifiersByAssetName.emplace(TextureAssetName, LoadedTexture.value());
		}
		else
		{
			LOGW("Scene {}: texture '{}' ({}) couldn't be loaded, entities using it keep their own textures.", SceneFilePath.filename().string(), TextureAssetName, TextureRelativePath);
		}
	}
	HashMap<std::string, std::shared_ptr<const Assets::SpriteSheet>> SpriteSheetsByAssetName;
	for (const auto& [SpriteSheetAssetName, SpriteSheetRelativePath] : m_SceneAssetTable.m_SpriteSheetPathsByName)
	{
		if (std::shared_ptr<const Assets::SpriteSheet> LoadedSpriteSheet = AssetLibraryToLoadFrom.getOrLoadSpriteSheet(SpriteSheetRelativePath))
		{
			SpriteSheetsByAssetName.emplace(SpriteSheetAssetName, std::move(LoadedSpriteSheet));
		}
		else
		{
			LOGW("Scene {}: sprite sheet '{}' ({}) couldn't be loaded, sprites using it won't be drawn.", SceneFilePath.filename().string(), SpriteSheetAssetName, SpriteSheetRelativePath);
		}
	}
	HashMap<std::string, std::shared_ptr<const Audio::SoundAsset>> SoundsByAssetName;
	for (const auto& [SoundAssetName, SoundRelativePath] : m_SceneAssetTable.m_SoundPathsByName)
	{
		if (std::shared_ptr<const Audio::SoundAsset> LoadedSound = AssetLibraryToLoadFrom.getOrLoadSound(SoundRelativePath))
		{
			SoundsByAssetName.emplace(SoundAssetName, std::move(LoadedSound));
		}
		else
		{
			LOGW("Scene {}: sound '{}' ({}) couldn't be loaded, sources using it stay silent.", SceneFilePath.filename().string(), SoundAssetName, SoundRelativePath);
		}
	}

	// (Point clouds are loaded by the entities using them: each entity picks its colouring, and every colouring is its own mesh)

	// 2. ENTITIES: every entity and its components. Parents come after, so the file can list entities in any order.
	HashMap<std::string, entt::entity> EntitiesBySceneIdentifier;
	for (std::size_t CurrentEntityIndex{ 0 }; CurrentEntityIndex < LoadedSceneFile.m_Entities.size(); ++CurrentEntityIndex)
	{
		const SceneFile::SceneFileEntity& EntityDescription = LoadedSceneFile.m_Entities[CurrentEntityIndex];

		std::string SceneIdentifier = EntityDescription.m_SceneIdentifier.empty() ? "Entity " + std::to_string(CurrentEntityIndex + 1) : EntityDescription.m_SceneIdentifier;
		if (EntitiesBySceneIdentifier.contains(SceneIdentifier))
		{
			LOGW("Scene {}: two entities share the id '{}', skipping the second one.", SceneFilePath.filename().string(), SceneIdentifier);
			continue;
		}

		const entt::entity NewEntity = createEntity(EntityDescription.m_DisplayName.value_or(SceneIdentifier));
		EntitiesBySceneIdentifier.emplace(SceneIdentifier, NewEntity);

		auto& NewEntityTransform = m_Registry.get<Components::TransformComponent>(NewEntity);
		NewEntityTransform.m_LocalPosition = convertArrayToVector(EntityDescription.m_Position);
		NewEntityTransform.m_LocalRotation = glm::quat(glm::radians(convertArrayToVector(EntityDescription.m_RotationInDegrees)));
		NewEntityTransform.m_LocalScale = convertArrayToVector(EntityDescription.m_Scale);

		Components::SceneSerializationComponent& SerializationRecord = m_Registry.emplace<Components::SceneSerializationComponent>(NewEntity);
		SerializationRecord.m_SceneIdentifier = SceneIdentifier;

		// What it draws: a model from the asset table, a primitive, or a point cloud from the asset table
		std::optional<std::uint32_t> DrawnModelIdentifier;
		std::uint32_t DrawnModelRenderFlags{ 0 };
		if (EntityDescription.m_ModelAssetName.has_value())
		{
			SerializationRecord.m_ModelAssetName = EntityDescription.m_ModelAssetName.value();
			if (const auto FoundModel = ModelIdentifiersByAssetName.find(SerializationRecord.m_ModelAssetName); FoundModel != ModelIdentifiersByAssetName.end())
			{
				DrawnModelIdentifier = FoundModel->second;
			}
			else if (!m_SceneAssetTable.m_ModelPathsByName.contains(SerializationRecord.m_ModelAssetName))
			{
				LOGW("Scene {}: entity '{}' uses model '{}', which isn't in the asset table.", SceneFilePath.filename().string(), SceneIdentifier, SerializationRecord.m_ModelAssetName);
			}
		}
		else if (EntityDescription.m_PrimitiveShapeName.has_value())
		{
			SerializationRecord.m_PrimitiveShapeName = EntityDescription.m_PrimitiveShapeName.value();
			if (const std::optional<Assets::PrimitiveShape> PrimitiveShape = Assets::parsePrimitiveShapeName(SerializationRecord.m_PrimitiveShapeName))
			{
				DrawnModelIdentifier = AssetLibraryToLoadFrom.getOrCreatePrimitiveModel(PrimitiveShape.value());
			}
			else
			{
				LOGW("Scene {}: entity '{}' asks for an unknown primitive '{}' (quad, cube or sphere).", SceneFilePath.filename().string(), SceneIdentifier, SerializationRecord.m_PrimitiveShapeName);
			}
		}
		else if (EntityDescription.m_PointCloudAssetName.has_value())
		{
			SerializationRecord.m_PointCloudAssetName = EntityDescription.m_PointCloudAssetName.value();
			SerializationRecord.m_PointCloudColouringName = EntityDescription.m_PointCloudColouringName.value_or("");

			Assets::PointCloudColouring PointCloudColouring = Assets::PointCloudColouring::Height;
			if (EntityDescription.m_PointCloudColouringName.has_value())
			{
				if (const std::optional<Assets::PointCloudColouring> ParsedColouring = Assets::parsePointCloudColouringName(EntityDescription.m_PointCloudColouringName.value()))
				{
					PointCloudColouring = ParsedColouring.value();
				}
				else
				{
					LOGW("Scene {}: entity '{}' asks for an unknown point cloud colouring '{}' (height or intensity): using height.", SceneFilePath.filename().string(), SceneIdentifier, EntityDescription.m_PointCloudColouringName.value());
				}
			}

			if (const auto FoundPointCloudPath = m_SceneAssetTable.m_PointCloudPathsByName.find(SerializationRecord.m_PointCloudAssetName); FoundPointCloudPath == m_SceneAssetTable.m_PointCloudPathsByName.end())
			{
				LOGW("Scene {}: entity '{}' uses point cloud '{}', which isn't in the asset table.", SceneFilePath.filename().string(), SceneIdentifier, SerializationRecord.m_PointCloudAssetName);
			}
			else if (const std::optional<Assets::LoadedPointCloud> LoadedPointCloud = AssetLibraryToLoadFrom.getOrLoadPointCloud(FoundPointCloudPath->second, PointCloudColouring))
			{
				DrawnModelIdentifier = LoadedPointCloud->m_ModelIdentifier;
				DrawnModelRenderFlags = Vulkanised::RenderInstanceFlags::c_DrawAsPoints | Vulkanised::RenderInstanceFlags::c_Unlit;	// Points have no normals to light
			}
			else
			{
				LOGW("Scene {}: point cloud '{}' ({}) couldn't be loaded, entity '{}' won't be drawn.", SceneFilePath.filename().string(), SerializationRecord.m_PointCloudAssetName, FoundPointCloudPath->second, SceneIdentifier);
			}
		}
		else if (EntityDescription.m_TerrainMesh.has_value())
		{
			const SceneFile::SceneFileTerrainMeshBlock& TerrainMeshDescription = EntityDescription.m_TerrainMesh.value();
			Components::TerrainMeshComponent NewTerrainMesh{};
			NewTerrainMesh.m_PointCloudAssetName = TerrainMeshDescription.m_PointCloudAssetName;
			NewTerrainMesh.m_CellSizeInMetres = TerrainMeshDescription.m_CellSizeInMetres;
			NewTerrainMesh.m_MaximumEdgeLengthInMetres = TerrainMeshDescription.m_MaximumEdgeLengthInMetres;
			NewTerrainMesh.m_MaximumFillDistanceInMetres = TerrainMeshDescription.m_MaximumFillDistanceInMetres;
			if (const std::optional<Assets::TerrainTriangulation> ParsedTriangulation = Assets::parseTerrainTriangulationName(TerrainMeshDescription.m_TriangulationName))
			{
				NewTerrainMesh.m_Triangulation = ParsedTriangulation.value();
			}
			else
			{
				LOGW("Scene {}: entity '{}' asks for an unknown triangulation '{}' (regular or delaunay): using regular.", SceneFilePath.filename().string(), SceneIdentifier, TerrainMeshDescription.m_TriangulationName);
			}

			if (const auto FoundPointCloudPath = m_SceneAssetTable.m_PointCloudPathsByName.find(NewTerrainMesh.m_PointCloudAssetName); FoundPointCloudPath == m_SceneAssetTable.m_PointCloudPathsByName.end())
			{
				LOGW("Scene {}: entity '{}' triangulates point cloud '{}', which isn't in the asset table.", SceneFilePath.filename().string(), SceneIdentifier, NewTerrainMesh.m_PointCloudAssetName);
			}
			else if (const std::optional<Assets::LoadedTerrainMesh> LoadedTerrainMesh = AssetLibraryToLoadFrom.getOrLoadTerrainMesh(FoundPointCloudPath->second, NewTerrainMesh.m_Triangulation,
				NewTerrainMesh.m_CellSizeInMetres, NewTerrainMesh.m_MaximumEdgeLengthInMetres, NewTerrainMesh.m_MaximumFillDistanceInMetres))
			{
				DrawnModelIdentifier = LoadedTerrainMesh->m_ModelIdentifier;	// Lit triangles: the default render flags
				NewTerrainMesh.m_RegularGrid = LoadedTerrainMesh->m_RegularGrid;
			}
			else
			{
				LOGW("Scene {}: terrain of point cloud '{}' ({}) couldn't be built, entity '{}' won't be drawn.", SceneFilePath.filename().string(), NewTerrainMesh.m_PointCloudAssetName, FoundPointCloudPath->second, SceneIdentifier);
			}
			m_Registry.emplace<Components::TerrainMeshComponent>(NewEntity, std::move(NewTerrainMesh));	// Kept even if it failed, so saving doesn't lose it
		}

		if (DrawnModelIdentifier.has_value())
		{
			Components::ModelRendererComponent& NewModelRenderer = m_Registry.emplace<Components::ModelRendererComponent>(NewEntity, DrawnModelIdentifier.value());
			NewModelRenderer.m_IsVisible = EntityDescription.m_IsVisible.value_or(true);
			NewModelRenderer.m_RenderFlags = DrawnModelRenderFlags;
			if (EntityDescription.m_TextureAssetName.has_value())
			{
				SerializationRecord.m_TextureAssetName = EntityDescription.m_TextureAssetName.value();
				if (const auto FoundTexture = TextureIdentifiersByAssetName.find(SerializationRecord.m_TextureAssetName); FoundTexture != TextureIdentifiersByAssetName.end())
				{
					NewModelRenderer.m_TextureOverrideIdentifier = FoundTexture->second;
				}
				else if (!m_SceneAssetTable.m_TexturePathsByName.contains(SerializationRecord.m_TextureAssetName))
				{
					LOGW("Scene {}: entity '{}' uses texture '{}', which isn't in the asset table.", SceneFilePath.filename().string(), SceneIdentifier, SerializationRecord.m_TextureAssetName);
				}
			}
		}
		else if (EntityDescription.m_TextureAssetName.has_value())
		{
			SerializationRecord.m_TextureAssetName = EntityDescription.m_TextureAssetName.value();	// Kept for saving, even if there's nothing to put it on
		}

		// Optional component blocks
		if (EntityDescription.m_Camera.has_value())
		{
			const SceneFile::SceneFileCameraBlock& CameraDescription = EntityDescription.m_Camera.value();
			m_Registry.emplace<Components::CameraComponent>(NewEntity, CameraDescription.m_VerticalFieldOfViewInDegrees, CameraDescription.m_NearClippingPlaneDistance, CameraDescription.m_FarClippingPlaneDistance);
		}
		if (EntityDescription.m_FreeFlyController.has_value())
		{
			const SceneFile::SceneFileFreeFlyControllerBlock& ControllerDescription = EntityDescription.m_FreeFlyController.value();
			Components::FreeFlyMovementControllerComponent& NewController = m_Registry.emplace<Components::FreeFlyMovementControllerComponent>(NewEntity);
			NewController.m_MovementSpeedInUnitsPerSecond = ControllerDescription.m_MovementSpeedInUnitsPerSecond;
			NewController.m_SprintMovementSpeedMultiplier = ControllerDescription.m_SprintMovementSpeedMultiplier;
			NewController.m_MouseLookSensitivityInRadiansPerPixel = ControllerDescription.m_MouseLookSensitivityInRadiansPerPixel;
		}
		if (EntityDescription.m_ConstantRotation.has_value())
		{
			const SceneFile::SceneFileConstantRotationBlock& RotationDescription = EntityDescription.m_ConstantRotation.value();
			m_Registry.emplace<Components::ConstantRotationComponent>(NewEntity, convertArrayToVector(RotationDescription.m_RotationAxis), RotationDescription.m_RotationSpeedInDegreesPerSecond);
		}

		// Sprite (and its animation), drawing a sheet from the asset table
		if (EntityDescription.m_Sprite.has_value())
		{
			const SceneFile::SceneFileSpriteBlock& SpriteDescription = EntityDescription.m_Sprite.value();
			SerializationRecord.m_SpriteSheetAssetName = SpriteDescription.m_SpriteSheetAssetName;	// Kept for saving, even if it didn't load

			Components::SpriteRendererComponent NewSprite{};
			if (const auto FoundSpriteSheet = SpriteSheetsByAssetName.find(SpriteDescription.m_SpriteSheetAssetName); FoundSpriteSheet != SpriteSheetsByAssetName.end())
			{
				NewSprite.m_SpriteSheet = FoundSpriteSheet->second;
			}
			else if (!m_SceneAssetTable.m_SpriteSheetPathsByName.contains(SpriteDescription.m_SpriteSheetAssetName))
			{
				LOGW("Scene {}: entity '{}' uses sprite sheet '{}', which isn't in the asset table.", SceneFilePath.filename().string(), SceneIdentifier, SpriteDescription.m_SpriteSheetAssetName);
			}
			NewSprite.m_FrameIndex = SpriteDescription.m_FrameIndex;
			NewSprite.m_Tint = convertArrayToVector(SpriteDescription.m_Tint);
			NewSprite.m_Pivot = { SpriteDescription.m_Pivot[0], SpriteDescription.m_Pivot[1] };
			if (const std::optional<Components::SpriteBillboardMode> BillboardMode = parseSpriteBillboardModeName(SpriteDescription.m_BillboardModeName))
			{
				NewSprite.m_BillboardMode = BillboardMode.value();
			}
			else
			{
				LOGW("Scene {}: entity '{}' has an unknown billboard mode '{}' (none, faceCamera or faceCameraUpright).", SceneFilePath.filename().string(), SceneIdentifier, SpriteDescription.m_BillboardModeName);
			}
			NewSprite.m_IsFlippedHorizontally = SpriteDescription.m_IsFlippedHorizontally;
			NewSprite.m_IsFlippedVertically = SpriteDescription.m_IsFlippedVertically;
			NewSprite.m_IsLit = SpriteDescription.m_IsLit;
			NewSprite.m_IsVisible = EntityDescription.m_IsVisible.value_or(true);
			const Components::SpriteRendererComponent& EmplacedSprite = m_Registry.emplace<Components::SpriteRendererComponent>(NewEntity, std::move(NewSprite));

			if (EntityDescription.m_SpriteAnimation.has_value())
			{
				// Only animated if the clip exists: otherwise the sprite keeps the frame it was given (an animator would
				// quietly play the sheet's first clip instead)
				const SceneFile::SceneFileSpriteAnimationBlock& AnimationDescription = EntityDescription.m_SpriteAnimation.value();
				Components::SpriteAnimatorComponent NewAnimator{};
				NewAnimator.m_PlaybackSpeed = AnimationDescription.m_PlaybackSpeed;
				if (Systems::playSpriteAnimationClip(NewAnimator, EmplacedSprite, AnimationDescription.m_ClipName))
				{
					NewAnimator.m_IsPlaying = AnimationDescription.m_IsPlaying;
					m_Registry.emplace<Components::SpriteAnimatorComponent>(NewEntity, NewAnimator);
				}
				else if (EmplacedSprite.m_SpriteSheet != nullptr)
				{
					LOGW("Scene {}: entity '{}' plays clip '{}', which sprite sheet '{}' doesn't have: it isn't animated.", SceneFilePath.filename().string(), SceneIdentifier, AnimationDescription.m_ClipName, SpriteDescription.m_SpriteSheetAssetName);
				}
			}
		}
		else if (EntityDescription.m_SpriteAnimation.has_value())
		{
			LOGW("Scene {}: entity '{}' has a spriteAnimation but no sprite to play it on.", SceneFilePath.filename().string(), SceneIdentifier);
		}

		// Audio source, playing a sound from the asset table (started by the audio system once the scene runs)
		if (EntityDescription.m_Audio.has_value())
		{
			const SceneFile::SceneFileAudioBlock& AudioDescription = EntityDescription.m_Audio.value();
			SerializationRecord.m_SoundAssetName = AudioDescription.m_SoundAssetName;	// Kept for saving, even if it didn't load

			Components::AudioSourceComponent NewSource{};
			if (const auto FoundSound = SoundsByAssetName.find(AudioDescription.m_SoundAssetName); FoundSound != SoundsByAssetName.end())
			{
				NewSource.m_Sound = FoundSound->second;
			}
			else if (!m_SceneAssetTable.m_SoundPathsByName.contains(AudioDescription.m_SoundAssetName))
			{
				LOGW("Scene {}: entity '{}' plays sound '{}', which isn't in the asset table.", SceneFilePath.filename().string(), SceneIdentifier, AudioDescription.m_SoundAssetName);
			}
			NewSource.m_Volume = AudioDescription.m_Volume;
			NewSource.m_Pitch = AudioDescription.m_Pitch;
			NewSource.m_ShouldLoop = AudioDescription.m_ShouldLoop;
			NewSource.m_ShouldPlayOnStart = AudioDescription.m_ShouldPlayOnStart;
			NewSource.m_IsSpatial = AudioDescription.m_IsSpatial;
			NewSource.m_MinimumDistance = AudioDescription.m_MinimumDistance;
			NewSource.m_MaximumDistance = AudioDescription.m_MaximumDistance;
			NewSource.m_Rolloff = AudioDescription.m_Rolloff;
			if (const std::optional<Audio::DistanceFalloff> Falloff = parseDistanceFalloffName(AudioDescription.m_FalloffName))
			{
				NewSource.m_Falloff = Falloff.value();
			}
			else
			{
				LOGW("Scene {}: entity '{}' has an unknown falloff '{}' (inverse or linear), using inverse.", SceneFilePath.filename().string(), SceneIdentifier, AudioDescription.m_FalloffName);
			}
			m_Registry.emplace<Components::AudioSourceComponent>(NewEntity, std::move(NewSource));
		}
		if (EntityDescription.m_AudioListener.has_value())
		{
			m_Registry.emplace<Components::AudioListenerComponent>(NewEntity);
		}

		// Task 2.1: a ball rolling on its parent terrain (BallSimulation/). It's put on the terrain at its first step, once its
		// parent is attached.
		if (EntityDescription.m_RollingBall.has_value())
		{
			const BallSimulation::SceneFileRollingBallBlock& BallDescription = EntityDescription.m_RollingBall.value();
			BallSimulation::RollingBallComponent NewBall{};
			NewBall.m_RadiusInMetres = std::max(BallDescription.m_RadiusInMetres, 0.001);
			NewBall.m_StartPosition = glm::dvec3(EntityDescription.m_Position[0], EntityDescription.m_Position[1], EntityDescription.m_Position[2]);
			NewBall.m_InitialVelocity = glm::dvec3(BallDescription.m_InitialVelocity[0], BallDescription.m_InitialVelocity[1], BallDescription.m_InitialVelocity[2]);
			NewBall.m_IsLoggingEnabled = BallDescription.m_IsLoggingEnabled;
			NewBall.m_BaseFriction = readFrictionCoefficients(BallDescription.m_StaticFrictionCoefficient, BallDescription.m_KineticFrictionCoefficient,
				SceneFilePath, SceneIdentifier);
			if (BallDescription.m_MassInKilograms <= 0.0)
			{
				LOGW("Scene {}: entity '{}' has mass {} kg, a ball needs a positive mass: using 1 kg.", SceneFilePath.filename().string(), SceneIdentifier, BallDescription.m_MassInKilograms);
			}
			NewBall.m_MassInKilograms = BallDescription.m_MassInKilograms > 0.0 ? BallDescription.m_MassInKilograms : 1.0;
			NewBall.m_Colour = convertArrayToVector(BallDescription.m_Colour);
			NewBall.m_BoostImpulseInNewtonSeconds = std::max(BallDescription.m_BoostImpulseInNewtonSeconds, 0.0);	// Task 2.7 pinball; 0 = not player-controlled
			NewBall.m_CliffAngleInDegrees = std::clamp(BallDescription.m_CliffAngleInDegrees, 0.0, 90.0);	// Task 2.7; 90 = no cliffs
			if (NewBall.m_CliffAngleInDegrees != BallDescription.m_CliffAngleInDegrees)
			{
				LOGW("Scene {}: entity '{}' has cliffAngle {}, it must be 0 to 90 degrees: using {}.", SceneFilePath.filename().string(), SceneIdentifier,
					BallDescription.m_CliffAngleInDegrees, NewBall.m_CliffAngleInDegrees);
			}
			if (auto* BallRenderer = m_Registry.try_get<Components::ModelRendererComponent>(NewEntity))
			{
				BallRenderer->m_Tint = glm::vec4(NewBall.m_Colour, 1.0f);
			}
			if (BallDescription.m_Trace.has_value())
			{
				// Task 2.6: its B-spline trace (BallTrace.h)
				const BallSimulation::SceneFileBallTraceBlock& TraceDescription = BallDescription.m_Trace.value();
				BallSimulation::BallTrace NewTrace{};
				NewTrace.m_Settings.m_Degree = std::max(TraceDescription.m_Degree, 1u);
				NewTrace.m_Settings.m_StepsPerSample = std::max(TraceDescription.m_StepsPerSample, 1u);
				if (TraceDescription.m_Degree == 0 || TraceDescription.m_StepsPerSample == 0)
				{
					LOGW("Scene {}: entity '{}' has a trace with degree or stepsPerSample 0, using 1 instead.", SceneFilePath.filename().string(), SceneIdentifier);
				}
				if (TraceDescription.m_Colour.has_value())
				{
					NewTrace.m_Settings.m_Colour = convertArrayToVector(TraceDescription.m_Colour.value());
				}
				NewTrace.m_BeadColour = NewTrace.m_Settings.m_Colour.value_or(BallSimulation::calculateComplementaryColour(NewBall.m_Colour));
				NewBall.m_Trace = std::move(NewTrace);
			}
			m_RollingBallSimulation.setTraceBeadModelIdentifier(AssetLibraryToLoadFrom.getOrCreatePrimitiveModel(Assets::PrimitiveShape::Sphere));
			if (const std::optional<BallSimulation::PositionIntegration> ParsedIntegration = BallSimulation::parsePositionIntegrationName(BallDescription.m_IntegrationName))
			{
				NewBall.m_Integration = ParsedIntegration.value();
			}
			else
			{
				LOGW("Scene {}: entity '{}' asks for an unknown integration '{}' (notes or averageVelocity): using notes.", SceneFilePath.filename().string(), SceneIdentifier, BallDescription.m_IntegrationName);
			}
			m_Registry.emplace<BallSimulation::RollingBallComponent>(NewEntity, NewBall);
		}

		// Task 2.3: a friction area of its parent terrain. Its overlay is built below, once its parent is attached.
		if (EntityDescription.m_FrictionArea.has_value())
		{
			const BallSimulation::SceneFileFrictionAreaBlock& AreaDescription = EntityDescription.m_FrictionArea.value();
			BallSimulation::FrictionAreaComponent NewArea{};
			NewArea.m_RadiusInMetres = std::max(AreaDescription.m_RadiusInMetres, 0.0);
			NewArea.m_Coefficients = readFrictionCoefficients(AreaDescription.m_StaticFrictionCoefficient, AreaDescription.m_KineticFrictionCoefficient,
				SceneFilePath, SceneIdentifier);
			NewArea.m_OverlayColour = convertArrayToVector(AreaDescription.m_Colour);
			NewArea.m_IsOverlayVisibleAtLoad = EntityDescription.m_IsVisible.value_or(true);
			m_Registry.emplace<BallSimulation::FrictionAreaComponent>(NewEntity, NewArea);
		}

		// Task 2.4: a static obstacle on its parent terrain. Placed (z and scale) below, once its parent is attached.
		if (EntityDescription.m_Obstacle.has_value())
		{
			const std::array<double, 3>& ObstacleSize = EntityDescription.m_Obstacle->m_SizeInMetres;
			BallSimulation::StaticObstacleComponent NewObstacle{};
			NewObstacle.m_SizeInMetres = glm::max(glm::dvec3(ObstacleSize[0], ObstacleSize[1], ObstacleSize[2]), glm::dvec3(0.01));
			m_Registry.emplace<BallSimulation::StaticObstacleComponent>(NewEntity, NewObstacle);
			if (!m_Registry.all_of<Components::ModelRendererComponent>(NewEntity))
			{
				// Drawn as a cube unless the entity asked for something else (written back as "primitive": "cube")
				Components::ModelRendererComponent& ObstacleRenderer = m_Registry.emplace<Components::ModelRendererComponent>(NewEntity,
					AssetLibraryToLoadFrom.getOrCreatePrimitiveModel(Assets::PrimitiveShape::Cube));
				ObstacleRenderer.m_IsVisible = EntityDescription.m_IsVisible.value_or(true);
				SerializationRecord.m_PrimitiveShapeName = "cube";
			}
		}
	}
	if (m_Registry.view<Components::AudioListenerComponent>().size() > 1)
	{
		LOGW("Scene {}: more than one entity has an audioListener, only the first is listened through.", SceneFilePath.filename().string());
	}

	// 3. PARENTS, now that every entity exists
	for (const SceneFile::SceneFileEntity& EntityDescription : LoadedSceneFile.m_Entities)
	{
		if (!EntityDescription.m_ParentSceneIdentifier.has_value())
		{
			continue;
		}
		const auto FoundChild = EntitiesBySceneIdentifier.find(EntityDescription.m_SceneIdentifier);
		const auto FoundParent = EntitiesBySceneIdentifier.find(EntityDescription.m_ParentSceneIdentifier.value());
		if (FoundChild == EntitiesBySceneIdentifier.end())
		{
			continue;	// Skipped above (duplicate id), already reported
		}
		if (FoundParent == EntitiesBySceneIdentifier.end())
		{
			LOGW("Scene {}: entity '{}' has an unknown parent '{}', it stays at the top level.", SceneFilePath.filename().string(), EntityDescription.m_SceneIdentifier, EntityDescription.m_ParentSceneIdentifier.value());
			continue;
		}
		attachEntityToParent(FoundChild->second, FoundParent->second);	// Refuses (and logs) cycles
	}

	// Task 2.4: stand every obstacle on its terrain (needs the parent, hence after step 3): bottom below the lowest terrain
	// under it, top "size" z above the highest, drawn as the unit cube scaled to that
	for (const auto [ObstacleEntity, Obstacle, ObstacleTransform] : m_Registry.view<BallSimulation::StaticObstacleComponent, Components::TransformComponent>().each())
	{
		const std::string& ObstacleName = m_Registry.get<Components::NameComponent>(ObstacleEntity).m_EntityName;
		const auto* ObstacleParent = m_Registry.try_get<Components::ParentEntityComponent>(ObstacleEntity);
		const auto* ParentTerrain = ObstacleParent != nullptr ? m_Registry.try_get<Components::TerrainMeshComponent>(ObstacleParent->m_ParentEntity) : nullptr;
		if (ParentTerrain == nullptr || ParentTerrain->m_RegularGrid == nullptr)
		{
			LOGW("Scene {}: obstacle '{}' needs a parent with a \"terrainMesh\" using the \"regular\" triangulation: no ball will hit it.", SceneFilePath.filename().string(), ObstacleName);
			continue;
		}

		const BallSimulation::StaticObstacle ObstacleForPhysics = BallSimulation::makeStaticObstacle(Obstacle, ObstacleTransform);
		const std::optional<glm::dvec2> TerrainHeightRange = BallSimulation::findTerrainHeightRangeUnderObstacle(*ParentTerrain->m_RegularGrid, ObstacleForPhysics);
		if (!TerrainHeightRange.has_value())
		{
			LOGW("Scene {}: obstacle '{}' at ({:.2f}, {:.2f}) isn't over its terrain: left where the scene file puts it.", SceneFilePath.filename().string(), ObstacleName,
				ObstacleForPhysics.m_CentreXY.x, ObstacleForPhysics.m_CentreXY.y);
			continue;
		}

		const double BottomHeight = TerrainHeightRange->x - BallSimulation::c_ObstacleSinkDepthInMetres;
		const double TopHeight = TerrainHeightRange->y + Obstacle.m_SizeInMetres.z;
		ObstacleTransform.m_LocalPosition.z = static_cast<float>(0.5 * (BottomHeight + TopHeight));
		ObstacleTransform.m_LocalScale = glm::vec3(static_cast<float>(Obstacle.m_SizeInMetres.x), static_cast<float>(Obstacle.m_SizeInMetres.y), static_cast<float>(TopHeight - BottomHeight));
		Obstacle.m_HasBeenPlaced = true;
		LOG("Obstacle '{}': {} x {} m at ({:.2f}, {:.2f}), turned {:.1f} degrees, from z {:.2f} to {:.2f}.", ObstacleName, Obstacle.m_SizeInMetres.x, Obstacle.m_SizeInMetres.y,
			ObstacleForPhysics.m_CentreXY.x, ObstacleForPhysics.m_CentreXY.y, glm::degrees(ObstacleForPhysics.m_AngleAroundVerticalInRadians), BottomHeight, TopHeight);
	}

	// Task 2.3: mark every friction area on its terrain (needs the parent, hence after step 3)
	for (const auto [AreaEntity, Area, AreaTransform] : m_Registry.view<BallSimulation::FrictionAreaComponent, const Components::TransformComponent>().each())
	{
		const std::string& AreaName = m_Registry.get<Components::NameComponent>(AreaEntity).m_EntityName;
		const auto* AreaParent = m_Registry.try_get<Components::ParentEntityComponent>(AreaEntity);
		const auto* ParentTerrain = AreaParent != nullptr ? m_Registry.try_get<Components::TerrainMeshComponent>(AreaParent->m_ParentEntity) : nullptr;
		if (ParentTerrain == nullptr || ParentTerrain->m_RegularGrid == nullptr)
		{
			LOGW("Scene {}: friction area '{}' needs a parent with a \"terrainMesh\" using the \"regular\" triangulation: it has no effect.", SceneFilePath.filename().string(), AreaName);
			continue;
		}

		const BallSimulation::FrictionArea AreaForPhysics{ glm::dvec2(AreaTransform.m_LocalPosition), Area.m_RadiusInMetres, Area.m_Coefficients };
		const glm::dvec3 AreaLocalPosition{ AreaTransform.m_LocalPosition };
		const BallSimulation::FrictionAreaOverlayGeometry Overlay = BallSimulation::buildFrictionAreaOverlayGeometry(*ParentTerrain->m_RegularGrid, AreaForPhysics,
			AreaLocalPosition, Area.m_OverlayColour);
		Area.m_MarkedTriangleCount = Overlay.m_TriangleCount;
		if (Overlay.m_TriangleCount == 0)
		{
			LOGW("Scene {}: friction area '{}' at ({:.2f}, {:.2f}), radius {} m, holds no triangle centroid of its terrain: it has no effect.", SceneFilePath.filename().string(),
				AreaName, AreaLocalPosition.x, AreaLocalPosition.y, Area.m_RadiusInMetres);
			continue;
		}

		// Everything the geometry depends on is in the key, so a reload reuses the upload
		const std::string OverlayKey = std::format("frictionArea|{}|{}|{}|{}|{}|{}|{}|{}|{}", static_cast<const void*>(ParentTerrain->m_RegularGrid.get()),
			AreaLocalPosition.x, AreaLocalPosition.y, AreaLocalPosition.z, Area.m_RadiusInMetres, Area.m_OverlayColour.r, Area.m_OverlayColour.g, Area.m_OverlayColour.b,
			BallSimulation::c_FrictionAreaOverlayLiftInMetres);
		const std::uint32_t OverlayModelIdentifier = AssetLibraryToLoadFrom.getOrCreateMeshModel(OverlayKey, Overlay.m_Vertices, Overlay.m_TriangleIndices);
		Components::ModelRendererComponent& OverlayRenderer = m_Registry.emplace_or_replace<Components::ModelRendererComponent>(AreaEntity, OverlayModelIdentifier);
		OverlayRenderer.m_IsVisible = Area.m_IsOverlayVisibleAtLoad;
		LOG("Friction area '{}': {} triangles within {} m of ({:.2f}, {:.2f}), static {}, kinetic {}.", AreaName, Overlay.m_TriangleCount, Area.m_RadiusInMetres,
			AreaLocalPosition.x, AreaLocalPosition.y, Area.m_Coefficients.m_StaticCoefficient, Area.m_Coefficients.m_KineticCoefficient);
	}

	// 4. ACTIVE CAMERA: the one asked for, or else the first camera in the file
	bool HasActiveCamera = false;
	if (LoadedSceneFile.m_ActiveCameraSceneIdentifier.has_value())
	{
		if (const auto FoundCamera = EntitiesBySceneIdentifier.find(LoadedSceneFile.m_ActiveCameraSceneIdentifier.value()); FoundCamera != EntitiesBySceneIdentifier.end())
		{
			HasActiveCamera = setActiveCameraEntity(FoundCamera->second);
		}
		else
		{
			LOGW("Scene {}: activeCamera '{}' isn't an entity in the scene.", SceneFilePath.filename().string(), LoadedSceneFile.m_ActiveCameraSceneIdentifier.value());
		}
	}
	if (!HasActiveCamera)
	{
		for (const SceneFile::SceneFileEntity& EntityDescription : LoadedSceneFile.m_Entities)
		{
			const auto FoundEntity = EntitiesBySceneIdentifier.find(EntityDescription.m_SceneIdentifier);
			if (EntityDescription.m_Camera.has_value() && FoundEntity != EntitiesBySceneIdentifier.end() && setActiveCameraEntity(FoundEntity->second))
			{
				break;
			}
		}
	}

	LOG("Loaded scene {}: {} entities, {} models, {} textures, {} sprite sheets, {} sounds", SceneFilePath.filename().string(), EntitiesBySceneIdentifier.size(),
		ModelIdentifiersByAssetName.size(), TextureIdentifiersByAssetName.size(), SpriteSheetsByAssetName.size(), SoundsByAssetName.size());

	// 4. UNLOAD WHAT THE PREVIOUS SCENE LEFT BEHIND, now that everything this one needs is loaded (so assets both use were
	//    simply reused). Whatever is in this scene's asset table stays, even if no entity uses it yet: game code may spawn
	//    some later. (SpriteSheetsByAssetName and SoundsByAssetName still hold this scene's sheets and sounds, which keeps them.)
	std::vector<std::uint32_t> TextureIdentifiersStillInUse;
	TextureIdentifiersStillInUse.reserve(TextureIdentifiersByAssetName.size());
	for (const auto& [TextureAssetName, TextureIdentifier] : TextureIdentifiersByAssetName)
	{
		TextureIdentifiersStillInUse.push_back(TextureIdentifier);
	}
	AssetLibraryToLoadFrom.releaseAssetsUnusedByScene(TextureIdentifiersStillInUse);
	return true;
}

bool Scene::saveToJsonFile(const std::filesystem::path& SceneFilePath) const
{
	SceneFile::SceneFileContents SceneFileToWrite{};
	SceneFileToWrite.m_Assets = m_SceneAssetTable;
	SceneFileToWrite.m_ClearColour = m_EnvironmentOverrides.m_ClearColour;
	SceneFileToWrite.m_LightWorldPosition = m_EnvironmentOverrides.m_LightWorldPosition;
	SceneFileToWrite.m_LightColour = m_EnvironmentOverrides.m_LightColour;
	SceneFileToWrite.m_AudioVolume = m_EnvironmentOverrides.m_AudioVolume;
	SceneFileToWrite.m_CameraControlScheme = m_EnvironmentOverrides.m_CameraControlScheme;

	// Entities in creation order (lowest entity index first), which for a loaded scene is the file's own order
	std::vector<entt::entity> EntitiesToSave;
	for (const entt::entity CurrentEntity : m_Registry.view<const Components::NameComponent>())
	{
		EntitiesToSave.push_back(CurrentEntity);
	}
	std::ranges::sort(EntitiesToSave, [](entt::entity FirstEntity, entt::entity SecondEntity) { return entt::to_entity(FirstEntity) < entt::to_entity(SecondEntity); });

	// Every entity needs a unique id: the one it was loaded with, or one made from its name for entities made in code
	HashMap<entt::entity, std::string> SceneIdentifiersByEntity;
	HashSet<std::string> UsedSceneIdentifiers;
	for (const entt::entity CurrentEntity : EntitiesToSave)
	{
		if (const auto* SerializationRecord = m_Registry.try_get<Components::SceneSerializationComponent>(CurrentEntity))
		{
			SceneIdentifiersByEntity.emplace(CurrentEntity, SerializationRecord->m_SceneIdentifier);
			UsedSceneIdentifiers.insert(SerializationRecord->m_SceneIdentifier);
		}
	}
	for (const entt::entity CurrentEntity : EntitiesToSave)
	{
		if (SceneIdentifiersByEntity.contains(CurrentEntity))
		{
			continue;
		}
		const std::string& EntityName = m_Registry.get<Components::NameComponent>(CurrentEntity).m_EntityName;
		std::string GeneratedSceneIdentifier = EntityName;
		for (int DuplicateNumber{ 2 }; UsedSceneIdentifiers.contains(GeneratedSceneIdentifier); ++DuplicateNumber)
		{
			GeneratedSceneIdentifier = EntityName + " " + std::to_string(DuplicateNumber);
		}
		UsedSceneIdentifiers.insert(GeneratedSceneIdentifier);
		SceneIdentifiersByEntity.emplace(CurrentEntity, GeneratedSceneIdentifier);
	}

	for (const entt::entity CurrentEntity : EntitiesToSave)
	{
		SceneFile::SceneFileEntity EntityDescription{};
		EntityDescription.m_SceneIdentifier = SceneIdentifiersByEntity.at(CurrentEntity);

		const std::string& EntityName = m_Registry.get<Components::NameComponent>(CurrentEntity).m_EntityName;
		if (EntityName != EntityDescription.m_SceneIdentifier)
		{
			EntityDescription.m_DisplayName = EntityName;
		}
		if (const auto* ParentRecord = m_Registry.try_get<Components::ParentEntityComponent>(CurrentEntity))
		{
			if (const auto FoundParentIdentifier = SceneIdentifiersByEntity.find(ParentRecord->m_ParentEntity); FoundParentIdentifier != SceneIdentifiersByEntity.end())
			{
				EntityDescription.m_ParentSceneIdentifier = FoundParentIdentifier->second;
			}
		}

		if (const auto* EntityTransform = m_Registry.try_get<Components::TransformComponent>(CurrentEntity))
		{
			EntityDescription.m_Position = convertVectorToArrayForSceneFile(EntityTransform->m_LocalPosition);
			EntityDescription.m_RotationInDegrees = convertVectorToArrayForSceneFile(glm::degrees(glm::eulerAngles(EntityTransform->m_LocalRotation)));
			EntityDescription.m_Scale = convertVectorToArrayForSceneFile(EntityTransform->m_LocalScale);
		}

		// What it draws can only be written back by NAME, so it has to have come from a scene file
		const auto* SerializationRecord = m_Registry.try_get<Components::SceneSerializationComponent>(CurrentEntity);
		const auto* ModelRenderer = m_Registry.try_get<Components::ModelRendererComponent>(CurrentEntity);
		if (SerializationRecord != nullptr)
		{
			if (!SerializationRecord->m_ModelAssetName.empty()) { EntityDescription.m_ModelAssetName = SerializationRecord->m_ModelAssetName; }
			if (!SerializationRecord->m_PrimitiveShapeName.empty()) { EntityDescription.m_PrimitiveShapeName = SerializationRecord->m_PrimitiveShapeName; }
			if (!SerializationRecord->m_PointCloudAssetName.empty()) { EntityDescription.m_PointCloudAssetName = SerializationRecord->m_PointCloudAssetName; }
			if (!SerializationRecord->m_PointCloudColouringName.empty()) { EntityDescription.m_PointCloudColouringName = SerializationRecord->m_PointCloudColouringName; }
			if (!SerializationRecord->m_TextureAssetName.empty()) { EntityDescription.m_TextureAssetName = SerializationRecord->m_TextureAssetName; }
		}
		if (const auto* TerrainMesh = m_Registry.try_get<Components::TerrainMeshComponent>(CurrentEntity))
		{
			EntityDescription.m_TerrainMesh = SceneFile::SceneFileTerrainMeshBlock{ TerrainMesh->m_PointCloudAssetName, std::string(Assets::getTerrainTriangulationName(TerrainMesh->m_Triangulation)),
				TerrainMesh->m_CellSizeInMetres, TerrainMesh->m_MaximumEdgeLengthInMetres, TerrainMesh->m_MaximumFillDistanceInMetres };
		}
		else if (ModelRenderer != nullptr && !m_Registry.all_of<BallSimulation::FrictionAreaComponent>(CurrentEntity))	// An area's overlay is rebuilt from its block
		{
			LOGW("Saving scene: entity '{}' draws a model that wasn't loaded from a scene file, so it's saved without it.", EntityDescription.m_SceneIdentifier);
		}
		if (ModelRenderer != nullptr && !ModelRenderer->m_IsVisible)
		{
			EntityDescription.m_IsVisible = false;	// Only written when it differs from the default
		}

		// Sprite: also written back by the sheet's NAME in the asset table
		if (const auto* Sprite = m_Registry.try_get<Components::SpriteRendererComponent>(CurrentEntity))
		{
			if (SerializationRecord != nullptr && !SerializationRecord->m_SpriteSheetAssetName.empty())
			{
				SceneFile::SceneFileSpriteBlock SpriteDescription{};
				SpriteDescription.m_SpriteSheetAssetName = SerializationRecord->m_SpriteSheetAssetName;
				SpriteDescription.m_FrameIndex = Sprite->m_FrameIndex;
				SpriteDescription.m_Tint = convertVectorToArrayForSceneFile(Sprite->m_Tint);
				SpriteDescription.m_Pivot = { roundForSceneFile(Sprite->m_Pivot.x), roundForSceneFile(Sprite->m_Pivot.y) };
				SpriteDescription.m_BillboardModeName = std::string(getSpriteBillboardModeName(Sprite->m_BillboardMode));
				SpriteDescription.m_IsFlippedHorizontally = Sprite->m_IsFlippedHorizontally;
				SpriteDescription.m_IsFlippedVertically = Sprite->m_IsFlippedVertically;
				SpriteDescription.m_IsLit = Sprite->m_IsLit;
				EntityDescription.m_Sprite = SpriteDescription;
				if (!Sprite->m_IsVisible)
				{
					EntityDescription.m_IsVisible = false;
				}

				const auto* Animator = m_Registry.try_get<Components::SpriteAnimatorComponent>(CurrentEntity);
				if (Animator != nullptr && Sprite->m_SpriteSheet != nullptr && Animator->m_ClipIndex < Sprite->m_SpriteSheet->m_Clips.size())
				{
					EntityDescription.m_SpriteAnimation = SceneFile::SceneFileSpriteAnimationBlock{ Sprite->m_SpriteSheet->m_Clips[Animator->m_ClipIndex].m_ClipName,
						roundForSceneFile(Animator->m_PlaybackSpeed), Animator->m_IsPlaying };
				}
			}
			else
			{
				LOGW("Saving scene: entity '{}' has a sprite whose sheet wasn't loaded from a scene file, so it's saved without it.", EntityDescription.m_SceneIdentifier);
			}
		}

		// Audio source: also written back by the sound's NAME in the asset table
		if (const auto* Source = m_Registry.try_get<Components::AudioSourceComponent>(CurrentEntity))
		{
			if (SerializationRecord != nullptr && !SerializationRecord->m_SoundAssetName.empty())
			{
				SceneFile::SceneFileAudioBlock AudioDescription{};
				AudioDescription.m_SoundAssetName = SerializationRecord->m_SoundAssetName;
				AudioDescription.m_Volume = roundForSceneFile(Source->m_Volume);
				AudioDescription.m_Pitch = roundForSceneFile(Source->m_Pitch);
				AudioDescription.m_ShouldLoop = Source->m_ShouldLoop;
				AudioDescription.m_ShouldPlayOnStart = Source->m_ShouldPlayOnStart;
				AudioDescription.m_IsSpatial = Source->m_IsSpatial;
				AudioDescription.m_MinimumDistance = roundForSceneFile(Source->m_MinimumDistance);
				AudioDescription.m_MaximumDistance = roundForSceneFile(Source->m_MaximumDistance);
				AudioDescription.m_Rolloff = roundForSceneFile(Source->m_Rolloff);
				AudioDescription.m_FalloffName = std::string(getDistanceFalloffName(Source->m_Falloff));
				EntityDescription.m_Audio = AudioDescription;
			}
			else
			{
				LOGW("Saving scene: entity '{}' has an audio source whose sound wasn't loaded from a scene file, so it's saved without it.", EntityDescription.m_SceneIdentifier);
			}
		}
		if (m_Registry.all_of<Components::AudioListenerComponent>(CurrentEntity))
		{
			EntityDescription.m_AudioListener = SceneFile::SceneFileAudioListenerBlock{};
		}

		if (const auto* Camera = m_Registry.try_get<Components::CameraComponent>(CurrentEntity))
		{
			EntityDescription.m_Camera = SceneFile::SceneFileCameraBlock{ Camera->m_VerticalFieldOfViewInDegrees, Camera->m_NearClippingPlaneDistance, Camera->m_FarClippingPlaneDistance };
		}
		if (const auto* Controller = m_Registry.try_get<Components::FreeFlyMovementControllerComponent>(CurrentEntity))
		{
			EntityDescription.m_FreeFlyController = SceneFile::SceneFileFreeFlyControllerBlock{ Controller->m_MovementSpeedInUnitsPerSecond, Controller->m_SprintMovementSpeedMultiplier, Controller->m_MouseLookSensitivityInRadiansPerPixel };
		}
		if (const auto* ConstantRotation = m_Registry.try_get<Components::ConstantRotationComponent>(CurrentEntity))
		{
			EntityDescription.m_ConstantRotation = SceneFile::SceneFileConstantRotationBlock{ convertVectorToArrayForSceneFile(ConstantRotation->m_RotationAxis), ConstantRotation->m_RotationSpeedInDegreesPerSecond };
		}
		if (const auto* RollingBall = m_Registry.try_get<BallSimulation::RollingBallComponent>(CurrentEntity))
		{
			// The ball's start, not where it has rolled to: saving keeps the scene's starting conditions
			EntityDescription.m_Position = { static_cast<float>(RollingBall->m_StartPosition.x), static_cast<float>(RollingBall->m_StartPosition.y), static_cast<float>(RollingBall->m_StartPosition.z) };
			EntityDescription.m_RollingBall = BallSimulation::SceneFileRollingBallBlock{ RollingBall->m_RadiusInMetres,
				{ RollingBall->m_InitialVelocity.x, RollingBall->m_InitialVelocity.y, RollingBall->m_InitialVelocity.z },
				std::string(BallSimulation::getPositionIntegrationName(RollingBall->m_Integration)), RollingBall->m_IsLoggingEnabled,
				RollingBall->m_BaseFriction.m_StaticCoefficient, RollingBall->m_BaseFriction.m_KineticCoefficient, RollingBall->m_MassInKilograms,
				convertVectorToArrayForSceneFile(RollingBall->m_Colour) };
			EntityDescription.m_RollingBall->m_CliffAngleInDegrees = RollingBall->m_CliffAngleInDegrees;
			EntityDescription.m_RollingBall->m_BoostImpulseInNewtonSeconds = RollingBall->m_BoostImpulseInNewtonSeconds;
			if (RollingBall->m_Trace.has_value())
			{
				const BallSimulation::BallTraceSettings& TraceSettings = RollingBall->m_Trace->m_Settings;
				BallSimulation::SceneFileBallTraceBlock TraceDescription{ TraceSettings.m_Degree, TraceSettings.m_StepsPerSample };
				if (TraceSettings.m_Colour.has_value())
				{
					TraceDescription.m_Colour = convertVectorToArrayForSceneFile(TraceSettings.m_Colour.value());	// Only when set: the default is the complement
				}
				EntityDescription.m_RollingBall->m_Trace = TraceDescription;
			}
		}
		if (const auto* FrictionArea = m_Registry.try_get<BallSimulation::FrictionAreaComponent>(CurrentEntity))
		{
			EntityDescription.m_FrictionArea = BallSimulation::SceneFileFrictionAreaBlock{ FrictionArea->m_RadiusInMetres, FrictionArea->m_Coefficients.m_StaticCoefficient,
				FrictionArea->m_Coefficients.m_KineticCoefficient, convertVectorToArrayForSceneFile(FrictionArea->m_OverlayColour) };
		}
		if (const auto* Obstacle = m_Registry.try_get<BallSimulation::StaticObstacleComponent>(CurrentEntity))
		{
			// Position z and scale are recomputed at load anyway (automatic placement), only "size" matters
			EntityDescription.m_Obstacle = BallSimulation::SceneFileStaticObstacleBlock{ { Obstacle->m_SizeInMetres.x, Obstacle->m_SizeInMetres.y, Obstacle->m_SizeInMetres.z } };
		}

		SceneFileToWrite.m_Entities.push_back(std::move(EntityDescription));
	}

	if (const auto FoundActiveCameraIdentifier = SceneIdentifiersByEntity.find(m_ActiveCameraEntity); FoundActiveCameraIdentifier != SceneIdentifiersByEntity.end())
	{
		SceneFileToWrite.m_ActiveCameraSceneIdentifier = FoundActiveCameraIdentifier->second;
	}

	std::error_code DirectoryCreationError;
	std::filesystem::create_directories(SceneFilePath.parent_path(), DirectoryCreationError);
	std::string SceneFileBuffer;
	const glz::error_ctx SceneFileWriteError = glz::write_file_json<glz::opts{ .prettify = true }>(SceneFileToWrite, SceneFilePath.string(), SceneFileBuffer);
	if (SceneFileWriteError)
	{
		LOGE("Couldn't save scene {}: {}", SceneFilePath.string(), glz::format_error(SceneFileWriteError, SceneFileBuffer));
		return false;
	}
	LOG("Saved scene to {}", SceneFilePath.string());
	return true;
}

bool Scene::saveOverLoadedSceneFile() const
{
	if (m_LoadedSceneFilePath.empty())
	{
		LOGW("There's no loaded scene file to save over.");
		return false;
	}

	bool WasEverySaveSuccessful = saveToJsonFile(m_LoadedSceneFilePath);

#ifdef HEPHAESTIAN_SOURCE_ASSETS_DIRECTORY
	// Debug builds normally load scenes from the repository's assets folder (Core/AssetPaths.h), so the save above already
	// went there. A scene loaded from the copy next to the exe instead (the repository's folder was missing, or an absolute
	// "--scene" path) is also saved into the repository, or the next build would put the old version back.
	const std::filesystem::path PathInsideRuntimeAssets = m_LoadedSceneFilePath.lexically_relative(Vulkanised::Utilities::File::getRuntimeAssetsDirectory());
	const bool IsSceneInsideRuntimeAssets = !PathInsideRuntimeAssets.empty() && *PathInsideRuntimeAssets.begin() != "..";
	const std::filesystem::path SourceAssetsDirectory{ HEPHAESTIAN_SOURCE_ASSETS_DIRECTORY };
	std::error_code DirectoryCheckError;
	if (IsSceneInsideRuntimeAssets)
	{
		if (std::filesystem::is_directory(SourceAssetsDirectory, DirectoryCheckError))
		{
			WasEverySaveSuccessful = saveToJsonFile(SourceAssetsDirectory / PathInsideRuntimeAssets) && WasEverySaveSuccessful;
		}
		else
		{
			LOGW("Couldn't find the repository's copy of {} ({}), only the copy next to the exe was saved.", m_LoadedSceneFilePath.filename().string(), SourceAssetsDirectory.string());
		}
	}
#endif

	return WasEverySaveSuccessful;
}

void Scene::applyEnvironmentToRenderer(Vulkanised::VulkanRenderer& Renderer, const HephaestianSettings& EngineSettings) const
{
	// The scene's value when it sets one, otherwise the engine's own setting
	Renderer.setClearColour(convertArrayToVector(m_EnvironmentOverrides.m_ClearColour.value_or(EngineSettings.m_BackgroundClearColour)));
	Renderer.setLightPosition(convertArrayToVector(m_EnvironmentOverrides.m_LightWorldPosition.value_or(EngineSettings.m_LightWorldPosition)));
	Renderer.setLightColour(convertArrayToVector(m_EnvironmentOverrides.m_LightColour.value_or(EngineSettings.m_LightColour)));
}

}
