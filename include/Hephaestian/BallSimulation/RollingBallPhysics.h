/**
 * @file RollingBallPhysics.h
 * @brief Task 2.1: one time step of a ball rolling on the regular terrain, by Newton's second law (notes chapter 9).
 *
 * Pure functions on plain data: no ECS, no renderer, so every equation can be checked on its own. Frame: the terrain's local
 * frame (z up, metres, after T(-origin)), double precision. Units: metres, seconds, m/s, m/s^2.
 *
 * THE MODEL (notes 9.4 and the simplifications of 9.9)
 * The ball is described by its CENTRE p and velocity v (notes 9.8.3 bases collisions on the centre). Only gravity G = m g
 * and the normal force N of the triangle it rolls on act on it, so (eq. 9.12 into 9.1):
 *
 *     a = (N + G) / m = g [nx nz, ny nz, nz^2 - 1]                                      (eq. 9.14)
 *
 * where n = [nx, ny, nz] is the triangle's unit normal. a is constant on a triangle, parallel to it, and pointing downhill:
 * flat ground (n = k) gives a = 0, a slope at angle alpha gives |a| = g sin(alpha). The mass cancels out. As in 9.9, the ball
 * always rolls or slides on a plane, never bounces and never flies, and there is no friction (that's task 2.3).
 *
 * ONE TIME STEP (algorithm of notes 9.6, Euler's method of 9.5)
 *  1. Find the triangle under the centre with barycentric coordinates (TerrainSurfaceQuery.h).
 *  2. Its normal n = (P1 - P0) x (P2 - P0), normalised.
 *     If it isn't the triangle of the previous step, the ball has rolled onto a new triangle: that's a collision (9.8).
 *     With m the old normal and n the new one, the collision plane's normal is
 *         x = (m + n) / |m + n|                                                         (eq. 9.29)
 *     and the velocity is reflected in it like a ball hitting a wall:
 *         v_after = v - 2 (v . x) x                                                     (eq. 9.18)
 *     Since |m| = |n| = 1, x . n = |m + n| / 2, and v lies in the old plane (v . m = 0), which gives v_after . n = 0: the
 *     reflected velocity lies exactly in the new triangle's plane, with the same speed. Then the position is corrected along
 *     the new normal so the centre is at distance r from the new plane: p += (r - y) n, with y = (p - P0) . n (9.8,
 *     "Correcting the position").
 *  3. a from eq. 9.14.
 *  4. v_{k+1} = v_k + a dt                                                               (eq. 9.16)
 *  5. p_{k+1} = p_k + v_k dt                                                             (eq. 9.17)
 *     or, as the comparison option, with the average velocity of the step (notes 9.5, right after eq. 9.17):
 *     p_{k+1} = p_k + (v_k + v_{k+1}) / 2 dt = p_k + v_k dt + 1/2 a dt^2  (exact while a is constant).
 *  If the new centre isn't over the terrain anymore, the ball stops where it was instead (exam decision: it stops at the edge).
 *
 * Steps 6 and 7 of 9.6 (the ball's rotation) only change how it looks, not where it goes, and aren't part of this file.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLPHYSICS_H
#define HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLPHYSICS_H

#include <cstdint>
#include <optional>
#include <string_view>

#include <glm/glm.hpp>

#include "Hephaestian/Assets/TerrainMesh.h"
#include "Hephaestian/BallSimulation/TerrainSurfaceQuery.h"

namespace Hephaestian::BallSimulation
{

constexpr double c_GravitationalAccelerationInMetresPerSecondSquared{ 9.81 };	///< g (notes 9.1)

/**
 * @brief How the position is updated (step 5).
 */
enum class PositionIntegration : int
{
	NotesEuler = 0,		///< "notes": p_{k+1} = p_k + v_k dt (eq. 9.17), what the exam asks for
	AverageVelocity,	///< "averageVelocity": p_{k+1} = p_k + (v_k + v_{k+1}) / 2 dt (notes 9.5, for comparison)
	Count				///< How many there are (not an integration)
};

/**
 * @brief Reads an integration's scene file name.
 * @param IntegrationName "notes" or "averageVelocity".
 * @return The integration, or std::nullopt for anything else.
 */
