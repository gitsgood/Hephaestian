/**
 * @file Components.h
 * @brief Every ECS component.
 *
 * Every component is plain data. All the logic lives in the systems (see ECS/Systems/).
 *
 * World conventions (same as GLM and the Vulkanised shaders): right-handed, +Y up, an unrotated entity looks down -Z.
 */
#ifndef HEPHAESTIAN_COMPONENTS_H
#define HEPHAESTIAN_COMPONENTS_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include <entt/entt.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Hephaestian/Audio/AudioEngine.h"
#include "Hephaestian/ECS/StableEntityIdentifier.h"

namespace Hephaestian::Assets { struct SpriteSheet; }
namespace Hephaestian::Scripting { class ScriptModule; }

/**
 * @brief The ECS components: plain data, attached to entities in a Scene's registry.
 */
namespace Hephaestian::Components
{

/**
 * @brief Purely for humans (debugging, logging, the editor, saved scenes).
 */
struct NameComponent
{
	std::string m_EntityName;	///< Doesn't have to be unique
};

/**
 * @brief The entity's permanent identity (see StableEntityIdentifier). Every entity made by Scene::createEntity has one.
 *
 * Never change it, and never add it yourself: Scene::createEntity picks one that's unused, and the scene's lookup
 * (Scene::findEntityByStableIdentifier) follows it being added and removed.
 */
struct StableIdentifierComponent
{
	StableEntityIdentifier m_Identifier;	///< Unique in the scene, saved as "uid"
};

/**
 * @brief Where the entity is, RELATIVE TO ITS PARENT (or to the world if it has no ParentEntityComponent).
 */
struct TransformComponent
{
	glm::vec3 m_LocalPosition{ 0.0f };						///< Offset from the parent
	glm::quat m_LocalRotation{ 1.0f, 0.0f, 0.0f, 0.0f };	///< Identity (w, x, y, z)
	glm::vec3 m_LocalScale{ 1.0f };							///< Per axis

