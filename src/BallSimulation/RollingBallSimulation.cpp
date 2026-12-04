/**
 * @file RollingBallSimulation.cpp
 * @brief The fixed time step loop over every rolling ball, placing them on their terrain, and the CSV trajectory logs.
 */
#include "Hephaestian/BallSimulation/RollingBallSimulation.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <format>
#include <system_error>

#include <glm/gtc/matrix_transform.hpp>

#include <Vulkanised/Logger.h>
#include <Vulkanised/VulkanRenderer.h>
#include <Vulkanised/utils/FileUtils.h>

#include "Hephaestian/ECS/Components.h"

namespace Hephaestian::BallSimulation
{

namespace
{
	/**
	 * @brief The regular grid of a ball's parent terrain.
	 * @param Registry The scene's entities.
	 * @param BallEntity The ball.
	 * @return The grid, or nullptr if the ball has no parent, or the parent isn't a regular terrain mesh.
	 */
	[[nodiscard]] const Assets::RegularTerrainGrid* findParentTerrainGrid(const entt::registry& Registry, entt::entity BallEntity)
	{
		const auto* BallParent = Registry.try_get<Components::ParentEntityComponent>(BallEntity);
		if (BallParent == nullptr || !Registry.valid(BallParent->m_ParentEntity))
		{
			return nullptr;
		}
		const auto* ParentTerrain = Registry.try_get<Components::TerrainMeshComponent>(BallParent->m_ParentEntity);
		return ParentTerrain != nullptr ? ParentTerrain->m_RegularGrid.get() : nullptr;
	}

	/**
	 * @brief A name that is safe in a file name (letters, digits, '-' and '_' kept, everything else becomes '_').
	 * @param Name Any text.
	 * @return The safe version.
	 */
	[[nodiscard]] std::string makeFileNameSafe(std::string_view Name)
	{
		std::string SafeName{ Name };
		std::replace_if(SafeName.begin(), SafeName.end(), [](unsigned char Character) { return std::isalnum(Character) == 0 && Character != '-' && Character != '_'; }, '_');
		return SafeName.empty() ? std::string{ "Unnamed" } : SafeName;
	}

