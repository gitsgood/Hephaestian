/**
 * @file BallCollision.h
 * @brief Task 2.5: collision between two rolling balls, detection (notes 9.7.4, eqs. 9.19 - 9.22) and elastic response
 * (notes 9.7.5, eqs. 9.23 - 9.28).
 *
 * DETECTION (9.7.4): when, during one time step, do the balls first touch?
 * During a step ball P moves in a straight line from P0 to P1 and ball Q from Q0 to Q1. With the step's displacements
 * vP = P1 - P0 and vQ = Q1 - Q0 (the notes' "velocities" with dt = 1) and t in [0, 1]:
 *     p(t) = P0 + t vP                                                    (eq. 9.19)
 *     q(t) = Q0 + t vQ                                                    (eq. 9.20)
 *     |p(t) - q(t)|^2 = A.A + 2t A.B + t^2 B.B,   A = P0 - Q0, B = vP - vQ  (eq. 9.21)
 * They touch when that distance is d = rP + rQ, a quadratic in t whose smaller root is the FIRST contact:
 *     t = (-A.B - sqrt((A.B)^2 - B.B (A.A - d^2))) / B.B                   (eq. 9.22)
 * No collision in this step if the radicand is negative (they never get that close), if B.B = 0 (same velocity: the
 * distance never changes), or if t is outside [0, 1] (the contact is in another step).
 * Not in the notes: if they ALREADY overlap at the start of the step (A.A < d^2, e.g. placed so in the scene file), t = 0
 * when they move towards each other (A.B < 0), and no collision when they move apart (they're separating already).
 *
 * RESPONSE (9.7.5): elastic collision, momentum (eq. 9.23) and kinetic energy (eq. 9.24) are both conserved.
 * With d the unit vector from ball 0's centre to ball 1's at the moment of contact, each velocity is split into its part
 * along d and its part across it: v = (v . d) d + v_n. Only the parts along d change, as in a 1D elastic collision:
 *     v0,d' = (m0 - m1) / (m0 + m1) v0,d + 2 m1 / (m0 + m1) v1,d          (eq. 9.25)
 *     v1,d' = (m1 - m0) / (m0 + m1) v1,d + 2 m0 / (m0 + m1) v0,d          (eq. 9.26)
 *     v0' = v0,n + v0,d' d,   v1' = v1,n + v1,d' d                         (eqs. 9.27, 9.28)
 * With equal masses the two parts along d simply swap. Only done if the balls are moving towards each other along d,
 * (v0 - v1) . d > 0, so balls that still touch after a collision aren't collided again.
 */
#ifndef HEPHAESTIAN_BALLSIMULATION_BALLCOLLISION_H
#define HEPHAESTIAN_BALLSIMULATION_BALLCOLLISION_H

#include <optional>
#include <utility>

#include <glm/glm.hpp>

namespace Hephaestian::BallSimulation
{

/**
 * @brief When two balls first touch during a time step (eqs. 9.19 - 9.22).
 * @param FirstStartPosition P0.
 * @param FirstDisplacement vP = P1 - P0 (this step's movement).
 * @param SecondStartPosition Q0.
 * @param SecondDisplacement vQ = Q1 - Q0.
 * @param SumOfRadii d = rP + rQ.
 * @return t in [0, 1] (the fraction of the step at the first contact), or std::nullopt if they don't touch in this step.
 */
[[nodiscard]] std::optional<double> calculateBallCollisionTime(const glm::dvec3& FirstStartPosition, const glm::dvec3& FirstDisplacement,
	const glm::dvec3& SecondStartPosition, const glm::dvec3& SecondDisplacement, double SumOfRadii);

/**
 * @brief The velocities after an elastic collision (eqs. 9.25 - 9.28).
 * @param FirstVelocity v0.
 * @param FirstMass m0 (kg).
 * @param SecondVelocity v1.
 * @param SecondMass m1 (kg).
 * @param CentreToCentreUnitDirection d: from ball 0's centre to ball 1's, |d| = 1.
 * @return (v0', v1'), or std::nullopt if they aren't moving towards each other along d (no collision response).
 */
[[nodiscard]] std::optional<std::pair<glm::dvec3, glm::dvec3>> calculateElasticCollisionVelocities(const glm::dvec3& FirstVelocity, double FirstMass,
	const glm::dvec3& SecondVelocity, double SecondMass, const glm::dvec3& CentreToCentreUnitDirection);

}

#endif // !HEPHAESTIAN_BALLSIMULATION_BALLCOLLISION_H
