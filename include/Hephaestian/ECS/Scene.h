/**
 * @file Scene.h
 * @brief The scene: the EnTT registry, the systems run in order each frame, scene files, environment and audio.
 */
#ifndef HEPHAESTIAN_SCENE_H
#define HEPHAESTIAN_SCENE_H

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <entt/entt.hpp>

#include <Vulkanised/VulkanRenderer.h>

#include "Hephaestian/Audio/AudioEngine.h"
#include "Hephaestian/Core/HashMap.h"
#include "Hephaestian/ECS/ComponentDescription.h"
#include "Hephaestian/ECS/SceneFile.h"
#include "Hephaestian/ECS/StableEntityIdentifier.h"
#include "Hephaestian/ECS/Systems/MovementSystems.h"
#include "Hephaestian/Input/InputActionTable.h"
#include "Hephaestian/Input/PlayerInputCommand.h"

/**
 * @brief The Hephaestian engine.
 */
namespace Hephaestian
{

namespace Assets { class AssetLibrary; }
namespace Scripting { class ScriptLibrary; }
struct HephaestianSettings;

/**
 * @brief What a scene can override in HephaestianSettings while it's loaded. Unset = the engine setting applies.
 */
struct SceneEnvironmentOverrides
{
	std::optional<std::array<float, 3>> m_ClearColour;			///< "clearColour": RGB, 0 to 1
	std::optional<std::array<float, 3>> m_LightWorldPosition;	///< "lightPosition"
	std::optional<std::array<float, 3>> m_LightColour;			///< "lightColour": RGB, 0 to 1
	std::optional<float> m_AudioVolume;							///< "audioVolume": 0 to 1 (mute and focus muting stay the player's choice: engine only)
	std::optional<std::string> m_CameraControlScheme;			///< "cameraControlScheme": "worldCoordinates" or "relative" (see Systems::parseCameraControlSchemeName)
};

/**
 * @brief Owns the EnTT registry and runs the systems in the right order.
 *
 * Anything not covered by the helpers here can be done straight on the registry
 * (getRegistry().emplace<...>(Entity, ...)): it's a perfectly normal entt::registry.
 *
 * Per frame (the simulation runs in fixed ticks, zero or more per frame; everything else once per frame):
 * @code
 * InputCommandBuilder.collectFrameInput(Input, IsKeyboardUsedByUserInterface);	// keys -> actions, presses and mouse movement add up
 * while (AccumulatedTime >= TickDuration)										// (main.cpp also caps the ticks per frame)
 * {
 *     const PlayerInputCommand Command = InputCommandBuilder.buildCommandForTick(Scene.getCurrentSimulationTickNumber() + 1);
 *     Scene.runSimulationTick(Command, Settings, TickDuration);				// gameplay: movement -> rotations -> transform hierarchy
 *     AccumulatedTime -= TickDuration;
 * }
 * Scene.updatePresentation(FrameDuration, AccumulatedTime / TickDuration);	// sprite animation, interpolated render transforms
 * Scene.updateAudio(Settings, IsWindowActive);								// sources follow their entities, listener, volume -> OpenAL
 * Scene.renderToRenderer(Renderer);										// camera + render packet -> Vulkanised
 * @endcode
 */
class Scene
{
public:
	/** @brief Connects the registry signals that keep the stable identifier lookup up to date. */
	Scene();
	// The registry's signals point at this Scene: a copy or a moved-from Scene would leave them pointing at the wrong one
	Scene(const Scene&) = delete;
	Scene& operator=(const Scene&) = delete;
	Scene(Scene&&) = delete;
	Scene& operator=(Scene&&) = delete;

	/**
	 * @brief Makes an entity with a NameComponent, a StableIdentifierComponent, a TransformComponent, and the components
	 * the transform systems need (PreviousTransformComponent, WorldTransformComponent, RenderTransformComponent).
	 * @param EntityName Its name (doesn't have to be unique).
	 * @param RequestedStableIdentifier The identity it must have (from a scene file, or later from the server). If it's
	 * invalid or already used, a new one is picked and a warning logged. Leave it out for a brand new entity.
	 * @return The new entity, at the origin.
	 */
	[[nodiscard]] entt::entity createEntity(std::string_view EntityName = "Unnamed Entity", std::optional<StableEntityIdentifier> RequestedStableIdentifier = std::nullopt);

	/**
	 * @brief Destroys an entity, and everything parented to it (all the way down), so nothing is left pointing at a dead
	 * parent.
	 * @param EntityToDestroy The entity (ignored if it no longer exists).
	 */
	void destroyEntity(entt::entity EntityToDestroy);

