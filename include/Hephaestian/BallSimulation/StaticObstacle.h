/**
 * @file StaticObstacle.h
 * @brief Task 2.4: collision between the rolling ball and a static obstacle (an upright box standing on the terrain).
 *
 * THE OBSTACLE
 * An upright box: a rectangle in the terrain's xy plane (centre, half sizes, turned by an angle around the vertical z
 * axis), with vertical walls. Since the ball never flies (notes 9.9), only the walls matter, and the whole test is done in
 * x and y: the box counts as infinitely tall. Its drawn height is only for looks.
 *
 * IN THE SCENE FILE
 * An entity with an "obstacle" block, a CHILD of a regular "terrainMesh" entity (like the ball). Its "position" x and y are
 * the box's centre in the terrain's local frame; "rotationInDegrees": [0, 0, angle] turns it around the vertical axis (only
 * that turn is used). Placed automatically at load: its bottom sinks c_ObstacleSinkDepthInMetres below the lowest terrain
 * under its footprint, its top is size z above the highest, and it's drawn as a cube scaled to fit (its "position" z and
 * "scale" are overwritten). Drawn as "primitive": "cube" unless the entity draws something else.
 * @code{.json}
 * { "id": "Wall", "parent": "TestRelief", "position": [-2, 2, 0], "rotationInDegrees": [0, 0, 30], "obstacle": { "size": [3, 0.5, 1] } }
 * @endcode
 *
 * COLLISION DETECTION (notes 9.7.2, generalised from one infinite plane to a box)
 * The notes test a ball against a plane: y = (P - P0) . n, collision when |y| <= r (eq. 9.9). A box has four FINITE walls
 * plus corners, so the ball's centre is compared with the box's CLOSEST POINT instead (the sphere-versus-box test,
 * MDN Web Docs, "3D collision detection"):
 *  1. The centre in the box's own frame: c_local = R(-angle) (P - centre)  (only x and y).
 *  2. The closest point of the box: q = clamp(c_local, -half size, +half size), per axis.
 *  3. d = c_local - q, y = |d|. Collision when y <= r.
 *  In front of a wall, q is the foot of the perpendicular, so y and n = d / |d| are exactly the notes' y and the wall's
 *  normal. Beside a corner, q IS the corner and n points from it to the centre: the ball bounces off the corner instead of
 *  cutting through it. (If the centre is somehow inside the box, y is minus its depth and n points out through the
 *  nearest wall, so the response below pushes it out there.)
 *
 * COLLISION RESPONSE (notes 9.7.3)
 *  - The wall normal n is horizontal, but the ball rolls in its triangle's (tilted) plane. Reflecting in n directly would
 *    tip the velocity out of that plane, so n is first projected into the triangle's plane and normalised:
 *        n_p = (n - (n . m) m) / |n - (n . m) m|      (m = the triangle's unit normal)
 *    On flat ground n_p = n.
 *  - Velocity, only if the ball moves INTO the wall (v . n_p < 0), so a ball that still touches after the correction isn't
 *    reflected back and forth:
 *        v_after = v - 2 (v . n_p) n_p                (eq. 9.18, perfectly elastic: the speed is kept)
 *    Since n_p and v both lie in the triangle's plane, v_after does too.
 *  - Position: the centre is moved back out along n_p until it is r from the wall again, (r - y) horizontally, i.e.
 *        P += (r - y) / (n_p . n) n_p                 (n_p . n = the horizontal part of n_p)
 *    the same idea as the position correction of 9.8 used on triangle crossings.
 *  Checked once per time step, after the position update: at the speeds of these tests (a few m/s, dt = 1/120 s) the
 *  ball moves a few centimetres per step, far less than r, so it can't jump through a wall between two checks.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_STATICOBSTACLE_H
#define HEPHAESTIAN_BALLSIMULATION_STATICOBSTACLE_H

#include <optional>

#include <glm/glm.hpp>

#include "Hephaestian/Assets/TerrainMesh.h"

namespace Hephaestian::BallSimulation
{

constexpr double c_ObstacleSinkDepthInMetres{ 0.2 };	///< Automatic placement: the box's bottom goes this far below the lowest terrain under it, so it never floats on a slope

/**
 * @brief An upright box as the physics sees it, in the terrain's local frame (what the physics needs of an obstacle).
 */
