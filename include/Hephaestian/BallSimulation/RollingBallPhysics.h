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
 * always rolls or slides on a plane, never bounces and never flies.
 *
 * FRICTION (task 2.3, Coulomb friction: OpenStax University Physics Vol. 1, section 6.2; coefficients in FrictionArea.h)
 * The normal force's size is |N| = m g cos(alpha) = m g nz (eqs. 9.12, 9.13), so per unit mass the friction is mu g nz.
 *  - Sliding (|v| > eps): kinetic friction against the velocity, f_k = mu_k N:
 *        a = (eq. 9.14) - mu_k g nz v / |v|
 *    If a step's friction would turn the velocity around (v_{k+1} . v_k <= 0), the ball stops instead: friction can slow
 *    a ball down to 0, never push it backwards.
 *  - At rest (|v| <= eps): static friction holds it while the force needed, the pull along the slope m |a_9.14| = m g sin(alpha),
 *    is at most f_s,max = mu_s N = mu_s m g cos(alpha), i.e. while tan(alpha) <= mu_s. Then v = a = 0 and it doesn't move.
 *    Otherwise it starts sliding downhill (along a_9.14) with kinetic friction against that direction.
 *  eps = c_RestSpeedThresholdInMetresPerSecond is our own numerical choice, not from a source: Euler's steps change v by a
 *  whole a dt at a time, so v practically never lands on exactly 0, and "at rest" needs a small window around it.
 *  With both coefficients 0 this is exactly task 2.1's frictionless ball.
 *
 *  KNOWN LIMITATION: a ball in a small dip never counts as at rest. The ball touches one plane at a time (notes 9.9), so
 *  in a dip whose triangles are each too steep for mu_s (tan(alpha) > mu_s on every one of them), every triangle pulls it
 *  back toward the dip's lowest vertex: it overshoots by a few millimetres, the next triangle pulls it back, and so on. A
 *  real ball there touches both slopes at once and their normal forces cancel the pull, which this model can't express.
 *  The speed swings around a few cm/s, never down to eps, and the energy stays level (friction's loss matches the gain of
 *  the concave crossings, see the position correction in step 2). On screen the ball looks still (it moves +-5 mm), but
 *  the log never says "atRest". Seen in BallTestBaseFriction.scene.json (mu_s 0.1, mu_k 0.05, no friction area): from
 *  12 s on the ball stays within 5 mm of (-6, 4), crossing between 5 triangles 544 times in 18 s. Left as is by decision
 *  (2026-12-04): documented rather than worked around.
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
 *  3. a from eq. 9.14, plus friction (see FRICTION above) with this triangle's coefficients (FrictionArea.h).
 *  4. v_{k+1} = v_k + a dt                                                               (eq. 9.16)
 *  5. p_{k+1} = p_k + v_k dt                                                             (eq. 9.17)
 *     or, as the comparison option, with the average velocity of the step (notes 9.5, right after eq. 9.17):
 *     p_{k+1} = p_k + (v_k + v_{k+1}) / 2 dt = p_k + v_k dt + 1/2 a dt^2  (exact while a is constant).
 *  6. Static obstacles (task 2.4): if the new centre is within r of an obstacle, the velocity is reflected (eq. 9.18) and
 *     the centre moved back out (notes 9.7, details in StaticObstacle.h).
 *  If the new centre isn't over the terrain anymore, the ball stops where it was instead (exam decision: it stops at the edge).
 *  7. Cliffs (task 2.7, see CLIFFS below): if the new centre is over a cliff triangle the ball is moving into, it bounces
 *     off it instead of moving.
 *
 * CLIFFS (task 2.7, our own extension; the response is the obstacle's, notes 9.7 and eq. 9.18)
 * Step 2 treats every crossing as rolling over an edge, so a ball reaching a steep wall of the terrain (a quarry's face)
 * would simply roll up it. Here, a triangle is a CLIFF when its steepness alpha = arccos(nz) is more than the ball's cliff
 * angle ("cliffAngle" in the scene file, 60 degrees by default). When a step would take the centre from a triangle that is
 * not a cliff onto a different triangle that is one, and the velocity points into that cliff (v . n_cliff < 0):
 *  - the ball doesn't move this step (p_{k+1} = p_k),
 *  - its velocity is reflected (eq. 9.18) in the cliff's normal projected into the current triangle's plane (as for an
 *    obstacle's wall, StaticObstacle.h), which keeps it in that plane at the same speed: v_after = v - 2 (v . c) c, with
 *    c = (n_cliff - (n_cliff . m) m) / |...| and m the current triangle's normal.
 *  (v lies in the current plane, so v . c has the same sign as v . n_cliff.)
 *  Not cliffs: rolling OVER a cliff's top edge (the face's normal leans the way the ball goes, v . n_cliff > 0: it follows
 *  the face down as before, it never flies, 9.9), and moving on from a cliff triangle the ball is already on (it rolls down
 *  it as on any triangle). Decisions (2026-12-04): the threshold is on the new triangle's own steepness, there is no early
 *  detection, and the threshold belongs to the ball. A cliff angle of 90 degrees or more turns cliffs off.
 *  KNOWN EFFECT: detection uses the centre (like 9.8.3), so the ball's body can overlap the cliff face by up to r before
 *  it bounces.
 *  WHY IT'S NEEDED (TerrainCliff.scene.json, ball r = 1 m at 11.8 m/s into an 85 degree face of the quarry): with cliffs off
 *  ("cliffAngle": 90) the ball doesn't climb the face either. Step 2's position correction p += (r - y) n pushes the centre
 *  along the face's almost horizontal normal, about 1 m back over the triangle it came from, so it jitters between the two
 *  every few steps (newTriangle on 26948, then 26574, repeatedly, z rising at most 0.2 m). With cliffs on (60 degrees) it
 *  bounces once ("hitCliff:26948" at 1.033 s, vy 11.6 -> -11.6 m/s, |v| kept) and rolls away.
 *
 * Steps 6 and 7 of 9.6 (the ball's rotation) only change how it looks, not where it goes, and aren't part of this file.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLPHYSICS_H
#define HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLPHYSICS_H

#include <cstdint>
#include <optional>
#include <string_view>

#include <glm/glm.hpp>

#include <span>

#include "Hephaestian/Assets/TerrainMesh.h"
#include "Hephaestian/BallSimulation/FrictionArea.h"
#include "Hephaestian/BallSimulation/StaticObstacle.h"
#include "Hephaestian/BallSimulation/TerrainSurfaceQuery.h"

namespace Hephaestian::BallSimulation
{

constexpr double c_GravitationalAccelerationInMetresPerSecondSquared{ 9.81 };	///< g (notes 9.1)
constexpr double c_RestSpeedThresholdInMetresPerSecond{ 0.01 };					///< eps: at or below this speed the ball counts as at rest (task 2.3)
constexpr double c_DefaultCliffAngleInDegrees{ 60.0 };							///< A triangle steeper than this is a cliff (task 2.7)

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
	bool m_IsAtRest{ false };							///< Held still by static friction (moves again if that stops holding)
	FrictionCoefficients m_FrictionCoefficients;		///< Of the triangle of the last step (for the log)
};

/**
 * @brief What happened during one step (for the log).
 */
struct RollingBallStepEvents
{
	bool m_HasRolledOntoNewTriangle{ false };	///< Step 2's collision with the new triangle happened (eqs. 9.29, 9.18)
	bool m_HasStoppedAtTerrainEdge{ false };	///< The step would have left the terrain: the ball stopped
	bool m_HasComeToRest{ false };				///< Static friction started holding the ball still this step (task 2.3)
	std::optional<std::size_t> m_HitObstacleIndex;	///< The obstacle the ball bounced off this step (task 2.4), index in the list given to the step
	std::optional<std::uint32_t> m_HitCliffTriangleIndex;	///< The cliff triangle the ball bounced off this step (task 2.7)
};

/**
 * @brief Whether a triangle is a cliff: its steepness arccos(nz) is more than the cliff angle (task 2.7).
 * @param UnitNormal n.
 * @param CliffAngleInRadians The cliff angle; pi/2 or more means no triangle is a cliff.
 * @return True for a cliff.
 */
[[nodiscard]] bool isTriangleCliff(const glm::dvec3& UnitNormal, double CliffAngleInRadians);

/**
 * @brief The acceleration on a triangle: a = g [nx nz, ny nz, nz^2 - 1] (eq. 9.14).
 * @param UnitNormal n, |n| = 1.
 * @param GravitationalAcceleration g (m/s^2).
 * @return a (m/s^2).
 */
[[nodiscard]] glm::dvec3 calculateRollingBallAcceleration(const glm::dvec3& UnitNormal, double GravitationalAcceleration = c_GravitationalAccelerationInMetresPerSecondSquared);

/**
 * @brief Whether static friction can hold a ball still on a triangle: g sin(alpha) <= mu_s g cos(alpha) (task 2.3).
 * @param SlopeAcceleration a of eq. 9.14 on the triangle (|a| = g sin(alpha)).
 * @param UnitNormal n (nz = cos(alpha)).
 * @param StaticCoefficient mu_s.
 * @param GravitationalAcceleration g (m/s^2).
 * @return True if it holds.
 */
[[nodiscard]] bool canStaticFrictionHoldBall(const glm::dvec3& SlopeAcceleration, const glm::dvec3& UnitNormal, double StaticCoefficient,
	double GravitationalAcceleration = c_GravitationalAccelerationInMetresPerSecondSquared);

/**
 * @brief The kinetic friction's acceleration: -mu_k g nz d, against the direction of motion d (task 2.3, f_k = mu_k N).
 * @param MotionUnitDirection d, |d| = 1 (the velocity's direction, or downhill when starting from rest).
 * @param UnitNormal n.
 * @param KineticCoefficient mu_k.
 * @param GravitationalAcceleration g (m/s^2).
 * @return The acceleration (m/s^2), to add to eq. 9.14's.
 */
[[nodiscard]] glm::dvec3 calculateKineticFrictionAcceleration(const glm::dvec3& MotionUnitDirection, const glm::dvec3& UnitNormal, double KineticCoefficient,
	double GravitationalAcceleration = c_GravitationalAccelerationInMetresPerSecondSquared);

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
 * @brief The pinball boost (task 2.7): an impulse J along the ball's motion, delta v = J / m (impulse-momentum theorem,
 * OpenStax University Physics Vol. 1, section 9.2: J = m delta v).
 *
 * The direction is v / |v|, which already lies in the triangle's plane, so the new velocity does too (as eq. 9.18 assumes
 * of every velocity). A ball with no motion to follow gets nothing: at rest (|v| <= eps, including held by static
 * friction, the pinball scene's "victory"), or stopped at the terrain's edge.
 * @param[in,out] State The ball.
 * @param ImpulseInNewtonSeconds J (N s).
 * @param MassInKilograms m.
 * @return True if the impulse was applied.
 */
bool applyImpulseAlongMotion(RollingBallState& State, double ImpulseInNewtonSeconds, double MassInKilograms);

/**
 * @brief Advances a ball by one time step (the whole algorithm in the file's description).
 * @param[in,out] State The ball.
 * @param Grid The regular terrain it rolls on.
 * @param RadiusInMetres r.
 * @param TimeStepInSeconds dt.
 * @param Integration How the position is updated (step 5).
 * @param BaseFriction The ball's coefficients outside every friction area.
 * @param FrictionAreas The terrain's friction areas (scene file order).
 * @param Obstacles The terrain's static obstacles (task 2.4).
 * @param CliffAngleInRadians Triangles steeper than this are cliffs (task 2.7); pi/2 or more turns cliffs off.
 * @param GravitationalAcceleration g (m/s^2).
 * @return What happened.
 */
RollingBallStepEvents stepRollingBall(RollingBallState& State, const Assets::RegularTerrainGrid& Grid, double RadiusInMetres, double TimeStepInSeconds,
	PositionIntegration Integration, const FrictionCoefficients& BaseFriction, std::span<const FrictionArea> FrictionAreas, std::span<const StaticObstacle> Obstacles,
	double CliffAngleInRadians, double GravitationalAcceleration = c_GravitationalAccelerationInMetresPerSecondSquared);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_ROLLINGBALLPHYSICS_H
