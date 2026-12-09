/**
 * @file PlayerInputCommand.h
 * @brief What one player wants to do during one simulation tick: the only input the simulation ever sees.
 */
#ifndef HEPHAESTIAN_PLAYERINPUTCOMMAND_H
#define HEPHAESTIAN_PLAYERINPUTCOMMAND_H

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

namespace Hephaestian
{

/**
 * @brief An action's position in the InputActionTable, which is also its bit in PlayerInputCommand.
 *
 * Look it up once by name (InputActionTable::findActionIndex) and keep it. Every machine loads the same
 * InputActions.json, so the same index means the same action on the server and on every client.
 */
using InputActionIndex = std::uint8_t;

/// Not an action: what findActionIndex gives for an unknown name. Never held, never pressed.
constexpr InputActionIndex c_NoInputAction{ 0xFF };
/// The most actions a table can hold: each one is a bit of a std::uint32_t
constexpr std::size_t c_MaximumInputActionCount{ 32 };

/**
 * @brief The bit an action occupies in PlayerInputCommand's bitfields.
 * @param ActionIndex The action.
 * @return A value with exactly that action's bit set, or 0 for c_NoInputAction (so it's never held or pressed).
 */
[[nodiscard]] constexpr std::uint32_t getInputActionBit(InputActionIndex ActionIndex) noexcept
{
	return ActionIndex < c_MaximumInputActionCount ? (std::uint32_t{ 1 } << ActionIndex) : 0;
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
	std::uint32_t m_HeldActionBits{ 0 };		///< Bit per InputActionIndex (getInputActionBit): held during this tick
	std::uint32_t m_PressedActionBits{ 0 };		///< Bit per InputActionIndex: went down since the previous command (a tap between two ticks still counts)
	glm::vec2 m_LookDeltaInPixels{ 0.0f };		///< Mouse movement since the previous command, +X right, +Y down
	bool m_IsMouseCursorCaptured{ false };		///< Whether the player was in mouse-look mode (cursor hidden and locked)

	/**
	 * @brief Whether an action is held during this tick.
	 * @param ActionIndex The action (c_NoInputAction is never held).
	 * @return True while its key is down.
	 */
	[[nodiscard]] bool isActionHeld(InputActionIndex ActionIndex) const noexcept { return (m_HeldActionBits & getInputActionBit(ActionIndex)) != 0; }
	/**
	 * @brief Whether an action went down since the previous command (true for exactly one tick per press).
	 * @param ActionIndex The action (c_NoInputAction is never pressed).
	 * @return True on the first tick after the press.
	 */
	[[nodiscard]] bool wasActionPressed(InputActionIndex ActionIndex) const noexcept { return (m_PressedActionBits & getInputActionBit(ActionIndex)) != 0; }
	/**
	 * @brief Two opposite actions as one axis, like forward/backward.
	 * @param PositiveActionIndex The action that counts as +1.
	 * @param NegativeActionIndex The action that counts as -1.
	 * @return +1, -1, or 0 for neither (or both).
	 */
	[[nodiscard]] float getActionAxis(InputActionIndex PositiveActionIndex, InputActionIndex NegativeActionIndex) const noexcept
	{
		return (isActionHeld(PositiveActionIndex) ? 1.0f : 0.0f) - (isActionHeld(NegativeActionIndex) ? 1.0f : 0.0f);
	}
};

}

#endif // !HEPHAESTIAN_PLAYERINPUTCOMMAND_H