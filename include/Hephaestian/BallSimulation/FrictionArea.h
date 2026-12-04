/**
 * @file FrictionArea.h
 * @brief Task 2.3: friction coefficients, the areas of the terrain that have their own, and the overlay that marks them.
 *
 * THE FRICTION MODEL (Coulomb friction; the force law is in RollingBallPhysics.h)
 * Two coefficients per surface, as in OpenStax University Physics Vol. 1, section 6.2 "Friction":
 *  - static friction mu_s: holds a ball at rest as long as the force needed is at most f_s,max = mu_s N,
 *  - kinetic friction mu_k: acts against the motion while the ball slides, f_k = mu_k N.
 * For real materials mu_k < mu_s (OpenStax table 6.1, e.g. steel on ice 0.04 / 0.02). The notes' R = mu N (eq. 9.1's
 * friction force) is the kinetic case.
 *
 * WHERE EACH COEFFICIENT APPLIES
 *  - Every ball has base coefficients ("staticFriction" and "kineticFriction" in its "rollingBall" block, 0 by default:
 *    task 2.1's frictionless ball).
 *  - A "frictionArea" entity, a child of the terrain, gives a circle of the terrain its own coefficients. Its "position" is
 *    the circle's centre in the terrain's local frame (only x and y count), "radius" its radius in metres.
 *  - A TRIANGLE is in the area when its centroid (P0 + P1 + P2) / 3 is inside the circle (in x and y). The physics and the
 *    marking use that same rule, so the ball feels exactly the triangles that are coloured, whole triangles at a time,
 *    the way the ball already works triangle by triangle (notes 9.6).
 *  - Where areas overlap, the one listed LAST in the scene file wins.
 *
 * MARKING (exam 2.3: "The friction area should be marked")
 * Each area gets an overlay mesh: a copy of its triangles lifted c_FrictionAreaOverlayLiftInMetres along their normals (so
 * it is drawn over the terrain instead of fighting it for the same depth), flat-shaded, in the area's "colour".
 *
 * @code{.json}
 * { "id": "IcePatch", "parent": "TestRelief", "position": [2, -3, 0],
 *   "frictionArea": { "radius": 3, "staticFriction": 0.1, "kineticFriction": 0.05, "colour": [0.85, 0.35, 0.15] } }
 * @endcode
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_FRICTIONAREA_H
#define HEPHAESTIAN_BALLSIMULATION_FRICTIONAREA_H

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <Vulkanised/Vertex.h>

#include "Hephaestian/Assets/TerrainMesh.h"

namespace Hephaestian::BallSimulation
{

constexpr double c_FrictionAreaOverlayLiftInMetres{ 0.02 };	///< How far the overlay sits above the terrain, along each triangle's normal

/**
 * @brief The two Coulomb friction coefficients of a surface (OpenStax University Physics Vol. 1, 6.2). Dimensionless.
 */
struct FrictionCoefficients
{
	double m_StaticCoefficient{ 0.0 };	///< mu_s: a ball at rest stays at rest while the force needed is <= mu_s N
	double m_KineticCoefficient{ 0.0 };	///< mu_k: a sliding ball feels f_k = mu_k N against its velocity
};

/**
 * @brief A circle of the terrain with its own coefficients, in the terrain's local frame (what the physics needs of an area).
 */
struct FrictionArea
{
	glm::dvec2 m_CentreXY{ 0.0 };			///< Centre (x, y), metres
	double m_RadiusInMetres{ 1.0 };			///< Radius, metres
	FrictionCoefficients m_Coefficients;	///< What the triangles inside have
};

/**
 * @brief The ECS side of a "frictionArea" entity (a child of a regular "terrainMesh" entity). Its centre is the entity's
 * position; the overlay is the entity's ModelRendererComponent.
 */
struct FrictionAreaComponent
{
	double m_RadiusInMetres{ 1.0 };									///< "radius"
	FrictionCoefficients m_Coefficients;							///< "staticFriction", "kineticFriction"
	glm::vec3 m_OverlayColour{ 0.85f, 0.35f, 0.15f };				///< "colour" of the marking
	std::uint32_t m_MarkedTriangleCount{ 0 };						///< Triangles inside (0 until the overlay is built)
	bool m_IsOverlayVisibleAtLoad{ true };							///< The scene file's "visible" (the overlay is made after the entity, so it's kept until then)
};

/**
 * @brief Whether a triangle belongs to an area: its centroid is inside the circle (x and y only).
 * @param Corners The triangle's corners (local frame).
 * @param Area The area.
 * @return True if it's inside (on the circle counts as inside).
 */
[[nodiscard]] bool isTriangleInFrictionArea(const std::array<glm::dvec3, 3>& Corners, const FrictionArea& Area);

/**
 * @brief The coefficients a triangle has: the last area containing it, otherwise the base ones.
 * @param Corners The triangle's corners (local frame).
 * @param BaseCoefficients Outside every area.
 * @param Areas The terrain's areas, in scene file order.
 * @return The coefficients.
 */
[[nodiscard]] FrictionCoefficients selectFrictionCoefficientsForTriangle(const std::array<glm::dvec3, 3>& Corners, const FrictionCoefficients& BaseCoefficients,
	std::span<const FrictionArea> Areas);

/**
 * @brief The overlay that marks an area: its triangles, lifted along their normals, flat-shaded, in one colour.
 */
struct FrictionAreaOverlayGeometry
{
	std::vector<Vulkanised::Vertex> m_Vertices;		///< 3 per triangle (flat shading needs each triangle's own normal)
	std::vector<std::uint32_t> m_TriangleIndices;	///< 0, 1, 2, 3, ...
	std::uint32_t m_TriangleCount{ 0 };				///< How many triangles are in the area
};

/**
 * @brief Builds the overlay of an area.
 * @param Grid The regular terrain the area lies on.
 * @param Area The area.
 * @param EntityLocalPosition The area entity's position: the vertices are made relative to it, since the overlay is drawn
 * with the area entity's transform (a child of the terrain, so this cancels it out and the overlay lands on the terrain).
 * @param Colour The marking's colour.
 * @return The geometry (empty if no triangle's centroid is inside the circle).
 */
[[nodiscard]] FrictionAreaOverlayGeometry buildFrictionAreaOverlayGeometry(const Assets::RegularTerrainGrid& Grid, const FrictionArea& Area,
	const glm::dvec3& EntityLocalPosition, const glm::vec3& Colour);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_FRICTIONAREA_H
