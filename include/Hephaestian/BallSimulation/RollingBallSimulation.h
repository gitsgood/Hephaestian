/**
 * @file RollingBallSimulation.h
 * @brief Task 2.1 in the engine: the rolling ball component, the fixed time step, and the trajectory log.
 *
 * FIXED TIME STEP
 * The physics always advances by the same dt = 1/120 s (c_FixedTimeStepInSeconds), whatever the frame rate: the frame's
 * time is added to an accumulator, and as many whole steps as fit are taken (at most c_MaximumStepsPerFrame, so a long
 * frame, e.g. while loading, can't make it fall further and further behind). The same start then always gives the same
 * trajectory, on any computer, at any FPS. Every ball steps together, in lockstep (ball-ball collisions, task 2.5, need that).
 *
 * ONE FIXED STEP, FOR ALL BALLS
 *  1. Every ball takes its own step (RollingBallPhysics.h: notes 9.6, friction, obstacles), and where it started is kept.
 *  2. Every pair of balls on the same terrain is tested and collided (collideBalls below, task 2.5).
 *  3. Every ball's log row is written, and its trace gets a sample if one is due (task 2.6, BallTrace.h).
 *
 * WHERE THE BALL IS
 * The ball entity is a child of its terrain entity (see RollingBallSceneBlock.h), so the simulation's position (terrain's
 * local frame, z up) is written straight into the ball's TransformComponent: the terrain's own transform (the -90 degree
 * rotation around x) takes it to the engine's y-up world like the terrain's vertices.
 *
 * TRAJECTORY LOG (CSV)
 * With "log": true each ball writes one row per time step, from step 0 (the start, at rest) on:
 *     step, time, x, y, z, vx, vy, vz, speed, ax, ay, az, triangle, staticFriction, kineticFriction, event
 * in the terrain's local frame (metres, seconds). staticFriction and kineticFriction are the coefficients of the step's
 * triangle (task 2.3). "event" is "newTriangle" (eqs. 9.29 and 9.18 were applied), "hitObstacle:<name>" (the ball bounced
 * off that obstacle, task 2.4), "hitBall:<name>" (it collided with that ball, task 2.5), "hitCliff:<triangle>" (it bounced off that cliff triangle, task 2.7), "boost" (Space gave it its impulse before this step, task 2.7 pinball), "atRest" (static friction started holding the ball still) or "stoppedAtEdge"; several in one
 * step are separated by ';'.
 *
 * FRICTION AREAS (task 2.3) AND OBSTACLES (task 2.4)
 * Every update, the "frictionArea" and "obstacle" entities are gathered per parent terrain (from their transforms), in
 * registry order, which is the scene file's order for a loaded scene; each ball then gets its own terrain's lists. The first lines start with '#' and say what was simulated (scene, ball, radius, dt, g, integration,
 * frame). Debug builds write to <repo>/BallSimulationLogs, Release builds (which don't know where the repo is) to
 * BallSimulationLogs next to the executable. One file per ball and run: <scene>_<ball>_<date>_<time>.csv.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSIMULATION_H
#define HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSIMULATION_H

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

#include <entt/entt.hpp>
#include <glm/glm.hpp>

#include <optional>
#include <vector>

#include <Vulkanised/Mesh.h>

#include "Hephaestian/BallSimulation/BallCollision.h"
#include "Hephaestian/BallSimulation/BallTrace.h"

namespace Vulkanised { class VulkanRenderer; }
#include "Hephaestian/BallSimulation/RollingBallPhysics.h"
#include "Hephaestian/ECS/Components.h"

namespace Hephaestian::BallSimulation
{

constexpr double c_FixedTimeStepInSeconds{ 1.0 / 120.0 };	///< dt of every physics step
constexpr std::uint32_t c_MaximumStepsPerFrame{ 8 };		///< Steps beyond this in one frame are dropped (the ball slows down instead of freezing the program)

/**
 * @brief A ball rolling on its parent terrain (the parent needs a Components::TerrainMeshComponent with a regular grid).
 */
struct RollingBallComponent
{
	// What the scene file says (kept as is, so saving writes the same scene back)
	double m_RadiusInMetres{ 0.25 };								///< r
	glm::dvec3 m_StartPosition{ 0.0 };								///< The scene file's "position" (only x and y are used)
	glm::dvec3 m_InitialVelocity{ 0.0 };							///< v0
	PositionIntegration m_Integration{ PositionIntegration::NotesEuler };	///< Step 5's formula
	bool m_IsLoggingEnabled{ true };								///< Write the trajectory CSV
	FrictionCoefficients m_BaseFriction;							///< mu_s, mu_k outside every friction area (task 2.3)
	double m_MassInKilograms{ 1.0 };								///< m: only matters when balls collide (eqs. 9.25, 9.26, task 2.5)
	glm::vec3 m_Colour{ 1.0f };										///< The sphere's tint (task 2.5, to tell balls apart)
	std::optional<BallTrace> m_Trace;								///< Its B-spline trace (task 2.6), if the scene file asks for one
	double m_CliffAngleInDegrees{ c_DefaultCliffAngleInDegrees };	///< Triangles steeper than this are cliffs (task 2.7); 90 or more: off
	double m_BoostImpulseInNewtonSeconds{ 0.0 };					///< Pinball (task 2.7): J given along the motion when Space is pressed; 0 = not player-controlled

	// Set by main when Space boosted this ball, cleared once the next step's log row says "boost"
	bool m_HasPendingBoostEvent{ false };