	/**
	 * @brief Copies the simulation's position into the entity's transform (the parent terrain's local frame).
	 * @param Registry The scene's entities.
	 * @param BallEntity The ball.
	 * @param Ball Its component.
	 */
	void writeBallTransform(entt::registry& Registry, entt::entity BallEntity, const RollingBallComponent& Ball)
	{
		if (auto* BallTransform = Registry.try_get<Components::TransformComponent>(BallEntity))
		{
			BallTransform->m_LocalPosition = glm::vec3(Ball.m_State.m_CentrePosition);	// Small local coordinates: float is plenty here
		}
	}
}

std::filesystem::path getBallSimulationLogDirectory()
{
#ifdef HEPHAESTIAN_SOURCE_ASSETS_DIRECTORY
	// Debug builds know the repository: <repo>/assets -> <repo>/BallSimulationLogs
	return std::filesystem::path{ HEPHAESTIAN_SOURCE_ASSETS_DIRECTORY }.parent_path() / "BallSimulationLogs";
#else
	return Vulkanised::Utilities::File::getRuntimeAssetsDirectory().parent_path() / "BallSimulationLogs";
#endif
}

void RollingBallSimulation::reset()
{
	m_LogFilesByBall.clear();	// Closing the streams flushes them
	m_AccumulatedTimeInSeconds = 0.0;
}

void RollingBallSimulation::update(entt::registry& Registry, double FrameTimeInSeconds, std::string_view SceneName)
{
	auto RollingBalls = Registry.view<RollingBallComponent>();
	if (RollingBalls.begin() == RollingBalls.end())
	{
		m_AccumulatedTimeInSeconds = 0.0;	// Nothing to simulate: don't save up time for a ball added later
		return;
	}

	// Balls not placed yet: put on their terrain now (their parent is only known once the whole scene is loaded)
	for (const auto [BallEntity, Ball] : RollingBalls.each())
	{
		if (!Ball.m_HasBeenPlaced && !Ball.m_HasFailedToPlace)
		{
			placeBall(Registry, BallEntity, Ball, SceneName);
		}
	}

	// Every terrain's friction areas (task 2.3) and obstacles (task 2.4). They can't move during the steps, so once per
	// update is enough.
	struct TerrainSurroundings
	{
		std::vector<FrictionArea> m_FrictionAreas;
		std::vector<StaticObstacle> m_Obstacles;
		std::vector<entt::entity> m_ObstacleEntities;	///< Same order as m_Obstacles (for the log)
	};
	std::unordered_map<entt::entity, TerrainSurroundings> SurroundingsByTerrain;
	for (const auto [AreaEntity, AreaComponent] : Registry.view<const FrictionAreaComponent>().each())
	{
		const auto* AreaParent = Registry.try_get<Components::ParentEntityComponent>(AreaEntity);
		const auto* AreaTransform = Registry.try_get<Components::TransformComponent>(AreaEntity);
		if (AreaParent != nullptr && AreaTransform != nullptr)
		{
			SurroundingsByTerrain[AreaParent->m_ParentEntity].m_FrictionAreas.push_back(
				FrictionArea{ glm::dvec2(AreaTransform->m_LocalPosition), AreaComponent.m_RadiusInMetres, AreaComponent.m_Coefficients });
		}
	}
	for (const auto [ObstacleEntity, ObstacleComponent] : Registry.view<const StaticObstacleComponent>().each())
	{
		const auto* ObstacleParent = Registry.try_get<Components::ParentEntityComponent>(ObstacleEntity);
		const auto* ObstacleTransform = Registry.try_get<Components::TransformComponent>(ObstacleEntity);
		if (ObstacleParent != nullptr && ObstacleTransform != nullptr)
		{
			TerrainSurroundings& Surroundings = SurroundingsByTerrain[ObstacleParent->m_ParentEntity];
			Surroundings.m_Obstacles.push_back(makeStaticObstacle(ObstacleComponent, *ObstacleTransform));
			Surroundings.m_ObstacleEntities.push_back(ObstacleEntity);
		}
	}
	// A one-component view iterates its storage newest first: put each list back in the order the entities were created
	// (= the scene file's order), so the last listed friction area wins
	for (auto& [TerrainEntity, Surroundings] : SurroundingsByTerrain)
	{
		std::ranges::reverse(Surroundings.m_FrictionAreas);
		std::ranges::reverse(Surroundings.m_Obstacles);
		std::ranges::reverse(Surroundings.m_ObstacleEntities);
	}

	// As many fixed steps as the accumulated time allows
	m_AccumulatedTimeInSeconds += std::max(FrameTimeInSeconds, 0.0);
	std::uint32_t StepsThisFrame{ 0 };
	while (m_AccumulatedTimeInSeconds >= c_FixedTimeStepInSeconds && StepsThisFrame < c_MaximumStepsPerFrame)
	{
		// 1. Every ball takes its own step (notes 9.6 + friction + obstacles), remembering where it started
		struct SteppedBall
		{
			entt::entity m_Entity{ entt::null };
			RollingBallComponent* m_Ball{ nullptr };
			entt::entity m_TerrainEntity{ entt::null };
			glm::dvec3 m_StartPosition{ 0.0 };	///< P0 of eqs. 9.19 / 9.20
			RollingBallStepEvents m_Events;
			std::string_view m_HitObstacleName;
			std::string_view m_HitBallName;		///< Task 2.5
		};
		std::vector<SteppedBall> SteppedBalls;
		for (const auto [BallEntity, Ball] : RollingBalls.each())
		{
			if (!Ball.m_HasBeenPlaced || Ball.m_State.m_IsStopped)
			{
				continue;	// A ball stopped at the terrain's edge has left the simulation (it doesn't collide either)
			}
			const Assets::RegularTerrainGrid* TerrainGrid = findParentTerrainGrid(Registry, BallEntity);
			if (TerrainGrid == nullptr)
			{
				continue;	// The terrain went away
			}

			static const TerrainSurroundings NoSurroundings{};
			const entt::entity TerrainEntity = Registry.get<Components::ParentEntityComponent>(BallEntity).m_ParentEntity;
			const auto FoundSurroundings = SurroundingsByTerrain.find(TerrainEntity);
			const TerrainSurroundings& Surroundings = FoundSurroundings != SurroundingsByTerrain.end() ? FoundSurroundings->second : NoSurroundings;

			SteppedBall& Stepped = SteppedBalls.emplace_back(SteppedBall{ BallEntity, &Ball, TerrainEntity, Ball.m_State.m_CentrePosition });
			Stepped.m_Events = stepRollingBall(Ball.m_State, *TerrainGrid, Ball.m_RadiusInMetres, c_FixedTimeStepInSeconds, Ball.m_Integration,
				Ball.m_BaseFriction, Surroundings.m_FrictionAreas, Surroundings.m_Obstacles, glm::radians(Ball.m_CliffAngleInDegrees));
			++Ball.m_StepCount;
			if (Stepped.m_Events.m_HitObstacleIndex.has_value())
			{
				Stepped.m_HitObstacleName = Registry.get<Components::NameComponent>(Surroundings.m_ObstacleEntities[Stepped.m_Events.m_HitObstacleIndex.value()]).m_EntityName;
			}
		}

		// 2. Task 2.5: every pair of balls on the same terrain (notes 9.7.4 and 9.7.5)
		for (std::size_t FirstIndex{ 0 }; FirstIndex < SteppedBalls.size(); ++FirstIndex)
		{
			for (std::size_t SecondIndex{ FirstIndex + 1 }; SecondIndex < SteppedBalls.size(); ++SecondIndex)
			{
				SteppedBall& First = SteppedBalls[FirstIndex];
				SteppedBall& Second = SteppedBalls[SecondIndex];
				if (First.m_TerrainEntity == Second.m_TerrainEntity && collideBalls(*First.m_Ball, First.m_StartPosition, *Second.m_Ball, Second.m_StartPosition))
				{
					First.m_HitBallName = Registry.get<Components::NameComponent>(Second.m_Entity).m_EntityName;
					Second.m_HitBallName = Registry.get<Components::NameComponent>(First.m_Entity).m_EntityName;
					LOG("Rolling balls '{}' and '{}' collided after {:.3f} s, now at {:.3f} and {:.3f} m/s.", Second.m_HitBallName, First.m_HitBallName,
						static_cast<double>(First.m_Ball->m_StepCount) * c_FixedTimeStepInSeconds, glm::length(First.m_Ball->m_State.m_Velocity),
						glm::length(Second.m_Ball->m_State.m_Velocity));
				}
			}
		}

		// 3. Logs, once everything in this step has happened
		for (const SteppedBall& Stepped : SteppedBalls)
		{
			const RollingBallComponent& Ball = *Stepped.m_Ball;
			const std::string& BallName = Registry.get<Components::NameComponent>(Stepped.m_Entity).m_EntityName;
			const double ElapsedTimeInSeconds = static_cast<double>(Ball.m_StepCount) * c_FixedTimeStepInSeconds;
			writeLogRow(Stepped.m_Entity, Ball, Stepped.m_Events, Stepped.m_HitObstacleName, Stepped.m_HitBallName);
			Stepped.m_Ball->m_HasPendingBoostEvent = false;	// Task 2.7 pinball: logged once, on the first step after the press

			// Task 2.6: a control point every "stepsPerSample" steps while it moves, and one where it comes to rest or stops
			if (Stepped.m_Ball->m_Trace.has_value())
			{
				BallTrace& Trace = Stepped.m_Ball->m_Trace.value();
				const bool HasJustStopped = Stepped.m_Events.m_HasComeToRest || Stepped.m_Events.m_HasStoppedAtTerrainEdge;
				const bool IsSampleDue = !Ball.m_State.m_IsAtRest && Ball.m_StepCount % Trace.m_Settings.m_StepsPerSample == 0;
				if (HasJustStopped || IsSampleDue)
				{
					addTraceSample(Trace, Ball.m_State.m_CentrePosition);
				}
			}
			if (!Stepped.m_HitObstacleName.empty())
			{
				LOG("Rolling ball '{}' hit obstacle '{}' after {:.3f} s at ({:.3f}, {:.3f}), bouncing off at {:.3f} m/s.", BallName, Stepped.m_HitObstacleName,
					ElapsedTimeInSeconds, Ball.m_State.m_CentrePosition.x, Ball.m_State.m_CentrePosition.y, glm::length(Ball.m_State.m_Velocity));
			}
			if (Stepped.m_Events.m_HitCliffTriangleIndex.has_value())
			{
				LOG("Rolling ball '{}' hit the cliff triangle {} after {:.3f} s at ({:.3f}, {:.3f}), bouncing off at {:.3f} m/s.", BallName, Stepped.m_Events.m_HitCliffTriangleIndex.value(),
					ElapsedTimeInSeconds, Ball.m_State.m_CentrePosition.x, Ball.m_State.m_CentrePosition.y, glm::length(Ball.m_State.m_Velocity));
			}
			if (Stepped.m_Events.m_HasComeToRest)
			{
				LOG("Rolling ball '{}' came to rest after {:.3f} s at ({:.3f}, {:.3f}, {:.3f}) (static friction {}).", BallName, ElapsedTimeInSeconds, Ball.m_State.m_CentrePosition.x,
					Ball.m_State.m_CentrePosition.y, Ball.m_State.m_CentrePosition.z, Ball.m_State.m_FrictionCoefficients.m_StaticCoefficient);
			}
			if (Stepped.m_Events.m_HasStoppedAtTerrainEdge)
			{
				LOG("Rolling ball '{}' reached the edge of the terrain after {:.3f} s and stopped.", BallName, ElapsedTimeInSeconds);
			}
		}
		m_AccumulatedTimeInSeconds -= c_FixedTimeStepInSeconds;
		++StepsThisFrame;
	}
	if (StepsThisFrame == c_MaximumStepsPerFrame)
	{
		m_AccumulatedTimeInSeconds = std::min(m_AccumulatedTimeInSeconds, c_FixedTimeStepInSeconds);	// Drop what couldn't be caught up
	}

	for (const auto [BallEntity, Ball] : RollingBalls.each())
	{
		if (Ball.m_HasBeenPlaced)
		{
			writeBallTransform(Registry, BallEntity, Ball);
		}
	}
}

void RollingBallSimulation::placeBall(entt::registry& Registry, entt::entity BallEntity, RollingBallComponent& Ball, std::string_view SceneName)
{
	const std::string& BallName = Registry.get<Components::NameComponent>(BallEntity).m_EntityName;
	const Assets::RegularTerrainGrid* TerrainGrid = findParentTerrainGrid(Registry, BallEntity);
	if (TerrainGrid == nullptr)
	{
		LOGW("Rolling ball '{}' needs a parent with a \"terrainMesh\" using the \"regular\" triangulation: it won't move.", BallName);
		Ball.m_HasFailedToPlace = true;
		return;
	}

	std::optional<RollingBallState> StartState = placeRollingBallOnTerrain(*TerrainGrid, glm::dvec2(Ball.m_StartPosition), Ball.m_RadiusInMetres);
	if (!StartState.has_value())
	{
		LOGW("Rolling ball '{}' starts at ({:.2f}, {:.2f}), which isn't over its terrain: it won't move.", BallName, Ball.m_StartPosition.x, Ball.m_StartPosition.y);
		Ball.m_HasFailedToPlace = true;
		return;
	}

	// The start velocity has to lie in the start triangle (as eq. 9.18 assumes of every velocity): its part along n is removed
	const glm::dvec3& StartNormal = StartState->m_TriangleUnitNormal;
	StartState->m_Velocity = Ball.m_InitialVelocity - glm::dot(Ball.m_InitialVelocity, StartNormal) * StartNormal;
	Ball.m_State = StartState.value();
	Ball.m_HasBeenPlaced = true;
	Ball.m_StepCount = 0;
	if (Ball.m_Trace.has_value())
	{
		// Task 2.6: the start is the first control point
		Ball.m_Trace->m_ControlPoints.clear();
		Ball.m_Trace->m_BeadPositions.clear();
		addTraceSample(Ball.m_Trace.value(), Ball.m_State.m_CentrePosition);
	}

	// The sphere primitive has radius 0.5: scale 2r draws it at radius r
	if (auto* BallTransform = Registry.try_get<Components::TransformComponent>(BallEntity))
	{
		BallTransform->m_LocalScale = glm::vec3(static_cast<float>(2.0 * Ball.m_RadiusInMetres));
	}
	writeBallTransform(Registry, BallEntity, Ball);
	LOG("Rolling ball '{}' placed at ({:.3f}, {:.3f}, {:.3f}) on triangle {}, radius {} m, integration {}.", BallName, Ball.m_State.m_CentrePosition.x,
		Ball.m_State.m_CentrePosition.y, Ball.m_State.m_CentrePosition.z, Ball.m_State.m_TriangleIndex.value_or(0), Ball.m_RadiusInMetres, getPositionIntegrationName(Ball.m_Integration));

	if (!Ball.m_IsLoggingEnabled)
	{
		return;
	}

	// Its log: <log folder>/<scene>_<ball>_<date>_<time>.csv
	const std::filesystem::path LogDirectory = getBallSimulationLogDirectory();
	std::error_code DirectoryCreationError;
	std::filesystem::create_directories(LogDirectory, DirectoryCreationError);
	const auto CurrentLocalTime = std::chrono::zoned_time{ std::chrono::current_zone(), std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()) };
	const std::filesystem::path LogFilePath = LogDirectory / std::format("{}_{}_{:%Y-%m-%d_%H-%M-%S}.csv", makeFileNameSafe(SceneName), makeFileNameSafe(BallName), CurrentLocalTime);