[[nodiscard]] std::optional<PositionIntegration> parsePositionIntegrationName(std::string_view IntegrationName);
/**
 * @brief An integration's scene file name.
 * @param Integration The integration.
 * @return "notes" or "averageVelocity".
 */
[[nodiscard]] std::string_view getPositionIntegrationName(PositionIntegration Integration);

/**
 * @brief Everything that changes while a ball rolls.
 */
struct RollingBallState
{
	glm::dvec3 m_CentrePosition{ 0.0 };					///< p: the ball's centre (local frame, z up, metres)
	glm::dvec3 m_Velocity{ 0.0 };						///< v (m/s)
	glm::dvec3 m_Acceleration{ 0.0 };					///< a of the last step (m/s^2), eq. 9.14
	std::optional<std::uint32_t> m_TriangleIndex;		///< The triangle the velocity lies in (the "old index" of the notes)
	glm::dvec3 m_TriangleUnitNormal{ 0.0, 0.0, 1.0 };	///< Its normal (the "old normal" m of eq. 9.29)
	bool m_IsStopped{ false };							///< Stopped at the terrain's edge: never moves again
};

/**
 * @brief What happened during one step (for the log).
 */
struct RollingBallStepEvents
{
	bool m_HasRolledOntoNewTriangle{ false };	///< Step 2's collision with the new triangle happened (eqs. 9.29, 9.18)
	bool m_HasStoppedAtTerrainEdge{ false };	///< The step would have left the terrain: the ball stopped
};

/**
 * @brief The acceleration on a triangle: a = g [nx nz, ny nz, nz^2 - 1] (eq. 9.14).
 * @param UnitNormal n, |n| = 1.
 * @param GravitationalAcceleration g (m/s^2).
 * @return a (m/s^2).
 */
[[nodiscard]] glm::dvec3 calculateRollingBallAcceleration(const glm::dvec3& UnitNormal, double GravitationalAcceleration = c_GravitationalAccelerationInMetresPerSecondSquared);

/**
 * @brief The normal of the collision plane between two triangles: x = (m + n) / |m + n| (eq. 9.29).
 * @param OldUnitNormal m.
 * @param NewUnitNormal n.
 * @return x (the angle between x and m equals the angle between x and n).
 */
[[nodiscard]] glm::dvec3 calculateCollisionPlaneUnitNormal(const glm::dvec3& OldUnitNormal, const glm::dvec3& NewUnitNormal);

/**
 * @brief A velocity reflected in a plane: v_after = v - 2 (v . x) x (eq. 9.18).
 * @param Velocity v.
 * @param PlaneUnitNormal x.
 * @return v_after.
 */
[[nodiscard]] glm::dvec3 reflectVelocityInPlane(const glm::dvec3& Velocity, const glm::dvec3& PlaneUnitNormal);

/**
 * @brief Puts a ball at rest on the terrain at a given (x, y), its centre at distance r from the triangle's plane.
 *
 * x and y are kept as they are (they're what the scene file asks for), z is the surface height there plus r / nz, which is
 * the height that puts the centre at distance r from the plane along its normal.
 * @param Grid The regular terrain.
 * @param StartXY Where the ball starts (local frame).
 * @param RadiusInMetres r.
 * @return The state (on its triangle, at rest), or std::nullopt if (x, y) isn't over the terrain.
 */
[[nodiscard]] std::optional<RollingBallState> placeRollingBallOnTerrain(const Assets::RegularTerrainGrid& Grid, const glm::dvec2& StartXY, double RadiusInMetres);

/**
 * @brief Advances a ball by one time step (the whole algorithm in the file's description).
 * @param[in,out] State The ball.
 * @param Grid The regular terrain it rolls on.
 * @param RadiusInMetres r.
 * @param TimeStepInSeconds dt.
 * @param Integration How the position is updated (step 5).
 * @param GravitationalAcceleration g (m/s^2).
 * @return What happened.
 */
RollingBallStepEvents stepRollingBall(RollingBallState& State, const Assets::RegularTerrainGrid& Grid, double RadiusInMetres, double TimeStepInSeconds,
	PositionIntegration Integration, double GravitationalAcceleration = c_GravitationalAccelerationInMetresPerSecondSquared);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLPHYSICS_H
