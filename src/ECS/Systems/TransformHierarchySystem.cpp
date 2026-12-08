/**
 * @file TransformHierarchySystem.cpp
 * @brief Resolving world transforms through the parent chain, each entity once per pass: the simulation's (per tick)
 * and the interpolated one for drawing (per frame).
 */
#include "Hephaestian/ECS/Systems/TransformHierarchySystem.h"

#include <Vulkanised/Logger.h>

#include "Hephaestian/ECS/Components.h"

namespace Hephaestian::Systems
{

namespace
{
	/// Scene::attachEntityToParent already refuses cycles, this is only the last line of defence against a hand-made one
	constexpr std::uint32_t c_MaximumHierarchyDepthBeforeAssumingACycle{ 256 };

	/**
	 * @brief Resolves one entity's world matrix, resolving its parents first if they haven't been this pass.
	 *
	 * Shared by both passes. What differs between them is passed in:
	 * @tparam ResultComponentType Where the result goes: WorldTransformComponent or RenderTransformComponent (both have
	 * m_WorldTransformMatrix and m_FrameNumberOfLastUpdate).
	 * @tparam CalculateLocalMatrixFunctionType Anything callable as glm::mat4(entt::entity), usually a lambda.
	 * @param Registry The scene's entities.
	 * @param EntityToResolve The entity (it has a TransformComponent and a ResultComponentType).
	 * @param CurrentPassNumber This pass's number.
	 * @param CurrentHierarchyDepth How many parents deep this call is (past the limit, it's treated as a cycle).
	 * @param CalculateLocalMatrixOfEntity Gives an entity's local matrix.
	 * @return The entity's world matrix, now up to date.
	 */
	template <typename ResultComponentType, typename CalculateLocalMatrixFunctionType>
	const glm::mat4& resolveHierarchyTransformOfEntity(entt::registry& Registry, entt::entity EntityToResolve, std::uint64_t CurrentPassNumber, std::uint32_t CurrentHierarchyDepth, const CalculateLocalMatrixFunctionType& CalculateLocalMatrixOfEntity)
	{
		auto& ResultOfEntity = Registry.get<ResultComponentType>(EntityToResolve);
		if (ResultOfEntity.m_FrameNumberOfLastUpdate == CurrentPassNumber)
		{
			return ResultOfEntity.m_WorldTransformMatrix;
		}

		const glm::mat4 LocalTransformMatrix = CalculateLocalMatrixOfEntity(EntityToResolve);

		glm::mat4 ParentWorldTransformMatrix{ 1.0f };
		if (const auto* ParentOfEntity = Registry.try_get<Components::ParentEntityComponent>(EntityToResolve))
		{
			const entt::entity ParentEntity = ParentOfEntity->m_ParentEntity;
			const bool IsParentUsable = Registry.valid(ParentEntity) && Registry.all_of<Components::TransformComponent, ResultComponentType>(ParentEntity);

			if (IsParentUsable && CurrentHierarchyDepth < c_MaximumHierarchyDepthBeforeAssumingACycle)
			{
				ParentWorldTransformMatrix = resolveHierarchyTransformOfEntity<ResultComponentType>(Registry, ParentEntity, CurrentPassNumber, CurrentHierarchyDepth + 1, CalculateLocalMatrixOfEntity);
			}
			else if (CurrentHierarchyDepth >= c_MaximumHierarchyDepthBeforeAssumingACycle)
			{
				LOGW("Transform hierarchy deeper than {} levels, assuming a parenting cycle and treating entity {} as a root.", c_MaximumHierarchyDepthBeforeAssumingACycle, entt::to_integral(EntityToResolve));
			}
			// An invalid parent just means the entity behaves like a root, no need to make noise about it every frame
		}

		ResultOfEntity.m_FrameNumberOfLastUpdate = CurrentPassNumber;
		ResultOfEntity.m_WorldTransformMatrix = ParentWorldTransformMatrix * LocalTransformMatrix;
		return ResultOfEntity.m_WorldTransformMatrix;
	}

	/**
	 * @brief An entity's local matrix, blended between where it was at the start of the tick and where it is now.
	 * @param Registry The scene's entities.
	 * @param Entity The entity (it has a TransformComponent; without a PreviousTransformComponent it isn't blended).
	 * @param InterpolationFactor 0 = previous, 1 = current.
	 * @return The local matrix to draw it with.
	 */
	[[nodiscard]] glm::mat4 calculateInterpolatedLocalTransformMatrix(const entt::registry& Registry, entt::entity Entity, float InterpolationFactor)
	{
		const auto& CurrentTransform = Registry.get<Components::TransformComponent>(Entity);
		const auto* PreviousTransform = Registry.try_get<Components::PreviousTransformComponent>(Entity);
		if (PreviousTransform == nullptr)
		{
			return CurrentTransform.calculateLocalTransformMatrix();	// Made straight on the registry: nothing to blend from
		}

		// Blend the parts, not the matrices (blending two rotation matrices doesn't give a rotation), then reuse the
		// existing matrix code on the result
		Components::TransformComponent InterpolatedTransform = CurrentTransform;
		InterpolatedTransform.m_LocalPosition = glm::mix(PreviousTransform->m_LocalPosition, CurrentTransform.m_LocalPosition, InterpolationFactor);
		InterpolatedTransform.m_LocalRotation = glm::slerp(PreviousTransform->m_LocalRotation, CurrentTransform.m_LocalRotation, InterpolationFactor);
		InterpolatedTransform.m_LocalScale = glm::mix(PreviousTransform->m_LocalScale, CurrentTransform.m_LocalScale, InterpolationFactor);
		return InterpolatedTransform.calculateLocalTransformMatrix();
	}
}

void updateWorldTransformsFromHierarchy(entt::registry& Registry, std::uint64_t CurrentFrameNumber)
{
	// The simulation's truth: local matrices straight from TransformComponent
	const auto CalculateCurrentLocalMatrix = [&Registry](entt::entity Entity)
		{
			return Registry.get<Components::TransformComponent>(Entity).calculateLocalTransformMatrix();
		};

	auto EntitiesWithTransforms = Registry.view<Components::TransformComponent, Components::WorldTransformComponent>();
	for (const entt::entity CurrentEntity : EntitiesWithTransforms)
	{
		resolveHierarchyTransformOfEntity<Components::WorldTransformComponent>(Registry, CurrentEntity, CurrentFrameNumber, 0, CalculateCurrentLocalMatrix);
	}
}

void updateRenderTransformsFromHierarchy(entt::registry& Registry, std::uint64_t CurrentPresentationFrameNumber, float InterpolationFactor)
{
	// What gets drawn: local matrices blended between the last two ticks
	const auto CalculateInterpolatedLocalMatrix = [&Registry, InterpolationFactor](entt::entity Entity)
		{
			return calculateInterpolatedLocalTransformMatrix(Registry, Entity, InterpolationFactor);
		};

	auto EntitiesWithTransforms = Registry.view<Components::TransformComponent, Components::RenderTransformComponent>();
	for (const entt::entity CurrentEntity : EntitiesWithTransforms)
	{
		resolveHierarchyTransformOfEntity<Components::RenderTransformComponent>(Registry, CurrentEntity, CurrentPresentationFrameNumber, 0, CalculateInterpolatedLocalMatrix);
	}
}

}