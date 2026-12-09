/**
 * @file Scene.cpp
 * @brief Entities, the hierarchy, the active camera, and the per-frame order of the systems. Scene files are in
 * SceneSerialization.cpp.
 */
#include "Hephaestian/ECS/Scene.h"

#include <string>

#include <Vulkanised/Logger.h>

#include "Hephaestian/ECS/Components.h"
#include "Hephaestian/ECS/Systems/TransformHierarchySystem.h"
#include "Hephaestian/ECS/Systems/MovementSystems.h"
#include "Hephaestian/ECS/Systems/CameraSystem.h"
#include "Hephaestian/ECS/Systems/RenderSystem.h"
#include "Hephaestian/ECS/Systems/ScriptSystems.h"
#include "Hephaestian/ECS/Systems/SpriteSystems.h"
#include "Hephaestian/ECS/Systems/AudioSystems.h"
#include "Hephaestian/Settings/HephaestianSettings.h"

namespace Hephaestian
{

Scene::Scene()
{
	// Whoever adds or removes the component (createEntity, destroyEntity, clear, the registry directly), the lookup follows
	m_Registry.on_construct<Components::StableIdentifierComponent>().connect<&Scene::onStableIdentifierAdded>(*this);
	m_Registry.on_destroy<Components::StableIdentifierComponent>().connect<&Scene::onStableIdentifierRemoved>(*this);
}

entt::entity Scene::createEntity(std::string_view EntityName, std::optional<StableEntityIdentifier> RequestedStableIdentifier)
{
	StableEntityIdentifier StableIdentifier{};
	if (RequestedStableIdentifier.has_value() && RequestedStableIdentifier->isValid() && !m_EntitiesByStableIdentifier.contains(RequestedStableIdentifier->m_Value))
	{
		StableIdentifier = RequestedStableIdentifier.value();
	}
	else
	{
		if (RequestedStableIdentifier.has_value())
		{
			LOGW("Entity '{}': stable identifier {} is invalid or already used, giving it a new one.", EntityName, formatStableEntityIdentifier(RequestedStableIdentifier.value()));
		}
		StableIdentifier = generateUnusedStableIdentifier();
	}

	const entt::entity NewEntity = m_Registry.create();
	m_Registry.emplace<Components::NameComponent>(NewEntity, std::string(EntityName));
	m_Registry.emplace<Components::StableIdentifierComponent>(NewEntity, StableIdentifier);	// on_construct adds it to the lookup
	m_Registry.emplace<Components::TransformComponent>(NewEntity);
	m_Registry.emplace<Components::PreviousTransformComponent>(NewEntity);
	m_Registry.emplace<Components::WorldTransformComponent>(NewEntity);
	m_Registry.emplace<Components::RenderTransformComponent>(NewEntity);
	return NewEntity;
}

void Scene::destroyEntity(entt::entity EntityToDestroy)
{
	if (!m_Registry.valid(EntityToDestroy))
	{
		return;
	}

	// Collect first, destroy after: destroying while iterating the view would invalidate it
	std::vector<entt::entity> ChildrenOfEntityToDestroy;
	for (const auto [CurrentEntity, CurrentParent] : m_Registry.view<const Components::ParentEntityComponent>().each())
	{
		if (CurrentParent.m_ParentEntity == EntityToDestroy)
		{
			ChildrenOfEntityToDestroy.push_back(CurrentEntity);
		}
	}
	for (const entt::entity CurrentChildEntity : ChildrenOfEntityToDestroy)
	{
		destroyEntity(CurrentChildEntity);
	}

	if (EntityToDestroy == m_ActiveCameraEntity)
	{
		m_ActiveCameraEntity = entt::null;
	}

	m_Registry.destroy(EntityToDestroy);
}

bool Scene::attachEntityToParent(entt::entity ChildEntity, entt::entity ParentEntity)
{
	if (!m_Registry.valid(ChildEntity) || !m_Registry.valid(ParentEntity))
	{
		LOGW("Cannot attach entity {} to entity {}: at least one of them doesn't exist.", entt::to_integral(ChildEntity), entt::to_integral(ParentEntity));
		return false;
	}
	if (ChildEntity == ParentEntity || isEntityDescendantOf(ParentEntity, ChildEntity))
	{
		LOGW("Cannot attach entity {} to entity {}: that would create a parenting cycle.", entt::to_integral(ChildEntity), entt::to_integral(ParentEntity));
		return false;
	}
	if (!m_Registry.all_of<Components::TransformComponent, Components::WorldTransformComponent>(ParentEntity))
	{
		LOGW("Cannot attach entity {} to entity {}: the parent has no transform.", entt::to_integral(ChildEntity), entt::to_integral(ParentEntity));
		return false;
	}

	m_Registry.emplace_or_replace<Components::ParentEntityComponent>(ChildEntity, ParentEntity);
	return true;
}

void Scene::detachEntityFromParent(entt::entity ChildEntity)
{
	if (m_Registry.valid(ChildEntity))
	{
		m_Registry.remove<Components::ParentEntityComponent>(ChildEntity);
	}
}

entt::entity Scene::getParentOfEntity(entt::entity ChildEntity) const
{
	if (!m_Registry.valid(ChildEntity))
	{
		return entt::null;
	}
	const auto* ParentOfChild = m_Registry.try_get<Components::ParentEntityComponent>(ChildEntity);
	return ParentOfChild != nullptr ? ParentOfChild->m_ParentEntity : entt::entity{ entt::null };
}

bool Scene::isEntityDescendantOf(entt::entity PossibleDescendantEntity, entt::entity PossibleAncestorEntity) const
{
	// Walk up the parent chain. The chain can't contain a cycle (attachEntityToParent refuses them),
	// but bound the walk anyways in case someone emplaced ParentEntityComponent by hand.
	constexpr std::uint32_t MaximumHierarchyDepthToWalk{ 256 };

	entt::entity CurrentAncestorEntity = getParentOfEntity(PossibleDescendantEntity);
	for (std::uint32_t CurrentHierarchyDepth{ 0 }; CurrentAncestorEntity != entt::null && CurrentHierarchyDepth < MaximumHierarchyDepthToWalk; ++CurrentHierarchyDepth)
	{
		if (CurrentAncestorEntity == PossibleAncestorEntity)
		{
			return true;
		}
		CurrentAncestorEntity = getParentOfEntity(CurrentAncestorEntity);
	}
	return false;
}

entt::entity Scene::findEntityByStableIdentifier(StableEntityIdentifier StableIdentifier) const
{
	const auto FoundEntity = m_EntitiesByStableIdentifier.find(StableIdentifier.m_Value);
	return (FoundEntity != m_EntitiesByStableIdentifier.end() && m_Registry.valid(FoundEntity->second)) ? FoundEntity->second : entt::null;
}

StableEntityIdentifier Scene::getStableIdentifierOfEntity(entt::entity Entity) const
{
	if (!m_Registry.valid(Entity))
	{
		return {};
	}
	const auto* StableIdentifierRecord = m_Registry.try_get<Components::StableIdentifierComponent>(Entity);
	return StableIdentifierRecord != nullptr ? StableIdentifierRecord->m_Identifier : StableEntityIdentifier{};
}

bool Scene::setActiveCameraEntity(entt::entity NewActiveCameraEntity)
{
	if (!Systems::isEntityUsableAsCamera(m_Registry, NewActiveCameraEntity))
	{
		LOGW("Entity {} cannot be the active camera: it needs a CameraComponent and a RenderTransformComponent.", entt::to_integral(NewActiveCameraEntity));
		return false;
	}

	m_ActiveCameraEntity = NewActiveCameraEntity;
	m_HasWarnedAboutMissingActiveCamera = false;
	return true;
}

void Scene::setAudioEngine(Audio::AudioEngine& AudioEngineToUse)
{
	if (m_AudioEngine == nullptr)
	{
		// A source's voice stops with it: destroyed entity, removed component, cleared scene (loading another one)
		m_Registry.on_destroy<Components::AudioSourceComponent>().connect<&Scene::onAudioSourceDestroyed>(*this);
	}
	m_AudioEngine = &AudioEngineToUse;
}

void Scene::setInputActionTable(const InputActionTable& InputActions)
{
	m_FreeFlyInputActions = Systems::resolveFreeFlyInputActions(InputActions);
}

void Scene::runSimulationTick(const PlayerInputCommand& LocalPlayerCommand, const HephaestianSettings& EngineSettings, float TickDurationInSeconds)
{
	// Remember where everything is BEFORE this tick moves it: previous = start of tick, current = end of tick
	snapInterpolationToCurrentTransforms();

	// The scene's control scheme when it sets one, otherwise the engine's (by reference: no string copy every tick)
	const std::string& ControlSchemeName = m_EnvironmentOverrides.m_CameraControlScheme.has_value() ? m_EnvironmentOverrides.m_CameraControlScheme.value() : EngineSettings.m_CameraControlScheme;
	const Systems::CameraControlScheme ControlScheme = Systems::parseCameraControlSchemeName(ControlSchemeName).value_or(Systems::CameraControlScheme::WorldCoordinates);

	// Order matters: everything that moves things goes first, then the hierarchy turns local transforms into world ones
	Systems::updateFreeFlyMovementControllers(m_Registry, LocalPlayerCommand, m_FreeFlyInputActions, ControlScheme, TickDurationInSeconds);
	Systems::updateConstantRotations(m_Registry, TickDurationInSeconds);
	if (m_Scripts != nullptr)
	{
		Systems::runEntityScripts(m_Registry, *m_Scripts);	// After the built-in movement, so a script sees (and can override) where it left things
	}

	++m_CurrentSimulationTickNumber;
	Systems::updateWorldTransformsFromHierarchy(m_Registry, m_CurrentSimulationTickNumber);
}

void Scene::updatePresentation(float FrameDurationInSeconds, float InterpolationFactor)
{
	Systems::updateSpriteAnimations(m_Registry, FrameDurationInSeconds);

	++m_CurrentPresentationFrameNumber;
	Systems::updateRenderTransformsFromHierarchy(m_Registry, m_CurrentPresentationFrameNumber, InterpolationFactor);
}

void Scene::onAudioSourceDestroyed(entt::registry& Registry, entt::entity DestroyedEntity)
{
	if (m_AudioEngine != nullptr)
	{
		m_AudioEngine->stop(Registry.get<Components::AudioSourceComponent>(DestroyedEntity).m_Voice);
	}
}

StableEntityIdentifier Scene::generateUnusedStableIdentifier()
{
	// A collision is astronomically unlikely with 64 bits, but checking costs one lookup, so never assume
	StableEntityIdentifier NewStableIdentifier{};
	do
	{
		NewStableIdentifier.m_Value = m_StableIdentifierGenerator();
	} while (!NewStableIdentifier.isValid() || m_EntitiesByStableIdentifier.contains(NewStableIdentifier.m_Value));
	return NewStableIdentifier;
}

void Scene::onStableIdentifierAdded(entt::registry& Registry, entt::entity AddedEntity)
{
	const StableEntityIdentifier AddedStableIdentifier = Registry.get<Components::StableIdentifierComponent>(AddedEntity).m_Identifier;
	// emplace refuses an existing key: only possible if someone added the component by hand with a used value
	if (!m_EntitiesByStableIdentifier.emplace(AddedStableIdentifier.m_Value, AddedEntity).second)
	{
		LOGE("Stable identifier {} is already used by another entity: lookups keep finding the first one. Use Scene::createEntity, which never repeats one.",
			formatStableEntityIdentifier(AddedStableIdentifier));
	}
}

void Scene::onStableIdentifierRemoved(entt::registry& Registry, entt::entity RemovedEntity)
{
	const StableEntityIdentifier RemovedStableIdentifier = Registry.get<Components::StableIdentifierComponent>(RemovedEntity).m_Identifier;
	// Only if it really points at this entity (a refused duplicate, see above, never made it into the lookup)
	if (const auto FoundEntity = m_EntitiesByStableIdentifier.find(RemovedStableIdentifier.m_Value);
		FoundEntity != m_EntitiesByStableIdentifier.end() && FoundEntity->second == RemovedEntity)
	{
		m_EntitiesByStableIdentifier.erase(FoundEntity);
	}
}

void Scene::snapInterpolationToCurrentTransforms()
{
	// Every entity with both components: read the current one, overwrite the previous one
	auto EntitiesWithBothTransforms = m_Registry.view<const Components::TransformComponent, Components::PreviousTransformComponent>();

	EntitiesWithBothTransforms.each([](const Components::TransformComponent& CurrentTransform, Components::PreviousTransformComponent& PreviousTransform)
		{
			PreviousTransform.m_LocalPosition = CurrentTransform.m_LocalPosition;
			PreviousTransform.m_LocalRotation = CurrentTransform.m_LocalRotation;
			PreviousTransform.m_LocalScale = CurrentTransform.m_LocalScale;
		});
}

void Scene::updateAudio(const HephaestianSettings& EngineSettings, bool IsWindowActive)
{
	if (m_AudioEngine == nullptr)
	{
		return;
	}

	// Everything in between reaches OpenAL as one batch
	// HRTF: engine-only (it's about the player's headphones, not the scene). Only a change reaches OpenAL.
	const std::optional<Audio::HrtfMode> RequestedHrtfMode = Audio::parseHrtfModeName(EngineSettings.m_AudioHrtfMode);
	if (!RequestedHrtfMode.has_value() && m_LastWarnedHrtfModeName != EngineSettings.m_AudioHrtfMode)
	{
		LOGW("Settings: unknown audioHrtf '{}' (\"auto\", \"on\" or \"off\"), using auto.", EngineSettings.m_AudioHrtfMode);
		m_LastWarnedHrtfModeName = EngineSettings.m_AudioHrtfMode;
	}
	m_AudioEngine->setHrtfMode(RequestedHrtfMode.value_or(Audio::HrtfMode::Automatic));

	m_AudioEngine->beginFrameUpdates();
	const bool IsSilenced = EngineSettings.m_IsAudioMuted || (!IsWindowActive && EngineSettings.m_ShouldMuteAudioWhenUnfocused);
	m_AudioEngine->setOutputGain(IsSilenced ? 0.0f : glm::clamp(m_EnvironmentOverrides.m_AudioVolume.value_or(EngineSettings.m_AudioVolume), 0.0f, 1.0f));
	Systems::updateAudioListener(m_Registry, *m_AudioEngine, m_ActiveCameraEntity);
	Systems::updateAudioSources(m_Registry, *m_AudioEngine);
	m_AudioEngine->endFrameUpdates();
}

void Scene::renderToRenderer(Vulkanised::VulkanRenderer& Renderer)
{
	if (!Systems::submitActiveCameraToRenderer(m_Registry, m_ActiveCameraEntity, Renderer) && !m_HasWarnedAboutMissingActiveCamera)
	{
		LOGW("Scene has no usable active camera, the renderer will keep using its previous/default view.");
		m_HasWarnedAboutMissingActiveCamera = true;
	}

	Systems::buildRenderInstancesFromModelRenderers(m_Registry, Renderer, m_RenderInstancesForCurrentFrame);
	Systems::appendRenderInstancesFromSpriteRenderers(m_Registry, m_RenderInstancesForCurrentFrame);
	Renderer.SubmitFrame(m_RenderInstancesForCurrentFrame);
}

}