	auto LogFile = std::make_unique<std::ofstream>(LogFilePath);
	if (!LogFile->is_open())
	{
		LOGW("Couldn't create the rolling ball log {}: the ball rolls without it.", LogFilePath.string());
		return;
	}
	*LogFile << std::format("# Rolling ball '{}', scene '{}', radius {} m, dt {} s, g {} m/s^2, position integration '{}'\n", BallName, SceneName, Ball.m_RadiusInMetres,
		c_FixedTimeStepInSeconds, c_GravitationalAccelerationInMetresPerSecondSquared, getPositionIntegrationName(Ball.m_Integration));
	*LogFile << std::format("# Friction outside areas: static {}, kinetic {}; at rest at or below {} m/s; cliffs steeper than {} degrees; mass {} kg, boost impulse {} N s\n",
		Ball.m_BaseFriction.m_StaticCoefficient, Ball.m_BaseFriction.m_KineticCoefficient, c_RestSpeedThresholdInMetresPerSecond, Ball.m_CliffAngleInDegrees, Ball.m_MassInKilograms,
		Ball.m_BoostImpulseInNewtonSeconds);
	*LogFile << "# Terrain's local frame: z up, metres, seconds. Position = the ball's centre. Event: boost (Space: J along v before the step), newTriangle (eqs. 9.29 and 9.18 applied), hitObstacle:<name> (eq. 9.18 on the obstacle), hitBall:<name> (eqs. 9.22, 9.25 - 9.28), hitCliff:<triangle> (eq. 9.18 on the cliff), atRest, stoppedAtEdge\n";
	*LogFile << "step,time,x,y,z,vx,vy,vz,speed,ax,ay,az,triangle,staticFriction,kineticFriction,event\n";
	m_LogFilesByBall[BallEntity] = std::move(LogFile);
	LOG("Rolling ball '{}' logs its trajectory to {}", BallName, LogFilePath.string());
	writeLogRow(BallEntity, Ball, {}, {}, {});	// Step 0: the start
}