	// - Hierarchy
	/**
	 * @brief Parents one entity to another: the child's TransformComponent becomes the offset from the parent.
	 * @param ChildEntity The entity to attach.
	 * @param ParentEntity What it follows from now on.
	 * @return False (and nothing changes) if either entity is invalid, the parent has no transform, or it would create
	 * a cycle.
	 */
	bool attachEntityToParent(entt::entity ChildEntity, entt::entity ParentEntity);
	/**
	 * @brief Makes an entity stand on its own again (its local transform becomes relative to the world).
	 * @param ChildEntity The entity.
	 */
	void detachEntityFromParent(entt::entity ChildEntity);
	/**
	 * @brief An entity's parent.
	 * @param ChildEntity The entity.
	 * @return Its parent, or entt::null if it has none.
	 */
	[[nodiscard]] entt::entity getParentOfEntity(entt::entity ChildEntity) const;
	/**
	 * @brief Whether one entity is somewhere below another in the hierarchy.
	 * @param PossibleDescendantEntity The entity that may be below.
	 * @param PossibleAncestorEntity The entity that may be above.
	 * @return True if following parents up from the first reaches the second.
	 */
	[[nodiscard]] bool isEntityDescendantOf(entt::entity PossibleDescendantEntity, entt::entity PossibleAncestorEntity) const;

	// - Stable identifiers
	/**
	 * @brief The entity with a given permanent identity.
	 * @param StableIdentifier Its identifier (from a scene file, a saved game, a network message, a script...).
	 * @return The entity, or entt::null if no entity in the scene has it.
	 */
	[[nodiscard]] entt::entity findEntityByStableIdentifier(StableEntityIdentifier StableIdentifier) const;
	/**
	 * @brief An entity's permanent identity.
	 * @param Entity The entity.
	 * @return Its identifier, or an invalid one (0) if it has none or doesn't exist.
	 */
	[[nodiscard]] StableEntityIdentifier getStableIdentifierOfEntity(entt::entity Entity) const;

	// - Camera
	/**
	 * @brief Picks the camera the scene is seen through.
	 * @param NewActiveCameraEntity Any entity with a CameraComponent and a WorldTransformComponent.
	 * @return False (and the previous one is kept) if it can't be one.
	 */
	bool setActiveCameraEntity(entt::entity NewActiveCameraEntity);
	/**
	 * @brief The camera the scene is seen through.
	 * @return The entity, or entt::null if none was set.
	 */
	[[nodiscard]] entt::entity getActiveCameraEntity() const noexcept { return m_ActiveCameraEntity; }

	// - Scene files (assets/Scenes/*.json, layout in SceneFile.h)
	/**
	 * @brief Replaces everything in the scene with a scene file's contents.
	 *
	 * Assets are loaded (or reused) first, then entities, parents and the active camera. Problems (missing assets,
	 * unknown parents...) are logged and skipped. Once loaded, assets the new scene doesn't use are freed
	 * (AssetLibrary::releaseAssetsUnusedByScene).
	 * @param SceneFilePath The scene file.
	 * @param AssetLibraryToLoadFrom Where its assets come from.
	 * @return False only for a file that can't be read or parsed at all, and then the current scene is left alone.
	 */
	bool loadFromJsonFile(const std::filesystem::path& SceneFilePath, Assets::AssetLibrary& AssetLibraryToLoadFrom);
	/**
	 * @brief Writes the scene as it is now (entities, components, asset table, environment overrides) in the same layout.
	 * @param SceneFilePath Where to write it.
	 * @return False if the file couldn't be written (logged).
	 */
	bool saveToJsonFile(const std::filesystem::path& SceneFilePath) const;
	/**
	 * @brief "Save scene": writes over the file the scene was loaded from.
	 *
	 * Debug builds load scenes from the repository's assets folder, so that's the file written. A scene loaded from the
	 * copy next to the exe instead also gets its repository copy (`<repo>/assets/...`) written, since that's the one the
	 * build deploys, so the change survives the next build.
	 * @return False if no file was loaded, or it couldn't be written.
	 */
	bool saveOverLoadedSceneFile() const;
	/**
	 * @brief The file the scene came from.
	 * @return Its path, or an empty path if the scene wasn't loaded from a file.
	 */
	[[nodiscard]] const std::filesystem::path& getLoadedSceneFilePath() const noexcept { return m_LoadedSceneFilePath; }

	/** @brief Destroys every entity and forgets the loaded file, asset table and environment overrides. */
	void clear();

