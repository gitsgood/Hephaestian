/**
 * @file MovementSystems.h
 * @brief Things that move every frame on their own: free-fly controllers and constant rotations.
 */
#ifndef HEPHAESTIAN_MOVEMENTSYSTEMS_H
#define HEPHAESTIAN_MOVEMENTSYSTEMS_H

#include <optional>
#include <string_view>

#include <entt/entt.hpp>

#include "Hephaestian/Input/InputActionTable.h"
#include "Hephaestian/Input/PlayerInputCommand.h"

namespace Hephaestian::Systems
{

/**
* @brief How free-fly controllers turn ("cameraControlScheme" in HephaestianSettings).
*/
enum class CameraControlScheme
{
	WorldCoordinates,	///< Mouse yaw turns around the world's vertical axis, pitch stops short of straight up or down, roll is a tilt on top (first-person style)
	Relative			///< Every turn is around the view's own axes, with no limits (spaceship style)
};

/**
* @brief Reads a control scheme's settings name.
* @param ControlSchemeName "worldCoordinates" or "relative".
* @return The scheme, or std::nullopt for anything else.
*/
[[nodiscard]] std::optional<CameraControlScheme> parseCameraControlSchemeName(std::string_view ControlSchemeName) noexcept;

/**
* @brief A control scheme's settings name (the reverse of parseCameraControlSchemeName).
* @param ControlScheme The scheme.
* @return Its name.
*/
[[nodiscard]] std::string_view getCameraControlSchemeName(CameraControlScheme ControlScheme) noexcept;

/**
 * @brief The input actions the free-fly controller reacts to, looked up once by name.
 *
 * An action the input actions file doesn't have is c_NoInputAction: never held, so that movement simply doesn't happen.
 */
struct FreeFlyInputActions
{
	InputActionIndex m_MoveForward{ c_NoInputAction };				///< "moveForward"
	InputActionIndex m_MoveBackward{ c_NoInputAction };				///< "moveBackward"
	InputActionIndex m_MoveLeft{ c_NoInputAction };					///< "moveLeft"
	InputActionIndex m_MoveRight{ c_NoInputAction };				///< "moveRight"
	InputActionIndex m_MoveUp{ c_NoInputAction };					///< "moveUp"
	InputActionIndex m_MoveDown{ c_NoInputAction };					///< "moveDown"
	InputActionIndex m_RollCounterClockwise{ c_NoInputAction };		///< "rollCounterClockwise"
	InputActionIndex m_RollClockwise{ c_NoInputAction };			///< "rollClockwise"
	InputActionIndex m_Sprint{ c_NoInputAction };					///< "sprint"
};

/**
 * @brief Looks up the free-fly controller's actions by name (once, not every tick). A missing one is logged.
 * @param InputActions The game's input actions.
 * @return Their indices.
 */
[[nodiscard]] FreeFlyInputActions resolveFreeFlyInputActions(const InputActionTable& InputActions);

/**
 * @brief Moves and rotates every entity with a FreeFlyMovementControllerComponent from a player's command.
 * @param Registry The scene's entities.
 * @param PlayerCommand What the local player wants this tick.
 * @param Actions Which actions move, roll and sprint (from resolveFreeFlyInputActions).
 * @param ControlScheme How to turn (see CameraControlScheme).
 * @param DeltaTimeInSeconds How long one simulation tick lasts.
 */
void updateFreeFlyMovementControllers(entt::registry& Registry, const PlayerInputCommand& PlayerCommand, const FreeFlyInputActions& Actions,
	CameraControlScheme ControlScheme, float DeltaTimeInSeconds);

/**
 * @brief Spins every entity with a ConstantRotationComponent.
 * @param Registry The scene's entities.
 * @param DeltaTimeInSeconds How long one simulation tick lasts.
 */
void updateConstantRotations(entt::registry& Registry, float DeltaTimeInSeconds);

}

#endif // !HEPHAESTIAN_MOVEMENTSYSTEMS_H