void addTraceSample(BallTrace& Trace, const glm::dvec3& CentrePosition)
{
	Trace.m_ControlPoints.push_back(CentrePosition);
	// The whole curve again: adding a control point moves the clamped end, which changes the last d intervals (local
	// support), and a few thousand de Boor evaluations ten times a second cost next to nothing
	Trace.m_BeadPositions = sampleBSplineCurve(Trace.m_ControlPoints, Trace.m_Settings.m_Degree, c_TraceBeadsPerKnotInterval);
}

void RollingBallSimulation::appendTraceRenderInstances(const entt::registry& Registry, const Vulkanised::VulkanRenderer& Renderer,
	std::vector<Vulkanised::RenderInstance>& RenderInstancesToAppendTo) const
{
	if (!m_TraceBeadModelIdentifier.has_value())
	{
		return;
	}
	const Vulkanised::ModelAsset& BeadModel = Renderer.getModelAsset(m_TraceBeadModelIdentifier.value());
	if (BeadModel.m_Submeshes.empty())
	{
		return;
	}
	const Vulkanised::ModelSubmesh& BeadMesh = BeadModel.m_Submeshes.front();

	for (const auto [BallEntity, Ball] : Registry.view<const RollingBallComponent>().each())
	{
		const auto* BallParent = Registry.try_get<Components::ParentEntityComponent>(BallEntity);
		const auto* TerrainWorldTransform = BallParent != nullptr ? Registry.try_get<Components::WorldTransformComponent>(BallParent->m_ParentEntity) : nullptr;
		if (!Ball.m_Trace.has_value() || Ball.m_Trace->m_BeadPositions.empty() || TerrainWorldTransform == nullptr)
		{
			continue;
		}

		// Beads in the terrain's local frame, like the ball: terrain's world transform x bead position x bead size (the
		// sphere primitive has radius 0.5, so scale 2 x bead radius)
		const float BeadDiameter = static_cast<float>(2.0 * c_TraceBeadRadiusPerBallRadius * Ball.m_RadiusInMetres);
		const glm::mat4 BeadScale = glm::scale(glm::mat4(1.0f), glm::vec3(BeadDiameter));
		const glm::vec4 BeadTint(Ball.m_Trace->m_BeadColour, 1.0f);
		for (const glm::vec3& BeadPosition : Ball.m_Trace->m_BeadPositions)
		{
			Vulkanised::RenderInstance& Bead = RenderInstancesToAppendTo.emplace_back(Vulkanised::RenderInstance{ BeadMesh.m_MeshIdentifier, BeadMesh.m_TextureIdentifier,
				TerrainWorldTransform->m_WorldTransformMatrix * glm::translate(glm::mat4(1.0f), BeadPosition) * BeadScale });
			Bead.m_Flags = Vulkanised::RenderInstanceFlags::c_Unlit;
			Bead.m_Tint = BeadTint;
		}
	}
}

