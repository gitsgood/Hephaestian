/**
 * @file RollingBallPhysics.cpp
 * @brief One time step of the rolling ball: notes 9.6's algorithm with eqs. 9.14, 9.16, 9.17, 9.18 and 9.29, plus Coulomb
 * friction (task 2.3), obstacles (task 2.4) and cliffs (task 2.7).
 */
#include "Hephaestian/BallSimulation/RollingBallPhysics.h"

#include <array>
#include <cmath>

namespace Hephaestian::BallSimulation
{

namespace
{
	constexpr std::array<std::string_view, static_cast<std::size_t>(PositionIntegration::Count)> c_PositionIntegrationNames{ "notes", "averageVelocity" };	///< Indexed by PositionIntegration
}

std::optional<PositionIntegration> parsePositionIntegrationName(std::string_view IntegrationName)
{
	for (std::size_t CurrentIntegrationIndex{ 0 }; CurrentIntegrationIndex < c_PositionIntegrationNames.size(); ++CurrentIntegrationIndex)
	{
		if (c_PositionIntegrationNames[CurrentIntegrationIndex] == IntegrationName)
		{
			return static_cast<PositionIntegration>(CurrentIntegrationIndex);
		}
	}
	return std::nullopt;
}

std::string_view getPositionIntegrationName(PositionIntegration Integration)
{
	const std::size_t IntegrationIndex = static_cast<std::size_t>(Integration);
	return IntegrationIndex < c_PositionIntegrationNames.size() ? c_PositionIntegrationNames[IntegrationIndex] : std::string_view{ "unknown" };
}

glm::dvec3 calculateRollingBallAcceleration(const glm::dvec3& UnitNormal, double GravitationalAcceleration)
{
	// a = 1/m (N + G) = n g nz + [0, 0, -g] = g [nx nz, ny nz, nz^2 - 1]   (eq. 9.14, with N = |G| n cos(alpha), cos(alpha) = nz)
	return GravitationalAcceleration * glm::dvec3(UnitNormal.x * UnitNormal.z, UnitNormal.y * UnitNormal.z, UnitNormal.z * UnitNormal.z - 1.0);
}

glm::dvec3 calculateCollisionPlaneUnitNormal(const glm::dvec3& OldUnitNormal, const glm::dvec3& NewUnitNormal)
{
	// x = (m + n) / |m + n|   (eq. 9.29). |m + n| is only 0 for opposite normals, which two up-facing terrain triangles can't have
	const glm::dvec3 NormalSum = OldUnitNormal + NewUnitNormal;
	const double NormalSumLength = glm::length(NormalSum);
	return NormalSumLength > 0.0 ? NormalSum / NormalSumLength : NewUnitNormal;
}

glm::dvec3 reflectVelocityInPlane(const glm::dvec3& Velocity, const glm::dvec3& PlaneUnitNormal)
{
	// v_after = v - 2 v_n = v - 2 (v . x) x   (eq. 9.18, v_n from the projection eq. 9.9)
	return Velocity - 2.0 * glm::dot(Velocity, PlaneUnitNormal) * PlaneUnitNormal;
}

std::optional<RollingBallState> placeRollingBallOnTerrain(const Assets::RegularTerrainGrid& Grid, const glm::dvec2& StartXY, double RadiusInMetres)
{
	const std::optional<TerrainTriangle> StartTriangle = findTerrainTriangleUnderPoint(Grid, StartXY);
	if (!StartTriangle.has_value())
	{
		return std::nullopt;
	}

	// Raising the centre by r / nz above the surface point puts it at distance (r / nz) * nz = r from the plane along n
	RollingBallState StartState{};
	StartState.m_CentrePosition = glm::dvec3(StartXY, StartTriangle->m_SurfaceHeight + RadiusInMetres / StartTriangle->m_UnitNormal.z);
	StartState.m_TriangleIndex = StartTriangle->m_TriangleIndex;
	StartState.m_TriangleUnitNormal = StartTriangle->m_UnitNormal;
	StartState.m_Acceleration = calculateRollingBallAcceleration(StartTriangle->m_UnitNormal);
	return StartState;
}

bool canStaticFrictionHoldBall(const glm::dvec3& SlopeAcceleration, const glm::dvec3& UnitNormal, double StaticCoefficient, double GravitationalAcceleration)
{
	// Needed: the pull along the slope, |a_9.14| = g sin(alpha) (per unit mass). Available: mu_s |N| / m = mu_s g cos(alpha) = mu_s g nz.
	// The tiny tolerance keeps rounding noise on a flat triangle (|a| ~ 1e-16 instead of 0) from counting as a pull.
	constexpr double RoundingTolerance{ 1e-12 };
	return glm::length(SlopeAcceleration) <= StaticCoefficient * GravitationalAcceleration * UnitNormal.z + RoundingTolerance;
}

glm::dvec3 calculateKineticFrictionAcceleration(const glm::dvec3& MotionUnitDirection, const glm::dvec3& UnitNormal, double KineticCoefficient, double GravitationalAcceleration)
{
	// f_k / m = mu_k |N| / m = mu_k g nz, against the motion
	return -KineticCoefficient * GravitationalAcceleration * UnitNormal.z * MotionUnitDirection;
}

bool applyImpulseAlongMotion(RollingBallState& State, double ImpulseInNewtonSeconds, double MassInKilograms)
{
	const double Speed = glm::length(State.m_Velocity);
	if (State.m_IsStopped || State.m_IsAtRest || Speed <= c_RestSpeedThresholdInMetresPerSecond || MassInKilograms <= 0.0)
	{
		return false;
	}
	// J = m delta v  ->  v += (J / m) v / |v|
	State.m_Velocity += (ImpulseInNewtonSeconds / MassInKilograms) * (State.m_Velocity / Speed);
	return true;
}

bool isTriangleCliff(const glm::dvec3& UnitNormal, double CliffAngleInRadians)
{
	// Steepness alpha = arccos(nz) (the angle between n and up): alpha > angle <=> nz < cos(angle). At pi/2, cos ~ 6e-17 and
	// no up-facing triangle (nz > 0) counts
	return UnitNormal.z < std::cos(CliffAngleInRadians);
}

RollingBallStepEvents stepRollingBall(RollingBallState& State, const Assets::RegularTerrainGrid& Grid, double RadiusInMetres, double TimeStepInSeconds,
	PositionIntegration Integration, const FrictionCoefficients& BaseFriction, std::span<const FrictionArea> FrictionAreas, std::span<const StaticObstacle> Obstacles,
	double CliffAngleInRadians, double GravitationalAcceleration)
{
	RollingBallStepEvents Events{};
	if (State.m_IsStopped)
	{
		return Events;
	}

	// 1. Which triangle the centre is over (barycentric coordinates)
	const std::optional<TerrainTriangle> CurrentTriangle = findTerrainTriangleUnderPoint(Grid, glm::dvec2(State.m_CentrePosition));
	if (!CurrentTriangle.has_value())
	{
		// Only possible if the ball was put off the terrain from outside: steps never move it off (see below)
		State.m_IsStopped = true;
		State.m_Velocity = glm::dvec3(0.0);
		State.m_Acceleration = glm::dvec3(0.0);
		Events.m_HasStoppedAtTerrainEdge = true;
		return Events;
	}

	// 2. Its normal. A new triangle is a collision with it (notes 9.8)
	const glm::dvec3& NewUnitNormal = CurrentTriangle->m_UnitNormal;
	if (State.m_TriangleIndex.has_value() && State.m_TriangleIndex.value() != CurrentTriangle->m_TriangleIndex)
	{
		// Velocity: reflected in the collision plane between the old and the new triangle (eqs. 9.29 and 9.18), which puts it
		// in the new triangle's plane
		const glm::dvec3 CollisionPlaneUnitNormal = calculateCollisionPlaneUnitNormal(State.m_TriangleUnitNormal, NewUnitNormal);
		State.m_Velocity = reflectVelocityInPlane(State.m_Velocity, CollisionPlaneUnitNormal);

		// Position: the centre went on along the old plane, so it's no longer at distance r from the new one. Move it along the
		// new normal by d = r - y (y = distance to the new plane, eq. 9.9)
		const double DistanceToNewPlane = calculateSignedDistanceToTrianglePlane(State.m_CentrePosition, CurrentTriangle.value());
		State.m_CentrePosition += (RadiusInMetres - DistanceToNewPlane) * NewUnitNormal;
		Events.m_HasRolledOntoNewTriangle = true;
	}
	State.m_TriangleIndex = CurrentTriangle->m_TriangleIndex;
	State.m_TriangleUnitNormal = NewUnitNormal;

	// 3. Acceleration on this triangle (eq. 9.14), then friction with this triangle's coefficients (task 2.3)
	const glm::dvec3 SlopeAcceleration = calculateRollingBallAcceleration(NewUnitNormal, GravitationalAcceleration);
	State.m_FrictionCoefficients = selectFrictionCoefficientsForTriangle(CurrentTriangle->m_Corners, BaseFriction, FrictionAreas);
	const double KineticCoefficient = State.m_FrictionCoefficients.m_KineticCoefficient;
	const bool HasFriction = State.m_FrictionCoefficients.m_StaticCoefficient > 0.0 || KineticCoefficient > 0.0;
	const double Speed = glm::length(State.m_Velocity);
	State.m_Acceleration = SlopeAcceleration;
	if (HasFriction)
	{
		glm::dvec3 MotionUnitDirection{ 0.0 };
		if (Speed <= c_RestSpeedThresholdInMetresPerSecond)
		{
			// (Practically) at rest: static friction holds it if it can (f_s <= mu_s N)
			if (canStaticFrictionHoldBall(SlopeAcceleration, NewUnitNormal, State.m_FrictionCoefficients.m_StaticCoefficient, GravitationalAcceleration))
			{
				Events.m_HasComeToRest = !State.m_IsAtRest;
				State.m_IsAtRest = true;
				State.m_Velocity = glm::dvec3(0.0);
				State.m_Acceleration = glm::dvec3(0.0);
				return Events;	// Doesn't move: steps 4 and 5 would leave it where it is
			}
			// It can't: the ball starts sliding downhill (|a_9.14| > 0 here, or static friction would have held it)
			MotionUnitDirection = glm::normalize(SlopeAcceleration);
		}
		else
		{
			MotionUnitDirection = State.m_Velocity / Speed;
		}
		State.m_Acceleration += calculateKineticFrictionAcceleration(MotionUnitDirection, NewUnitNormal, KineticCoefficient, GravitationalAcceleration);
	}
	State.m_IsAtRest = false;

	// 4. Velocity (eq. 9.16). Friction may slow the ball to 0, never turn it around: if the step would, it stops there
	glm::dvec3 NextVelocity = State.m_Velocity + State.m_Acceleration * TimeStepInSeconds;
	if (KineticCoefficient > 0.0 && Speed > c_RestSpeedThresholdInMetresPerSecond && glm::dot(NextVelocity, State.m_Velocity) <= 0.0)
	{
		NextVelocity = glm::dvec3(0.0);
	}

	// 5. Position (eq. 9.17, or with the step's average velocity)
	const glm::dvec3 VelocityUsedForPosition = Integration == PositionIntegration::AverageVelocity ? 0.5 * (State.m_Velocity + NextVelocity) : State.m_Velocity;
	glm::dvec3 NextCentrePosition = State.m_CentrePosition + VelocityUsedForPosition * TimeStepInSeconds;

	// 6. Static obstacles (task 2.4, notes 9.7): detect at the new position, respond with eq. 9.18 and a position correction
	for (std::size_t CurrentObstacleIndex{ 0 }; CurrentObstacleIndex < Obstacles.size(); ++CurrentObstacleIndex)
	{
		if (const std::optional<ObstacleContact> Contact = detectObstacleContact(NextCentrePosition, RadiusInMetres, Obstacles[CurrentObstacleIndex]))
		{
			if (respondToObstacleContact(NextCentrePosition, NextVelocity, RadiusInMetres, Contact.value(), NewUnitNormal))
			{
				Events.m_HitObstacleIndex = CurrentObstacleIndex;
			}
		}
	}

	// Off the terrain: the ball stops at the edge, where it was before this step
	const std::optional<TerrainTriangle> NextTriangle = findTerrainTriangleUnderPoint(Grid, glm::dvec2(NextCentrePosition));
	if (!NextTriangle.has_value())
	{
		State.m_IsStopped = true;
		State.m_Velocity = glm::dvec3(0.0);
		State.m_Acceleration = glm::dvec3(0.0);
		Events.m_HasStoppedAtTerrainEdge = true;
		return Events;
	}

	// 7. Cliffs (task 2.7): from a non-cliff triangle into a different, cliff triangle -> bounce off it instead of moving
	const bool IsEnteringCliff = NextTriangle->m_TriangleIndex != CurrentTriangle->m_TriangleIndex && !isTriangleCliff(NewUnitNormal, CliffAngleInRadians)
		&& isTriangleCliff(NextTriangle->m_UnitNormal, CliffAngleInRadians);
	if (IsEnteringCliff)
	{
		// The cliff's normal projected into the current plane (eq. 9.9, as for an obstacle's wall); reflect only if moving into it
		const glm::dvec3 CliffNormalInPlane = projectWallNormalIntoTrianglePlane(NextTriangle->m_UnitNormal, NewUnitNormal);
		if (glm::dot(NextVelocity, CliffNormalInPlane) < 0.0)
		{
			NextVelocity = reflectVelocityInPlane(NextVelocity, CliffNormalInPlane);	// eq. 9.18
			NextCentrePosition = State.m_CentrePosition;							// Doesn't move this step
			Events.m_HitCliffTriangleIndex = NextTriangle->m_TriangleIndex;
		}
	}

	State.m_Velocity = NextVelocity;
	State.m_CentrePosition = NextCentrePosition;
	return Events;
}

}
