/**
 * @file RollingBallSceneBlock.h
 * @brief The scene file's "rollingBall" (task 2.1), "frictionArea" (task 2.3) and "obstacle" (task 2.4) blocks. Plain data read and written by
 * glaze, like ECS/SceneFile.h.
 *
 * A rolling ball is an entity that is a CHILD of a "terrainMesh" entity with the "regular" triangulation: its "position" is
 * then in the terrain's local frame (z up, metres, after T(-origin)), the frame the simulation works in, and it is drawn with
 * the terrain's rotation. Only x and y of the position are used: the ball is placed on the surface there. Draw it with
 * "primitive": "sphere" (its scale is set from the radius).
 *
 * @code{.json}
 * { "id": "Ball", "parent": "TestRelief", "position": [3, 4, 0], "primitive": "sphere",
 *   "rollingBall": { "radius": 0.25, "initialVelocity": [0, 0, 0], "integration": "notes", "log": true,
 *                    "staticFriction": 0, "kineticFriction": 0, "mass": 1, "colour": [1, 1, 1],
 *                    "trace": { "degree": 2, "stepsPerSample": 12 }, "cliffAngle": 60, "boostImpulse": 0 } }
 * @endcode
 * A friction area: see FrictionArea.h.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSCENEBLOCK_H
#define HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSCENEBLOCK_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "glaze/glaze.hpp"

namespace Hephaestian::BallSimulation
{

/**
 * @brief "trace" inside "rollingBall": the ball's trace as a B-spline curve (task 2.6, see BallTrace.h). Leaving the block
 * out means no trace.
 */
struct SceneFileBallTraceBlock
{
	std::uint32_t m_Degree{ 2 };									///< "degree": d of the B-spline
	std::uint32_t m_StepsPerSample{ 12 };							///< "stepsPerSample": a control point every this many fixed steps (12 = 0.1 s)
	std::optional<std::array<float, 3>> m_Colour;					///< "colour": the beads' colour (RGB, 0 to 1); the ball's complementary colour if left out
};

/**
 * @brief "rollingBall": makes the entity a ball rolling on its parent terrain (see RollingBallPhysics.h).
 */
struct SceneFileRollingBallBlock
{
	double m_RadiusInMetres{ 0.25 };								///< "radius": r (metres)
	std::array<double, 3> m_InitialVelocity{ 0.0, 0.0, 0.0 };		///< "initialVelocity": v0 (m/s, terrain's local frame; the part along the normal is removed)
	std::string m_IntegrationName{ "notes" };						///< "integration": "notes" (eq. 9.17) or "averageVelocity"
	bool m_IsLoggingEnabled{ true };								///< "log": writes the trajectory to a CSV file (see RollingBallSimulation.h)
	double m_StaticFrictionCoefficient{ 0.0 };						///< "staticFriction": mu_s outside every friction area (task 2.3, FrictionArea.h)
	double m_KineticFrictionCoefficient{ 0.0 };						///< "kineticFriction": mu_k outside every friction area
	double m_MassInKilograms{ 1.0 };								///< "mass": kg, only used when balls collide (task 2.5, eqs. 9.25 - 9.28)
	std::array<float, 3> m_Colour{ 1.0f, 1.0f, 1.0f };				///< "colour": the sphere's colour (RGB, 0 to 1), to tell balls apart
	std::optional<SceneFileBallTraceBlock> m_Trace;					///< "trace": its B-spline trace (task 2.6)
	double m_CliffAngleInDegrees{ 60.0 };							///< "cliffAngle": triangles steeper than this are cliffs it bounces off (task 2.7); 90 turns cliffs off
	double m_BoostImpulseInNewtonSeconds{ 0.0 };					///< "boostImpulse": N s given along its motion when Space is pressed (task 2.7 pinball); 0 = not player-controlled
};

/**
 * @brief "frictionArea": a circle of the parent terrain with its own friction coefficients, marked by an overlay (task 2.3,
 * see FrictionArea.h). The entity's "position" is the centre, in the terrain's local frame.
 */
struct SceneFileFrictionAreaBlock
{
	double m_RadiusInMetres{ 3.0 };									///< "radius" (metres)
	double m_StaticFrictionCoefficient{ 0.1 };						///< "staticFriction": mu_s
	double m_KineticFrictionCoefficient{ 0.05 };					///< "kineticFriction": mu_k
	std::array<float, 3> m_Colour{ 0.85f, 0.35f, 0.15f };			///< "colour": the marking's colour (RGB, 0 to 1)
};

/**
 * @brief "obstacle": an upright box on the parent terrain that the ball bounces off (task 2.4, see StaticObstacle.h).
 */
struct SceneFileStaticObstacleBlock
{
	std::array<double, 3> m_SizeInMetres{ 2.0, 0.5, 1.0 };			///< "size": footprint x and y, and z = height above the highest terrain under it (metres)
};

}

/// @cond GLAZE_META
template <>
struct glz::meta<Hephaestian::BallSimulation::SceneFileBallTraceBlock>
{
	using T = Hephaestian::BallSimulation::SceneFileBallTraceBlock;
	static constexpr auto value = glz::object(
		"degree", &T::m_Degree,
		"stepsPerSample", &T::m_StepsPerSample,
		"colour", &T::m_Colour);
};

template <>
struct glz::meta<Hephaestian::BallSimulation::SceneFileRollingBallBlock>
{
	using T = Hephaestian::BallSimulation::SceneFileRollingBallBlock;
	static constexpr auto value = glz::object(
		"radius", &T::m_RadiusInMetres,
		"initialVelocity", &T::m_InitialVelocity,
		"integration", &T::m_IntegrationName,
		"log", &T::m_IsLoggingEnabled,
		"staticFriction", &T::m_StaticFrictionCoefficient,
		"kineticFriction", &T::m_KineticFrictionCoefficient,
		"mass", &T::m_MassInKilograms,
		"colour", &T::m_Colour,
		"trace", &T::m_Trace,
		"cliffAngle", &T::m_CliffAngleInDegrees,
		"boostImpulse", &T::m_BoostImpulseInNewtonSeconds);
};

template <>
struct glz::meta<Hephaestian::BallSimulation::SceneFileFrictionAreaBlock>
{
	using T = Hephaestian::BallSimulation::SceneFileFrictionAreaBlock;
	static constexpr auto value = glz::object(
		"radius", &T::m_RadiusInMetres,
		"staticFriction", &T::m_StaticFrictionCoefficient,
		"kineticFriction", &T::m_KineticFrictionCoefficient,
		"colour", &T::m_Colour);
};

template <>
struct glz::meta<Hephaestian::BallSimulation::SceneFileStaticObstacleBlock>
{
	using T = Hephaestian::BallSimulation::SceneFileStaticObstacleBlock;
	static constexpr auto value = glz::object(
		"size", &T::m_SizeInMetres);
};
/// @endcond

#endif // !HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSCENEBLOCK_H