bool collideBalls(RollingBallComponent& FirstBall, const glm::dvec3& FirstStartPosition, RollingBallComponent& SecondBall, const glm::dvec3& SecondStartPosition)
{
	RollingBallState& First = FirstBall.m_State;
	RollingBallState& Second = SecondBall.m_State;

	// Detection: the first contact during this step (eq. 9.22), along each ball's straight path of the step
	const glm::dvec3 FirstDisplacement = First.m_CentrePosition - FirstStartPosition;
	const glm::dvec3 SecondDisplacement = Second.m_CentrePosition - SecondStartPosition;
	const std::optional<double> ContactTime = calculateBallCollisionTime(FirstStartPosition, FirstDisplacement, SecondStartPosition, SecondDisplacement,
		FirstBall.m_RadiusInMetres + SecondBall.m_RadiusInMetres);
	if (!ContactTime.has_value())
	{
		return false;
	}

	// Response at the moment of contact: where they were then (eqs. 9.19, 9.20), d between the centres, eqs. 9.25 - 9.28
	const glm::dvec3 FirstContactPosition = FirstStartPosition + ContactTime.value() * FirstDisplacement;
	const glm::dvec3 SecondContactPosition = SecondStartPosition + ContactTime.value() * SecondDisplacement;
	const glm::dvec3 CentreToCentre = SecondContactPosition - FirstContactPosition;
	const double CentreDistance = glm::length(CentreToCentre);
	if (CentreDistance <= 0.0)
	{
		return false;	// Same centre: no direction to collide along (can't happen with radii > 0 unless placed so)
	}
	const std::optional<std::pair<glm::dvec3, glm::dvec3>> VelocitiesAfter = calculateElasticCollisionVelocities(First.m_Velocity, FirstBall.m_MassInKilograms,
		Second.m_Velocity, SecondBall.m_MassInKilograms, CentreToCentre / CentreDistance);
	if (!VelocitiesAfter.has_value())
	{
		return false;	// Not moving towards each other along d
	}

	// The balls never fly (notes 9.9): each new velocity loses any part along its own triangle's normal (d can be tilted
	// when they're on differently tilted triangles; on a shared plane this removes nothing)
	First.m_Velocity = VelocitiesAfter->first - glm::dot(VelocitiesAfter->first, First.m_TriangleUnitNormal) * First.m_TriangleUnitNormal;
	Second.m_Velocity = VelocitiesAfter->second - glm::dot(VelocitiesAfter->second, Second.m_TriangleUnitNormal) * Second.m_TriangleUnitNormal;

	// Finish the step from the contact: the rest of it, (1 - t) dt, with the new velocities
	const double RemainingTimeInSeconds = (1.0 - ContactTime.value()) * c_FixedTimeStepInSeconds;
	First.m_CentrePosition = FirstContactPosition + RemainingTimeInSeconds * First.m_Velocity;
	Second.m_CentrePosition = SecondContactPosition + RemainingTimeInSeconds * Second.m_Velocity;
	return true;
}

