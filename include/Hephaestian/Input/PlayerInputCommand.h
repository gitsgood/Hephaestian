/**
 * @file PlayerInputCommand.h
 * @brief What one player wants to do during one simulation tick: the only input the simulation ever sees.
 */
#ifndef HEPHAESTIAN_PLAYERINPUTCOMMAND_H
#define HEPHAESTIAN_PLAYERINPUTCOMMAND_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include <glm/glm.hpp>

namespace Hephaestian
{

/**
* @brief Everything a player can ask the game to do, named by what it means rather than by key.
*
* Keys are bound to actions in PlayerInputCommandBuilder. New actions go before Count (at most 32: each is one bit of
* PlayerInputCommand::m_HeldActionBits).
*/
enum class InputAction : std::uint8_t
{
	MoveForward,			///< Along the view direction
	MoveBackward,			///< Against the view direction
	MoveLeft,				///< Strafe left
	MoveRight,				///< Strafe right
	MoveUp,					///< World up, or the view's up in the relative control scheme
	MoveDown,				///< The opposite of MoveUp
	RollCounterClockwise,	///< Tilts the view's top side to the left
	RollClockwise,			///< Tilts the view's top side to the right
	Sprint,					///< Faster movement while held
	Count					///< Not an action: how many there are
};

/// How many actions there are (sizes the binding table)
constexpr std::size_t c_InputActionCount{ static_cast<std::size_t>(InputAction::Count) };
static_assert(c_InputActionCount <= 32, "InputAction is stored as bits of a std::uint32_t: at most 32 actions.");

/**
* @brief The bit an action occupies in PlayerInputCommand's bitfields.
* @param Action The action.
* @return A value with exactly that action's bit set.
*/
[[nodiscard]] constexpr std::uint32_t getInputActionBit(InputAction Action) noexcept
{
	return std::uint32_t{ 1 } << static_cast<std::uint32_t>(Action);
}

/**
 * @brief An action's name in HephaestianSettings.json ("keyBindings"). Never rename one: it would forget players' bindings.
 * @param Action The action.
 * @return Its name, like "moveForward" (empty for Count).
 */
[[nodiscard]] constexpr std::string_view getInputActionName(InputAction Action) noexcept
{
	switch (Action)
	{
	case InputAction::MoveForward:			return "moveForward";
	case InputAction::MoveBackward:			return "moveBackward";
	case InputAction::MoveLeft:				return "moveLeft";
	case InputAction::MoveRight:			return "moveRight";
	case InputAction::MoveUp:				return "moveUp";
	case InputAction::MoveDown:				return "moveDown";
	case InputAction::RollCounterClockwise:	return "rollCounterClockwise";
	case InputAction::RollClockwise:		return "rollClockwise";
	case InputAction::Sprint:				return "sprint";
	default:								return {};
	}
}

/**
 * @brief An action as the settings window shows it.
 * @param Action The action.
 * @return Its label, like "Move forward" (empty for Count).
 */
[[nodiscard]] constexpr std::string_view getInputActionDisplayName(InputAction Action) noexcept
{
	switch (Action)
	{
	case InputAction::MoveForward:			return "Move forward";
	case InputAction::MoveBackward:			return "Move backward";
	case InputAction::MoveLeft:				return "Move left";
	case InputAction::MoveRight:			return "Move right";
	case InputAction::MoveUp:				return "Move up";
	case InputAction::MoveDown:				return "Move down";
	case InputAction::RollCounterClockwise:	return "Roll counter-clockwise";
	case InputAction::RollClockwise:		return "Roll clockwise";
	case InputAction::Sprint:				return "Sprint";
	default:								return {};
	}
}

/**
 * @brief Reads an action's settings name (the reverse of getInputActionName).
 * @param ActionName Like "moveForward".
 * @return The action, or std::nullopt for an unknown name.
 */
[[nodiscard]] constexpr std::optional<InputAction> parseInputActionName(std::string_view ActionName) noexcept
{
	for (std::size_t ActionIndex = 0; ActionIndex < c_InputActionCount; ++ActionIndex)
	{
		if (getInputActionName(static_cast<InputAction>(ActionIndex)) == ActionName)
		{
			return static_cast<InputAction>(ActionIndex);
		}
	}
	return std::nullopt;
}

/**
* @brief What one player wants to do during one simulation tick.
*
* Built once per tick by PlayerInputCommandBuilder from the keyboard and mouse. Later it can also arrive over the
* network or come from a recording: the simulation can't tell the difference, which is the point. Small and made of
* plain values on purpose, so it's cheap to store, compare and send.
*/
struct PlayerInputCommand
{
	std::uint64_t m_TickNumber{ 0 };			///< The simulation tick this command is for
	std::uint32_t m_HeldActionBits{ 0 };		///< Bit per InputAction (getInputActionBit): held during this tick
	std::uint32_t m_PressedActionBits{ 0 };		///< Bit per InputAction: went down since the previous command (a tap between two ticks still counts)
	glm::vec2 m_LookDeltaInPixels{ 0.0f };		///< Mouse movement since the previous command, +X right, +Y down
	bool m_IsMouseCursorCaptured{ false };		///< Whether the player was in mouse-look mode (cursor hidden and locked)

	/**
	* @brief Whether an action is held during this tick.
	* @param Action The action.
	* @return True while its key is down.
	*/
	[[nodiscard]] bool isActionHeld(InputAction Action) const noexcept { return (m_HeldActionBits & getInputActionBit(Action)) != 0; }
	/**
	* @brief Whether an action went down since the previous command (true for exactly one tick per press).
	* @param Action The action.
	* @return True on the first tick after the press.
	*/
	[[nodiscard]] bool wasActionPressed(InputAction Action) const noexcept { return (m_PressedActionBits & getInputActionBit(Action)) != 0; }
	/**
	* @brief Two opposite actions as one axis, like forward/backward.
	* @param PositiveAction The action that counts as +1.
	* @param NegativeAction The action that counts as -1.
	* @return +1, -1, or 0 for neither (or both).
	*/
	[[nodiscard]] float getActionAxis(InputAction PositiveAction, InputAction NegativeAction) const noexcept
	{
		return (isActionHeld(PositiveAction) ? 1.0f : 0.0f) - (isActionHeld(NegativeAction) ? 1.0f : 0.0f);
	}
};

}

#endif // !HEPHAESTIAN_PLAYERINPUTCOMMAND_H