/**
 * @file BallCollision.cpp
 * @brief Task 2.5: ball-ball collision time (eq. 9.22) and elastic response (eqs. 9.25 - 9.28).
 */
#include "Hephaestian/BallSimulation/BallCollision.h"

#include <cmath>

namespace Hephaestian::BallSimulation
{

std::optional<double> calculateBallCollisionTime(const glm::dvec3& FirstStartPosition, const glm::dvec3& FirstDisplacement,
	const glm::dvec3& SecondStartPosition, const glm::dvec3& SecondDisplacement, double SumOfRadii)
{
	const glm::dvec3 StartOffset = FirstStartPosition - SecondStartPosition;			// A = P0 - Q0
	const glm::dvec3 RelativeDisplacement = FirstDisplacement - SecondDisplacement;	// B = vP - vQ
	const double AA = glm::dot(StartOffset, StartOffset);
	const double AB = glm::dot(StartOffset, RelativeDisplacement);
	const double BB = glm::dot(RelativeDisplacement, RelativeDisplacement);
	const double DD = SumOfRadii * SumOfRadii;

	// Already overlapping at the start of the step (not in the notes): collide now if they're getting closer
	if (AA < DD)
	{
		return AB < 0.0 ? std::optional<double>{ 0.0 } : std::nullopt;
	}

	// B.B = 0: same velocity, the distance never changes
	constexpr double SmallestRelativeDisplacementSquared{ 1e-18 };
	if (BB < SmallestRelativeDisplacementSquared)
	{
		return std::nullopt;
	}

	// Eq. 9.22: radicand < 0 means they never get within d
	const double Radicand = AB * AB - BB * (AA - DD);
	if (Radicand < 0.0)
	{
		return std::nullopt;
	}
	const double FirstContactTime = (-AB - std::sqrt(Radicand)) / BB;	// The smaller root: the first contact
	if (FirstContactTime < 0.0 || FirstContactTime > 1.0)
	{
		return std::nullopt;	// Not during this step
	}
	return FirstContactTime;
}

std::optional<std::pair<glm::dvec3, glm::dvec3>> calculateElasticCollisionVelocities(const glm::dvec3& FirstVelocity, double FirstMass,
	const glm::dvec3& SecondVelocity, double SecondMass, const glm::dvec3& CentreToCentreUnitDirection)
{
	// The parts along d (scalars). Ball 0 approaches ball 1 along d when v0,d > v1,d
	const double FirstAlongD = glm::dot(FirstVelocity, CentreToCentreUnitDirection);
	const double SecondAlongD = glm::dot(SecondVelocity, CentreToCentreUnitDirection);
	if (FirstAlongD - SecondAlongD <= 0.0)
	{
		return std::nullopt;	// Moving apart (or not closing in) along d: nothing to respond to
	}

	// Eqs. 9.25 and 9.26: the 1D elastic collision along d
	const double MassSum = FirstMass + SecondMass;
	const double FirstAlongDAfter = (FirstMass - SecondMass) / MassSum * FirstAlongD + 2.0 * SecondMass / MassSum * SecondAlongD;
	const double SecondAlongDAfter = (SecondMass - FirstMass) / MassSum * SecondAlongD + 2.0 * FirstMass / MassSum * FirstAlongD;

	// Eqs. 9.27 and 9.28: the parts across d are kept, the parts along d replaced
	const glm::dvec3 FirstVelocityAfter = FirstVelocity + (FirstAlongDAfter - FirstAlongD) * CentreToCentreUnitDirection;
	const glm::dvec3 SecondVelocityAfter = SecondVelocity + (SecondAlongDAfter - SecondAlongD) * CentreToCentreUnitDirection;
	return std::pair{ FirstVelocityAfter, SecondVelocityAfter };
}

}