StaticObstacle makeStaticObstacle(const StaticObstacleComponent& ObstacleComponent, const Components::TransformComponent& ObstacleTransform)
{
	// The angle around z: where the box's own x axis points, seen from above (other rotations are ignored: it stays upright)
	const glm::vec3 BoxXAxis = ObstacleTransform.m_LocalRotation * glm::vec3(1.0f, 0.0f, 0.0f);
	return StaticObstacle{ glm::dvec2(ObstacleTransform.m_LocalPosition), 0.5 * glm::dvec2(ObstacleComponent.m_SizeInMetres),
		std::atan2(static_cast<double>(BoxXAxis.y), static_cast<double>(BoxXAxis.x)) };
}

void RollingBallSimulation::writeLogRow(entt::entity BallEntity, const RollingBallComponent& Ball, const RollingBallStepEvents& Events, std::string_view HitObstacleName,
	std::string_view HitBallName)
{
	const auto FoundLogFile = m_LogFilesByBall.find(BallEntity);
	if (FoundLogFile == m_LogFilesByBall.end())
	{
		return;
	}

	const RollingBallState& State = Ball.m_State;
	// One event per row; a step that rolls onto a new triangle and comes to rest there logs "newTriangle;atRest"
	std::string EventNames;
	if (Ball.m_HasPendingBoostEvent) { EventNames += "boost"; }
	if (Events.m_HasRolledOntoNewTriangle) { EventNames += EventNames.empty() ? "newTriangle" : ";newTriangle"; }
	if (Events.m_HitObstacleIndex.has_value()) { EventNames += std::format("{}hitObstacle:{}", EventNames.empty() ? "" : ";", HitObstacleName); }
	if (!HitBallName.empty()) { EventNames += std::format("{}hitBall:{}", EventNames.empty() ? "" : ";", HitBallName); }
	if (Events.m_HitCliffTriangleIndex.has_value()) { EventNames += std::format("{}hitCliff:{}", EventNames.empty() ? "" : ";", Events.m_HitCliffTriangleIndex.value()); }
	if (Events.m_HasComeToRest) { EventNames += EventNames.empty() ? "atRest" : ";atRest"; }
	if (Events.m_HasStoppedAtTerrainEdge) { EventNames += EventNames.empty() ? "stoppedAtEdge" : ";stoppedAtEdge"; }
	*FoundLogFile->second << std::format("{},{:.6f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{},{},{},{}\n", Ball.m_StepCount,
		static_cast<double>(Ball.m_StepCount) * c_FixedTimeStepInSeconds, State.m_CentrePosition.x, State.m_CentrePosition.y, State.m_CentrePosition.z,
		State.m_Velocity.x, State.m_Velocity.y, State.m_Velocity.z, glm::length(State.m_Velocity), State.m_Acceleration.x, State.m_Acceleration.y,
		State.m_Acceleration.z, State.m_TriangleIndex.value_or(0), State.m_FrictionCoefficients.m_StaticCoefficient, State.m_FrictionCoefficients.m_KineticCoefficient, EventNames);
}

}
