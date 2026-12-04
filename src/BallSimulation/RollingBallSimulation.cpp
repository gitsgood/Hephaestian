/**
 * @file RollingBallSimulation.cpp
 * @brief The fixed time step loop over every rolling ball, placing them on their terrain, and the CSV trajectory logs.
 */
#include "Hephaestian/BallSimulation/RollingBallSimulation.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <system_error>

#include <Vulkanised/Logger.h>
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

	// As many fixed steps as the accumulated time allows
	m_AccumulatedTimeInSeconds += std::max(FrameTimeInSeconds, 0.0);
	std::uint32_t StepsThisFrame{ 0 };
	while (m_AccumulatedTimeInSeconds >= c_FixedTimeStepInSeconds && StepsThisFrame < c_MaximumStepsPerFrame)
	{
		for (const auto [BallEntity, Ball] : RollingBalls.each())
		{
			if (!Ball.m_HasBeenPlaced || Ball.m_State.m_IsStopped)
			{
				continue;
			}
			const Assets::RegularTerrainGrid* TerrainGrid = findParentTerrainGrid(Registry, BallEntity);
			if (TerrainGrid == nullptr)
			{
				continue;	// The terrain went away
			}

			const RollingBallStepEvents StepEvents = stepRollingBall(Ball.m_State, *TerrainGrid, Ball.m_RadiusInMetres, c_FixedTimeStepInSeconds, Ball.m_Integration);
			++Ball.m_StepCount;
			writeLogRow(BallEntity, Ball, StepEvents);
			if (StepEvents.m_HasStoppedAtTerrainEdge)
			{
				LOG("Rolling ball '{}' reached the edge of the terrain after {:.3f} s and stopped.", Registry.get<Components::NameComponent>(BallEntity).m_EntityName,
					static_cast<double>(Ball.m_StepCount) * c_FixedTimeStepInSeconds);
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
	*LogFile << "# Terrain's local frame: z up, metres, seconds. Position = the ball's centre. Event: newTriangle (eqs. 9.29 and 9.18 applied), stoppedAtEdge\n";
	*LogFile << "step,time,x,y,z,vx,vy,vz,speed,ax,ay,az,triangle,event\n";
	m_LogFilesByBall[BallEntity] = std::move(LogFile);
	LOG("Rolling ball '{}' logs its trajectory to {}", BallName, LogFilePath.string());
	writeLogRow(BallEntity, Ball, {});	// Step 0: the start
}

void RollingBallSimulation::writeLogRow(entt::entity BallEntity, const RollingBallComponent& Ball, const RollingBallStepEvents& Events)
{
	const auto FoundLogFile = m_LogFilesByBall.find(BallEntity);
	if (FoundLogFile == m_LogFilesByBall.end())
	{
		return;
	}

	const RollingBallState& State = Ball.m_State;
	const std::string_view EventName = Events.m_HasStoppedAtTerrainEdge ? "stoppedAtEdge" : (Events.m_HasRolledOntoNewTriangle ? "newTriangle" : "");
	*FoundLogFile->second << std::format("{},{:.6f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{:.9f},{},{}\n", Ball.m_StepCount,
		static_cast<double>(Ball.m_StepCount) * c_FixedTimeStepInSeconds, State.m_CentrePosition.x, State.m_CentrePosition.y, State.m_CentrePosition.z,
		State.m_Velocity.x, State.m_Velocity.y, State.m_Velocity.z, glm::length(State.m_Velocity), State.m_Acceleration.x, State.m_Acceleration.y,
		State.m_Acceleration.z, State.m_TriangleIndex.value_or(0), EventName);
}

}