struct StaticObstacle
{
	glm::dvec2 m_CentreXY{ 0.0 };					///< Centre (x, y), metres
	glm::dvec2 m_HalfSizeXY{ 0.5 };					///< Half the size along the box's own x and y axes, metres
	double m_AngleAroundVerticalInRadians{ 0.0 };	///< How far the box is turned around z (counter-clockwise seen from above)
};

/**
 * @brief The ECS side of an "obstacle" entity (a child of a regular "terrainMesh" entity). Its centre and angle come from
 * the entity's position and rotation; it's drawn as a cube scaled to its size.
 */
struct StaticObstacleComponent
{
	glm::dvec3 m_SizeInMetres{ 2.0, 0.5, 1.0 };	///< "size": x and y = the box's footprint, z = how far it rises above the highest terrain under it
	bool m_HasBeenPlaced{ false };				///< Put on its terrain (z and scale set) at load
};

/**
 * @brief A detected contact between a ball and an obstacle (notes 9.7.2).
 */
struct ObstacleContact
{
	glm::dvec3 m_HorizontalUnitNormal{ 1.0, 0.0, 0.0 };	///< n: from the box's closest point towards the ball's centre (z = 0)
	double m_DistanceToBox{ 0.0 };						///< y = |d|: the centre's horizontal distance to the box (<= r; negative = inside, minus the depth)
};

/**
 * @brief Whether a ball touches an obstacle: the closest point of the box within r of the centre, in x and y.
 * @param CentrePosition The ball's centre (terrain's local frame).
 * @param RadiusInMetres r.
 * @param Obstacle The box.
 * @return The contact, or std::nullopt if they don't touch.
 */
[[nodiscard]] std::optional<ObstacleContact> detectObstacleContact(const glm::dvec3& CentrePosition, double RadiusInMetres, const StaticObstacle& Obstacle);

/**
 * @brief A wall's horizontal normal projected into the triangle's plane and normalised: n_p = (n - (n . m) m) / |...|.
 * @param HorizontalUnitNormal n.
 * @param TriangleUnitNormal m.
 * @return n_p (n itself if the projection vanishes, which only a vertical triangle could cause).
 */
[[nodiscard]] glm::dvec3 projectWallNormalIntoTrianglePlane(const glm::dvec3& HorizontalUnitNormal, const glm::dvec3& TriangleUnitNormal);

/**
 * @brief Responds to a contact (notes 9.7.3): reflects the velocity if it points into the wall (eq. 9.18) and moves the
 * centre back out to distance r.
 * @param[in,out] CentrePosition The ball's centre.
 * @param[in,out] Velocity The ball's velocity.
 * @param RadiusInMetres r.
 * @param Contact From detectObstacleContact.
 * @param TriangleUnitNormal The normal of the triangle the ball rolls on.
 * @return True if the velocity was reflected (the ball was moving into the wall).
 */
bool respondToObstacleContact(glm::dvec3& CentrePosition, glm::dvec3& Velocity, double RadiusInMetres, const ObstacleContact& Contact, const glm::dvec3& TriangleUnitNormal);

/**
 * @brief The lowest and highest terrain surface under an obstacle's footprint (for its automatic placement): the grid
 * midpoints inside the footprint, plus the surface under its four corners and its centre.
 * @param Grid The regular terrain.
 * @param Obstacle The box.
 * @return (lowest, highest) heights, or std::nullopt if none of the footprint is over the terrain.
 */
[[nodiscard]] std::optional<glm::dvec2> findTerrainHeightRangeUnderObstacle(const Assets::RegularTerrainGrid& Grid, const StaticObstacle& Obstacle);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_STATICOBSTACLE_H