	/**
	 * @brief The local transform as a matrix.
	 * @return Translate * Rotate * Scale, the usual order.
	 */
	[[nodiscard]] glm::mat4 calculateLocalTransformMatrix() const noexcept
	{
		// Translate * Rotate * Scale, the usual order
		return glm::translate(glm::mat4(1.0f), m_LocalPosition) * glm::mat4_cast(m_LocalRotation) * glm::scale(glm::mat4(1.0f), m_LocalScale);
	}
};

/**
 * @brief Where the entity ended up in the world, after its whole parent chain is applied.
 *
 * Written by the transform hierarchy system only (Systems::updateWorldTransformsFromHierarchy), read by everyone else.
 * Never write to it yourself: edit TransformComponent instead.
 */
struct WorldTransformComponent
{
	glm::mat4 m_WorldTransformMatrix{ 1.0f };		///< Model to world
	std::uint64_t m_FrameNumberOfLastUpdate{ 0 };	///< Lets the hierarchy system resolve every entity exactly once per frame, whatever the order
};

/**
 * @brief The entity's TransformComponent as it was at the start of the current simulation tick.
 *
 * Written by Scene::runSimulationTick (and Scene::snapInterpolationToCurrentTransforms), read by
 * Systems::updateRenderTransformsFromHierarchy to blend between the last two ticks.
 */
struct PreviousTransformComponent
{
	glm::vec3 m_LocalPosition{ 0.0f };						///< See TransformComponent
	glm::quat m_LocalRotation{ 1.0f, 0.0f, 0.0f, 0.0f };	///< See TransformComponent
	glm::vec3 m_LocalScale{ 1.0f };							///< See TransformComponent
};

/**
 * @brief Where the entity is DRAWN (and heard) this frame: its world transform, interpolated between the last two ticks.
 *
 * Written by Systems::updateRenderTransformsFromHierarchy only. Presentation (camera, models, sprites, audio) reads this;
 * gameplay reads WorldTransformComponent. The member names match WorldTransformComponent on purpose, so the hierarchy
 * code can fill either one.
 */
struct RenderTransformComponent
{
	glm::mat4 m_WorldTransformMatrix{ 1.0f };		///< Model to world, interpolated
	std::uint64_t m_FrameNumberOfLastUpdate{ 0 };	///< Same role as in WorldTransformComponent, counted per presentation frame
};

/**
 * @brief Makes this entity's TransformComponent relative to another entity.
 *
 * This is how a camera gets attached to anything: give the camera entity a ParentEntityComponent pointing at the thing
 * to follow, and its local transform becomes the offset. Use Scene::attachEntityToParent rather than adding this
 * directly: it refuses cycles.
 */
struct ParentEntityComponent
{
	entt::entity m_ParentEntity{ entt::null };	///< The entity this one follows
};

/**
 * @brief Draws a (possibly multi-mesh) model created through VulkanRenderer::createModel / loadModel at this entity's
 * world transform.
 */
struct ModelRendererComponent
{
	std::uint32_t m_ModelIdentifier{ 0 };						///< The renderer's model
	bool m_IsVisible{ true };									///< Hidden while false
	std::optional<std::uint32_t> m_TextureOverrideIdentifier;	///< When set, every piece of the model uses this texture instead of its own
};

/**
 * @brief What a scene file said about this entity, so the scene can be written back out the same way ("Save scene").
 *
 * Entities made in code don't need it: they get an id generated from their name when saved.
 */
struct SceneSerializationComponent
{
	std::string m_SceneIdentifier;		///< The entity's unique "id" in the scene file (parents and the active camera refer to it)
	std::string m_ModelAssetName;		///< Name in the scene's asset table, or empty
	std::string m_PrimitiveShapeName;	///< "quad", "cube", "sphere", or empty
	std::string m_TextureAssetName;		///< Texture override's name in the asset table, or empty
	std::string m_SpriteSheetAssetName;	///< Sprite sheet's name in the asset table, or empty
	std::string m_SoundAssetName;		///< Audio source's sound name in the asset table, or empty
};

/**
 * @brief Turns the entity into something that can be looked through. The entity's world transform IS the eye.
 *
 * Which camera is actually used is decided by Scene::setActiveCameraEntity.
 */
struct CameraComponent
{
	float m_VerticalFieldOfViewInDegrees{ 60.0f };	///< Top to bottom of the view
	float m_NearClippingPlaneDistance{ 0.1f };		///< Nothing closer is drawn
	float m_FarClippingPlaneDistance{ 1000.0f };	///< Nothing further is drawn
};

/**
 * @brief Fly around with the movement and roll actions plus mouse look.
 *
 * Put it on the camera entity for a free camera, or on a "player" entity with the camera parented to it for a camera
 * that follows that player around. Moved by Systems::updateFreeFlyMovementControllers from the local player's
 * PlayerInputCommand (the keys are bound in PlayerInputCommandBuilder, not here).
 */
struct FreeFlyMovementControllerComponent
{
	float m_MovementSpeedInUnitsPerSecond{ 3.0f };				///< Walking speed
	float m_SprintMovementSpeedMultiplier{ 3.0f };				///< Speed times this while the "sprint" action is held
	float m_MouseLookSensitivityInRadiansPerPixel{ 0.0025f };	///< How far one pixel of mouse movement turns
	float m_MaximumPitchAngleInRadians{ glm::radians(89.0f) };	///< Stops the camera flipping over when looking straight up or down
	float m_RollSpeedInRadiansPerSecond{ glm::radians(90.0f) };	///< How fast we can tilt the view
	bool m_OnlyLookAroundWhileMouseCursorIsCaptured{ true };	///< Mouse look only while the cursor is captured (left click in the demo)
};

/**
 * @brief Spins the entity forever. Mostly here for demo purposes (it replaces the hand-written rotation that used to
 * live in main).
 */
struct ConstantRotationComponent
{
	glm::vec3 m_RotationAxis{ 0.0f, 1.0f, 0.0f };		///< In the entity's local space
	float m_RotationSpeedInDegreesPerSecond{ 45.0f };	///< Negative spins the other way
};


/**
 * @brief How a sprite turns towards the camera.
 */
enum class SpriteBillboardMode
{
	None,				///< Placed like any other object, by its transform (signs, decals, a flat 2D-style layer). Visible from both sides.
	FaceCamera,			///< Always fully facing the camera, whatever angle it's seen from (particles, effects, pickups)
	FaceCameraUpright	///< Turns towards the camera around the world's vertical axis only (characters, trees: they never tilt)
};

/**
 * @brief Draws one frame of a sprite sheet as a quad at this entity's world transform.
 *
 * Its size is the frame's size in pixels divided by the sheet's pixels per unit, times the transform's scale. How its
 * pixels blend (cutout or additive) is the sheet's choice.
 */
struct SpriteRendererComponent
{
	std::shared_ptr<const Assets::SpriteSheet> m_SpriteSheet;	///< From AssetLibrary::getOrLoadSpriteSheet, shared by every sprite using it
	std::uint32_t m_FrameIndex{ 0 };							///< Set by a SpriteAnimatorComponent, if there is one
	glm::vec3 m_Tint{ 1.0f };									///< Multiplies the image's colours (picked in sRGB, like every colour)
	glm::vec2 m_Pivot{ 0.5f, 0.0f };							///< The point of the frame sitting at the entity's position: (0.5, 0) = bottom centre (feet), (0.5, 0.5) = centre
	SpriteBillboardMode m_BillboardMode{ SpriteBillboardMode::None };	///< How it turns towards the camera
	bool m_IsFlippedHorizontally{ false };						///< Mirrored left-right (a character walking the other way)
	bool m_IsFlippedVertically{ false };						///< Mirrored top-bottom
	bool m_IsLit{ false };										///< Off: shown exactly as drawn. On: lit like any other surface.
	bool m_IsVisible{ true };									///< Hidden while false
};

/**
 * @brief Plays the sprite sheet's animation clips on the SpriteRendererComponent of the same entity (it picks the frame).
 */
struct SpriteAnimatorComponent
{
	std::uint32_t m_ClipIndex{ 0 };				///< In the sprite sheet's clips (use Systems::playSpriteAnimationClip to change it by name)
	float m_ElapsedTimeInSeconds{ 0.0f };		///< Time into the clip
	float m_PlaybackSpeed{ 1.0f };				///< 2 = twice as fast, negative = backwards
	bool m_IsPlaying{ true };					///< Paused while false (holds its frame)
	bool m_HasFinished{ false };				///< A "once" clip reached its last frame
};

/**
 * @brief Plays a sound from this entity.
 *
 * Either music (not spatial: the same in both ears, wherever you stand), or a sound placed in the world at the
 * entity's position (spatial: panned and faded with distance, it follows the entity as it moves).
 * Started by the audio system when m_ShouldPlayOnStart, or by Systems::playAudioSource. Destroying the entity stops it.
 */
struct AudioSourceComponent
{
	std::shared_ptr<const Audio::SoundAsset> m_Sound;	///< From AssetLibrary::getOrLoadSound
	float m_Volume{ 1.0f };								///< 0 to 1, followed while it plays
	float m_Pitch{ 1.0f };								///< 1 is normal, followed while it plays
	bool m_ShouldLoop{ false };							///< Starts again at the end, without a gap
	bool m_ShouldPlayOnStart{ true };					///< Started by the audio system on the first frame
	bool m_IsSpatial{ false };							///< Placed at the entity (panned, faded with distance)
	float m_MinimumDistance{ 1.0f };					///< Spatial only: full volume up to here
	float m_MaximumDistance{ 50.0f };					///< Spatial only: the far end of the fade (silent from here with linear falloff)
	float m_Rolloff{ 1.0f };							///< Spatial only: how quickly it fades (below 1 is louder at a distance)
	Audio::DistanceFalloff m_Falloff{ Audio::DistanceFalloff::Inverse };	///< Spatial only: the shape of the fade

