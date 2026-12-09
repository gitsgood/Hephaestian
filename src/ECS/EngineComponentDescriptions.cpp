/**
 * @file EngineComponentDescriptions.cpp
 * @brief Which fields of each engine component are shown, saved and replicated. Field names match the scene file keys.
 */
#include "Hephaestian/ECS/EngineComponentDescriptions.h"

#include "Hephaestian/ECS/Components.h"

namespace Hephaestian
{

void registerEngineComponentDescriptions(ComponentDescriptionRegistry& DescriptionRegistry)
{
	using enum ComponentFieldFlags;
	using namespace Components;

	DescriptionRegistry.describeComponent<NameComponent>("name", "Name")
		.addField(&NameComponent::m_EntityName, "name", "Name", Editable | Saved);

	// Rotation (a quaternion) comes with Part C: it needs its own control, in Euler degrees
	DescriptionRegistry.describeComponent<TransformComponent>("transform", "Transform")
		.addField(&TransformComponent::m_LocalPosition, "position", "Position", Editable | Saved | Replicated, 0.01f)
		.addField(&TransformComponent::m_LocalScale, "scale", "Scale", Editable | Saved | Replicated, 0.01f);

	DescriptionRegistry.describeComponent<CameraComponent>("camera", "Camera")
		.addField(&CameraComponent::m_VerticalFieldOfViewInDegrees, "verticalFieldOfViewInDegrees", "Vertical field of view", Editable | Saved, 0.1f)
		.addField(&CameraComponent::m_NearClippingPlaneDistance, "nearClippingPlane", "Near clipping plane", Editable | Saved, 0.001f)
		.addField(&CameraComponent::m_FarClippingPlaneDistance, "farClippingPlane", "Far clipping plane", Editable | Saved, 1.0f)
		.loadAndSaveThroughDescription();

	// "Only look while captured" isn't in scene files, so it isn't Saved: the flags must say what's true
	DescriptionRegistry.describeComponent<FreeFlyMovementControllerComponent>("freeFlyController", "Free-fly controller")
		.addField(&FreeFlyMovementControllerComponent::m_MovementSpeedInUnitsPerSecond, "movementSpeed", "Movement speed", Editable | Saved, 0.05f)
		.addField(&FreeFlyMovementControllerComponent::m_SprintMovementSpeedMultiplier, "sprintMultiplier", "Sprint multiplier", Editable | Saved, 0.05f)
		.addField(&FreeFlyMovementControllerComponent::m_MouseLookSensitivityInRadiansPerPixel, "mouseSensitivity", "Mouse sensitivity", Editable | Saved, 0.0001f)
		.addField(&FreeFlyMovementControllerComponent::m_OnlyLookAroundWhileMouseCursorIsCaptured, "onlyLookWhileCaptured", "Only look while captured", Editable)
		.loadAndSaveThroughDescription();

	DescriptionRegistry.describeComponent<ConstantRotationComponent>("constantRotation", "Constant rotation")
		.addField(&ConstantRotationComponent::m_RotationAxis, "axis", "Axis", Editable | Saved, 0.01f)
		.addField(&ConstantRotationComponent::m_RotationSpeedInDegreesPerSecond, "degreesPerSecond", "Degrees per second", Editable | Saved, 1.0f)
		.loadAndSaveThroughDescription();

	DescriptionRegistry.describeComponent<SpriteRendererComponent>("sprite", "Sprite")
		.addField(&SpriteRendererComponent::m_FrameIndex, "frame", "Frame", Editable | Saved | Replicated, 0.1f)
		.addColourField(&SpriteRendererComponent::m_Tint, "tint", "Tint", Editable | Saved)
		.addField(&SpriteRendererComponent::m_Pivot, "pivot", "Pivot", Editable | Saved, 0.01f)
		.addField(&SpriteRendererComponent::m_IsFlippedHorizontally, "flipX", "Flipped horizontally", Editable | Saved)
		.addField(&SpriteRendererComponent::m_IsFlippedVertically, "flipY", "Flipped vertically", Editable | Saved)
		.addField(&SpriteRendererComponent::m_IsLit, "lit", "Lit", Editable | Saved)
		.addField(&SpriteRendererComponent::m_IsVisible, "visible", "Visible", Editable | Saved);

	// Elapsed time has no Editable flag: shown, but only the animation system changes it
	DescriptionRegistry.describeComponent<SpriteAnimatorComponent>("spriteAnimation", "Sprite animation")
		.addField(&SpriteAnimatorComponent::m_PlaybackSpeed, "speed", "Playback speed", Editable | Saved, 0.01f)
		.addField(&SpriteAnimatorComponent::m_IsPlaying, "playing", "Playing", Editable | Saved | Replicated)
		.addField(&SpriteAnimatorComponent::m_ElapsedTimeInSeconds, "elapsedTime", "Elapsed time", Replicated);

	DescriptionRegistry.describeComponent<AudioSourceComponent>("audio", "Audio source")
		.addField(&AudioSourceComponent::m_Volume, "volume", "Volume", Editable | Saved, 0.01f)
		.addField(&AudioSourceComponent::m_Pitch, "pitch", "Pitch", Editable | Saved, 0.01f)
		.addField(&AudioSourceComponent::m_ShouldLoop, "loop", "Loop", Editable | Saved)
		.addField(&AudioSourceComponent::m_MinimumDistance, "minDistance", "Minimum distance", Editable | Saved, 0.1f)
		.addField(&AudioSourceComponent::m_MaximumDistance, "maxDistance", "Maximum distance", Editable | Saved, 0.1f);

	// Editing the path in the inspector applies on Enter (or clicking away), and the entity starts over with the new script
	DescriptionRegistry.describeComponent<ScriptComponent>("script", "Script")
		.addField(&ScriptComponent::m_ScriptAssetPath, "path", "Script file", Editable | Saved)
		.loadAndSaveThroughDescription();
}

}