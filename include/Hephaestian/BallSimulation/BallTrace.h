/**
 * @file BallTrace.h
 * @brief Task 2.6: the ball's trace stored as a B-spline curve (notes 7.4 - 7.6), and how it is drawn.
 *
 * THE CURVE (notes 7.4: "A spline curve is defined by the number of control points n, the degree d, and a knot vector")
 *  - Control points c_0 ... c_{n-1}: the ball's centre, sampled every "stepsPerSample" fixed physics steps (12 by default,
 *    i.e. every 0.1 s at dt = 1/120 s), as the exam asks ("sampling positions for fixed time intervals and using the
 *    positions as control points"). No samples are added while the ball is at rest (static friction holds it) or stopped
 *    at the terrain's edge; the moment it comes to rest or stops, its position is added once more, so the trace reaches it.
 *  - Degree d: "degree" (2 by default, as in the notes' examples, 7.4 and 7.6.2).
 *  - Knot vector t = {t_0, ..., t_{n+d}} (n + d + 1 knots, 7.4), CLAMPED (d + 1 equal knots at each end, so the curve
 *    starts at the first sample and ends at the newest one, 7.4 / 7.6.2) and UNIFORM in between, since the samples are
 *    equally far apart in time:
 *        {0, ..., 0, 1, 2, ..., n - d - 1, n - d, ..., n - d}      (d + 1 zeros, d + 1 times n - d)
 *    The parameter runs from 0 to n - d. A curve needs n >= d + 1 control points; before that there is no trace.
 *  - A point of the curve: find the knot interval mu with t_mu <= x < t_{mu+1} (eq. 7.4, Listing 7.4), then de Boor's
 *    algorithm (Algorithm 7.1): only the d + 1 control points c_{mu-d} ... c_mu take part (local support, 7.4.1 / 7.6.2).
 *  Note: a B-spline curve passes through its first and last control points only (clamped), not the ones in between; it
 *  lies in their convex hull (7.4). The trace is therefore a smoothed version of the path: sharp turns (bounces) are
 *  rounded off.
 *
 * DRAWING (beads)
 * The renderer (Vulkanised) uploads a mesh once and can't change or free it, and it has no line pipeline, so a trace that
 * grows every 0.1 s is drawn as beads: c_TraceBeadsPerKnotInterval points of the curve per knot interval, each a small
 * unlit sphere (radius c_TraceBeadRadiusPerBallRadius r), as ordinary render instances (batched into one draw call). They
 * are recomputed only when a sample is added. Colour: "colour" if given, otherwise the ball's complementary colour.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_BALLTRACE_H
#define HEPHAESTIAN_BALLSIMULATION_BALLTRACE_H

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

namespace Hephaestian::BallSimulation
{

constexpr std::uint32_t c_TraceBeadsPerKnotInterval{ 8 };	///< Curve points drawn per knot interval (per sample)
constexpr double c_TraceBeadRadiusPerBallRadius{ 0.2 };		///< A bead's radius, as a fraction of the ball's

/**
 * @brief What the scene file says about a ball's trace (its "trace" block, see RollingBallSceneBlock.h).
 */
struct BallTraceSettings
{
	std::uint32_t m_Degree{ 2 };					///< d
	std::uint32_t m_StepsPerSample{ 12 };			///< A control point every this many fixed physics steps
	std::optional<glm::vec3> m_Colour;				///< The beads' colour; the ball's complementary colour when not set
};

/**
 * @brief A ball's trace while it rolls.
 */
struct BallTrace
{
	BallTraceSettings m_Settings;
	std::vector<glm::dvec3> m_ControlPoints;		///< c_0 ... c_{n-1}: the samples (terrain's local frame)
	std::vector<glm::vec3> m_BeadPositions;			///< The drawn curve points (recomputed when a sample is added)
	glm::vec3 m_BeadColour{ 1.0f };					///< Resolved colour (setting or complementary)
};

/**
 * @brief The clamped, uniform knot vector for n control points of degree d (see the file's description).
 * @param ControlPointCount n (>= d + 1).
 * @param Degree d.
 * @return t_0 ... t_{n+d}.
 */
[[nodiscard]] std::vector<double> makeClampedUniformKnotVector(std::size_t ControlPointCount, std::uint32_t Degree);

/**
 * @brief The knot interval mu with t_mu <= x < t_{mu+1} (eq. 7.4), d <= mu <= n - 1 (Listing 7.4).
 * @param Knots t.
 * @param ControlPointCount n.
 * @param Degree d.
 * @param Parameter x.
 * @return mu.
 */
[[nodiscard]] std::size_t findKnotInterval(std::span<const double> Knots, std::size_t ControlPointCount, std::uint32_t Degree, double Parameter);

/**
 * @brief A point of a B-spline curve by de Boor's algorithm (Algorithm 7.1).
 * @param ControlPoints c_0 ... c_{n-1} (n >= d + 1).
 * @param Knots t_0 ... t_{n+d}.
 * @param Degree d.
 * @param Parameter x, in [t_d, t_n].
 * @return The curve's point at x.
 */
[[nodiscard]] glm::dvec3 evaluateBSplineCurve(std::span<const glm::dvec3> ControlPoints, std::span<const double> Knots, std::uint32_t Degree, double Parameter);

/**
 * @brief Points along the whole clamped uniform B-spline curve of these control points: PointsPerKnotInterval per knot
 * interval, plus the end.
 * @param ControlPoints c_0 ... c_{n-1}.
 * @param Degree d.
 * @param PointsPerKnotInterval How many per interval.
 * @return The points (empty if n < d + 1).
 */
[[nodiscard]] std::vector<glm::vec3> sampleBSplineCurve(std::span<const glm::dvec3> ControlPoints, std::uint32_t Degree, std::uint32_t PointsPerKnotInterval);

/**
 * @brief The complementary colour: the hue turned half a turn, saturation and brightness kept. Per channel that is
 * (max + min) - c, where max and min are the colour's largest and smallest channels; grey and white are their own
 * complements.
 * @param Colour RGB, 0 to 1.
 * @return Its complement.
 */
[[nodiscard]] glm::vec3 calculateComplementaryColour(const glm::vec3& Colour);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_BALLTRACE_H