	// While simulating
	RollingBallState m_State;										///< p, v, a, triangle
	bool m_HasBeenPlaced{ false };									///< Put on the terrain yet (done at its first step, once the parent is known)
	bool m_HasFailedToPlace{ false };								///< No terrain under it: it never moves (warned once)
	std::uint64_t m_StepCount{ 0 };									///< Steps taken since it was placed
};

/**
 * @brief Steps every rolling ball of a scene with the fixed time step, and writes their logs. One per Scene.
 */
class RollingBallSimulation
{
public:
	/**
	 * @brief Takes as many fixed steps as the frame's time allows, for every ball, then moves their transforms.
	 * @param Registry The scene's entities.
	 * @param FrameTimeInSeconds The real time since the last frame.
	 * @param SceneName The loaded scene's file name without extension (for the log file names).
	 */
	void update(entt::registry& Registry, double FrameTimeInSeconds, std::string_view SceneName);

	/**
	 * @brief Forgets everything (the scene is being cleared or reloaded): closes the logs, empties the accumulator.
	 */
	void reset();

	/**
	 * @brief Which model the trace beads are drawn with (task 2.6): the sphere primitive (radius 0.5), set when a scene loads.
	 * @param BeadModelIdentifier The renderer's model.
	 */
	void setTraceBeadModelIdentifier(std::uint32_t BeadModelIdentifier) noexcept { m_TraceBeadModelIdentifier = BeadModelIdentifier; }

	/**
	 * @brief Adds every ball's trace beads to this frame's render instances (task 2.6): unlit, in the trace's colour, placed
	 * with the ball's terrain's world transform (the curve is in the terrain's local frame).
	 * @param Registry The scene's entities.
	 * @param Renderer For the bead model's mesh.
	 * @param RenderInstancesToAppendTo This frame's instances.
	 */
	void appendTraceRenderInstances(const entt::registry& Registry, const Vulkanised::VulkanRenderer& Renderer, std::vector<Vulkanised::RenderInstance>& RenderInstancesToAppendTo) const;

private:
	/**
	 * @brief Puts a ball on its terrain (first step), opens its log and writes step 0.
	 * @param Registry The scene's entities.
	 * @param BallEntity The ball.
	 * @param Ball Its component.
	 * @param SceneName For the log's file name.
	 */
	void placeBall(entt::registry& Registry, entt::entity BallEntity, RollingBallComponent& Ball, std::string_view SceneName);

	/**
	 * @brief Writes one CSV row for a ball, if it logs.
	 * @param BallEntity The ball.
	 * @param Ball Its component (after the step).
	 * @param Events What happened in the step.
	 * @param HitObstacleName The obstacle's name if the ball bounced off one (task 2.4), otherwise empty.
	 * @param HitBallName The other ball's name if they collided this step (task 2.5), otherwise empty.
	 */
	void writeLogRow(entt::entity BallEntity, const RollingBallComponent& Ball, const RollingBallStepEvents& Events, std::string_view HitObstacleName,
		std::string_view HitBallName);

	double m_AccumulatedTimeInSeconds{ 0.0 };	///< Real time not simulated yet (less than one step after each update)
	std::optional<std::uint32_t> m_TraceBeadModelIdentifier;	///< The sphere primitive, once a scene has loaded
	std::unordered_map<entt::entity, std::unique_ptr<std::ofstream>> m_LogFilesByBall;	///< Open logs
};

/**
 * @brief Adds the ball's current centre to its trace as a control point and recomputes the beads (task 2.6).
 * @param[in,out] Trace The trace.
 * @param CentrePosition The ball's centre (terrain's local frame).
 */
void addTraceSample(BallTrace& Trace, const glm::dvec3& CentrePosition);

/**
 * @brief Collides two balls that have both just taken a step, if they touched during it (task 2.5, see BallCollision.h
 * for the equations).
 *
 * Detection: eq. 9.22 on the straight paths from where they started the step to where they ended it. Response: both are
 * moved back to where they were at the contact (eqs. 9.19, 9.20), get their new velocities (eqs. 9.25 - 9.28, along d
 * between their centres there), and then finish the step from there with them, (1 - t) dt. Since a ball never flies
 * (notes 9.9), each new velocity also loses any part along its own triangle's normal: when the balls are on differently
 * tilted triangles d isn't quite in either plane, and that part (a small loss of energy) is dropped; on a shared plane
 * nothing is lost.
 * @param[in,out] FirstBall One ball (its state is the end of the step).
 * @param FirstStartPosition Its centre at the start of the step (P0).
 * @param[in,out] SecondBall The other.
 * @param SecondStartPosition Its centre at the start of the step (Q0).
 * @return True if they collided.
 */
bool collideBalls(RollingBallComponent& FirstBall, const glm::dvec3& FirstStartPosition, RollingBallComponent& SecondBall, const glm::dvec3& SecondStartPosition);

/**
 * @brief An obstacle entity as the physics sees it (task 2.4): centre = its position, half sizes = half its "size", angle
 * = where its rotation turns the x axis, seen from above.
 * @param ObstacleComponent Its "obstacle" block.
 * @param ObstacleTransform Its transform (local to the terrain).
 * @return The box.
 */
[[nodiscard]] StaticObstacle makeStaticObstacle(const StaticObstacleComponent& ObstacleComponent, const Components::TransformComponent& ObstacleTransform);

/**
 * @brief Where trajectory logs go: <repo>/BallSimulationLogs in Debug builds, BallSimulationLogs next to the exe otherwise.
 * @return The folder (not necessarily created yet).
 */
[[nodiscard]] std::filesystem::path getBallSimulationLogDirectory();

}

#endif // !HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSIMULATION_H