	// - Environment: what the scene overrides, and applying "scene override, else engine setting" to the renderer
	/**
	 * @brief What the scene overrides (editable: the settings widget edits these while a scene overrides them).
	 * @return The overrides, saved with the scene.
	 */
	[[nodiscard]] SceneEnvironmentOverrides& getEnvironmentOverrides() noexcept { return m_EnvironmentOverrides; }
	/**
	 * @brief What the scene overrides.
	 * @return The overrides.
	 */
	[[nodiscard]] const SceneEnvironmentOverrides& getEnvironmentOverrides() const noexcept { return m_EnvironmentOverrides; }
	/**
	 * @brief Gives the renderer its clear colour and light: the scene's value where it sets one, otherwise the engine's.
	 * @param Renderer Where they go.
	 * @param EngineSettings The engine's own values.
	 */
	void applyEnvironmentToRenderer(Vulkanised::VulkanRenderer& Renderer, const HephaestianSettings& EngineSettings) const;

	// - Audio
	/**
	 * @brief Gives the scene its audio engine. Set once, before the first scene is loaded: audio sources need it (and
	 * stop when their entity is destroyed, removed, or the scene is cleared).
	 * @param AudioEngineToUse The engine (it must outlive the scene).
	 */
	void setAudioEngine(Audio::AudioEngine& AudioEngineToUse);
	/**
	 * @brief The scene's audio engine.
	 * @return It, or nullptr before setAudioEngine.
	 */
	[[nodiscard]] Audio::AudioEngine* getAudioEngine() const noexcept { return m_AudioEngine; }

	/**
	 * @brief Looks up the input actions the scene's systems react to (today the free-fly controller's). Call once at
	 * startup, after the input actions are loaded. Until then, no action moves anything.
	 * @param InputActions The game's input actions (only read here, not kept).
	 */
	void setInputActionTable(const InputActionTable& InputActions);

	/**
	 * @brief Which components scene files can hold beyond the hand-written ones (see
	 * ComponentDescription::m_IsLoadedAndSavedByDescription). Call before loading a scene.
	 * @param ComponentDescriptionsToUse The descriptions. Must outlive the scene.
	 */
	void setComponentDescriptions(const ComponentDescriptionRegistry& ComponentDescriptionsToUse) noexcept { m_ComponentDescriptions = &ComponentDescriptionsToUse; }

	/**
	 * @brief Where entities' scripts (ScriptComponent) are loaded from. Until it's set, no script runs.
	 * @param ScriptsToUse The game's scripts. Must outlive the scene.
	 */
	void setScriptLibrary(Scripting::ScriptLibrary& ScriptsToUse) noexcept { m_Scripts = &ScriptsToUse; }

	// - Per frame
	/**
	 * @brief One fixed simulation step, the things that HAVE to be consistent across frame rates: free-fly controllers,
	 * constant rotations, entity scripts, then the transform hierarchy.
	 *
	 * Remembers every transform first (PreviousTransformComponent), so updatePresentation can draw between this tick and
	 * the one before. The simulation sees no keyboard or mouse, only commands: from this machine's
	 * PlayerInputCommandBuilder today, from the network or a recording later.
	 * @param LocalPlayerCommand What the local player wants this tick.
	 * @param EngineSettings The engine settings (the camera control scheme, scene can override the engine settings).
	 * @param TickDurationInSeconds How long one tick lasts: always the same for a given tick rate.
	 */
	void runSimulationTick(const PlayerInputCommand& LocalPlayerCommand, const HephaestianSettings& EngineSettings, float TickDurationInSeconds);
	/**
	 * @brief The things the player sees, but aren't vital to gameplay: sprite animation, then the interpolated render
	 * transforms (RenderTransformComponent) the camera, models, sprites and audio read.
	 * @param FrameDurationInSeconds Real time since the last frame (sprite animation runs on it).
	 * @param InterpolationFactor How far we are between the last tick and the next one, 0 to 1
	 * (accumulator / tick duration). 0 draws the previous tick, 1 the latest one.
	 */
	void updatePresentation(float FrameDurationInSeconds, float InterpolationFactor);
	/**
	 * @brief Makes every entity's previous transform equal to its current one, so nothing is drawn sliding from where it
	 * was. Called before each tick, and after a scene is loaded. Call it after teleporting things too.
	 */
	void snapInterpolationToCurrentTransforms();
	/**
	 * @brief Audio, after updatePresentation (sources follow their entity's render transform).
	 *
	 * Applies the HRTF setting, starts and moves sources, puts the listener on its entity (or the active camera), and
	 * sets the output volume: the scene's audioVolume, else the engine setting; silent when muted, or when
	 * IsWindowActive is false and the settings ask to mute in the background. All of it reaches OpenAL as one batch.
	 * @param EngineSettings The engine settings (volume, mute, focus muting, HRTF).
	 * @param IsWindowActive False while the window is in the background or minimised.
	 */
	void updateAudio(const HephaestianSettings& EngineSettings, bool IsWindowActive);
	/**
	 * @brief Hands the active camera and every model and sprite to the renderer, and draws the frame.
	 * @param Renderer The renderer.
	 */
	void renderToRenderer(Vulkanised::VulkanRenderer& Renderer);

