/**
 * @file RollingBallSceneBlock.h
 * @brief The scene file's "rollingBall" block (task 2.1). Plain data read and written by glaze, like ECS/SceneFile.h.
 *
 * A rolling ball is an entity that is a CHILD of a "terrainMesh" entity with the "regular" triangulation: its "position" is
 * then in the terrain's local frame (z up, metres, after T(-origin)), the frame the simulation works in, and it is drawn with
 * the terrain's rotation. Only x and y of the position are used: the ball is placed on the surface there. Draw it with
 * "primitive": "sphere" (its scale is set from the radius).
 *
 * @code{.json}
 * { "id": "Ball", "parent": "TestRelief", "position": [3, 4, 0], "primitive": "sphere",
 *   "rollingBall": { "radius": 0.25, "initialVelocity": [0, 0, 0], "integration": "notes", "log": true } }
 * @endcode
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSCENEBLOCK_H
#define HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSCENEBLOCK_H

#include <array>
#include <string>

#include "glaze/glaze.hpp"

namespace Hephaestian::BallSimulation
{

/**
 * @brief "rollingBall": makes the entity a ball rolling on its parent terrain (see RollingBallPhysics.h).
 */
struct SceneFileRollingBallBlock
{
	double m_RadiusInMetres{ 0.25 };								///< "radius": r (metres)
	std::array<double, 3> m_InitialVelocity{ 0.0, 0.0, 0.0 };		///< "initialVelocity": v0 (m/s, terrain's local frame; the part along the normal is removed)
	std::string m_IntegrationName{ "notes" };						///< "integration": "notes" (eq. 9.17) or "averageVelocity"
	bool m_IsLoggingEnabled{ true };								///< "log": writes the trajectory to a CSV file (see RollingBallSimulation.h)
};

}

/// @cond GLAZE_META
template <>
struct glz::meta<Hephaestian::BallSimulation::SceneFileRollingBallBlock>
{
	using T = Hephaestian::BallSimulation::SceneFileRollingBallBlock;
	static constexpr auto value = glz::object(
		"radius", &T::m_RadiusInMetres,
		"initialVelocity", &T::m_InitialVelocity,
		"integration", &T::m_IntegrationName,
		"log", &T::m_IsLoggingEnabled);
};
/// @endcond

#endif // !HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLSCENEBLOCK_H