	// Run time
	Audio::VoiceHandle m_Voice;							///< While it plays
	bool m_HasBeenStarted{ false };						///< Play on start only happens once
};

/**
 * @brief The ears.
 *
 * Without one in the scene, the listener follows the active camera; with one, it's this entity (its world position,
 * and its forward (-Z) and up (+Y) directions).
 */
struct AudioListenerComponent
{
};

/**
 * @brief Runs a script on this entity: its onStart once, then its onTick every simulation tick (Systems::runEntityScripts).
 *
 * Entities using the same script file share one loaded copy of it. What an entity needs to remember belongs in its
 * components, not in the script's own variables: a hot reload starts the script's memory over, components stay.
 */
struct ScriptComponent
{
	std::string m_ScriptAssetPath;	///< Relative to the assets folder, like "Scripts/hello_rust.wasm" (.wasm, or .aot later)
};

/**
 * @brief Run time only (never saved): which loaded script an entity's ScriptComponent points at, and how far it got.
 * Added by the script system the first time it sees the entity.
 */
struct ScriptInstanceComponent
{
	Scripting::ScriptModule* m_Script{ nullptr };	///< From ScriptLibrary::getOrLoadScript (owned by the library), or nullptr for no script
	std::string m_ScriptAssetPath;					///< The path m_Script was looked up for: when the ScriptComponent's path changes, the entity starts over
	bool m_HasStarted{ false };						///< onStart ran (successfully)
	std::uint32_t m_FailedInScriptVersion{ 0 };		///< The script version (ScriptModule::getLoadedVersion) that trapped on this entity: paused until a new version loads. 0 = never failed.
};

}

#endif // !HEPHAESTIAN_COMPONENTS_H