	/**
	 * @brief The EnTT registry, for anything the helpers here don't cover.
	 * @return The scene's registry.
	 */
	[[nodiscard]] entt::registry& getRegistry() noexcept { return m_Registry; }
	/**
	 * @brief The EnTT registry.
	 * @return The scene's registry.
	 */
	[[nodiscard]] const entt::registry& getRegistry() const noexcept { return m_Registry; }

	/**
	 * @brief How many simulation ticks have run (the same number on every machine running the same game, which is what
	 * networking and scripts will refer to).
	 * @return The number of the latest tick, 0 before the first one.
	 */
	[[nodiscard]] std::uint64_t getCurrentSimulationTickNumber() const noexcept { return m_CurrentSimulationTickNumber; }

private:
	/// Stable identifier value -> entity. Declared BEFORE m_Registry so it's destroyed AFTER it: nothing the registry
	/// does while being destroyed can reach a lookup that's already gone
	HashMap<std::uint64_t, entt::entity> m_EntitiesByStableIdentifier;
	/// Picks new stable identifiers (seeded from the operating system's randomness: different every run)
	std::mt19937_64 m_StableIdentifierGenerator{ (static_cast<std::uint64_t>(std::random_device{}()) << 32) | std::random_device{}() };

	entt::registry m_Registry;							///< Every entity and component
	entt::entity m_ActiveCameraEntity{ entt::null };	///< See setActiveCameraEntity
	bool m_HasWarnedAboutMissingActiveCamera{ false };	///< So a missing camera is warned about once
	std::string m_LastWarnedHrtfModeName;				///< So a bad "audioHrtf" is warned about once, not every frame

	Systems::FreeFlyInputActions m_FreeFlyInputActions;	///< See setInputActionTable

	const ComponentDescriptionRegistry* m_ComponentDescriptions{ nullptr };	///< See setComponentDescriptions

	Scripting::ScriptLibrary* m_Scripts{ nullptr };	///< See setScriptLibrary

	/// Starts at 0 and is incremented before each hierarchy pass, so the first pass is frame 1 and never matches the components' default of 0
	std::uint64_t m_CurrentSimulationTickNumber{ 0 };

	/// Like m_CurrentSimulationTickNumber, but for the render transform pass, which runs once per frame instead of per tick
	std::uint64_t m_CurrentPresentationFrameNumber{ 0 };

	/// Reused every frame to avoid re-allocating the render packet
	std::vector<Vulkanised::RenderInstance> m_RenderInstancesForCurrentFrame;

	// From the loaded scene file, kept so it can be written back out
	std::filesystem::path m_LoadedSceneFilePath;		///< See getLoadedSceneFilePath
	SceneFile::SceneFileAssetTable m_SceneAssetTable;	///< The file's asset names and paths
	SceneEnvironmentOverrides m_EnvironmentOverrides;	///< See getEnvironmentOverrides

	Audio::AudioEngine* m_AudioEngine{ nullptr };	///< Set once by setAudioEngine: sources need it to stop when their entity goes
	/**
	 * @brief EnTT's on_destroy hook for AudioSourceComponent: stops the source's voice.
	 * @param Registry The registry the component is leaving.
	 * @param DestroyedEntity The entity losing its AudioSourceComponent.
	 */
	void onAudioSourceDestroyed(entt::registry& Registry, entt::entity DestroyedEntity);

	/**
	 * @brief A stable identifier no entity in the scene has (never 0).
	 * @return The new identifier.
	 */
	[[nodiscard]] StableEntityIdentifier generateUnusedStableIdentifier();
	/**
	 * @brief EnTT's on_construct hook for StableIdentifierComponent: adds the entity to the lookup.
	 * @param Registry The registry the component was added in.
	 * @param AddedEntity The entity that got it.
	 */
	void onStableIdentifierAdded(entt::registry& Registry, entt::entity AddedEntity);
	/**
	 * @brief EnTT's on_destroy hook for StableIdentifierComponent: removes the entity from the lookup.
	 * @param Registry The registry the component is leaving.
	 * @param RemovedEntity The entity losing it.
	 */
	void onStableIdentifierRemoved(entt::registry& Registry, entt::entity RemovedEntity);
};

}

#endif // !HEPHAESTIAN_SCENE_H
