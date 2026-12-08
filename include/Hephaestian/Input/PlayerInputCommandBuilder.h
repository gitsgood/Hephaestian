/**
 * @file PlayerInputCommandBuilder.h
 * @brief Turns this machine's keyboard and mouse into one PlayerInputCommand per simulation tick.
 */
#ifndef HEPHAESTIAN_PLAYERINPUTCOMMANDBUILDER_H
#define HEPHAESTIAN_PLAYERINPUTCOMMANDBUILDER_H

#include <array>
#include <cstdint>
#include <map>
#include <string>

#include "Hephaestian/Input/InputManager.h"
#include "Hephaestian/Input/PlayerInputCommand.h"

namespace Hephaestian
{

/**
* @brief The bridge between frames and ticks for the local player: keys become actions, and everything that happened
* since the last tick goes into the next command.
*
* Usage:
* @code
* Builder.collectFrameInput(Input, ImGui::GetIO().WantCaptureKeyboard);	// once per frame
* while (a tick is due)
* {
*     Scene.runSimulationTick(Builder.buildCommandForTick(Scene.getCurrentSimulationTickNumber() + 1), ...);
* }
* @endcode
* Frames and ticks don't line up, so: held actions are the latest frame's state; presses and mouse movement add up
* until a command takes them, so a frame with no tick loses nothing and a frame with two ticks doesn't count them twice.
*/
class PlayerInputCommandBuilder
{
public:
	/**
	* @brief Reads this frame's keyboard and mouse. Call once per frame, before the ticks.
	* @param Input This frame's keyboard and mouse state.
	* @param IsKeyboardUsedByUserInterface True while the UI wants the keys (typing in an ImGui field): the game then
	* sees no keys held or pressed.
	*/
	void collectFrameInput(const InputManager& Input, bool IsKeyboardUsedByUserInterface);
	/**
	* @brief The command for the next tick, made of everything collected since the previous one. Uses up the presses
	* and the mouse movement.
	* @param TickNumber The tick it's for (Scene::getCurrentSimulationTickNumber() + 1).
	* @return The command.
	*/
	[[nodiscard]] PlayerInputCommand buildCommandForTick(std::uint64_t TickNumber);

	/**
	* @brief Binds a key to an action (replacing its previous key).
	* @param Action The action.
	* @param GlfwKeyCode GLFW_KEY_...
	*/
	void setKeyForAction(InputAction Action, int GlfwKeyCode) noexcept;
	/**
	* @brief The key bound to an action.
	* @param Action The action.
	* @return Its GLFW_KEY_... code.
	*/
	[[nodiscard]] int getKeyForAction(InputAction Action) const noexcept;

	/**
	 * @brief Resets every action to its default key, then applies the player's changes on top. Unknown action or key
	 * names are skipped (and logged), so a typo in the file costs one binding, not all of them.
	 * @param KeyNamesByActionName HephaestianSettings::m_KeyBindingsByActionName.
	 */
	void applyKeyBindingOverrides(const std::map<std::string, std::string>& KeyNamesByActionName);

private:
	/**
	* @brief The default bindings: WASD to move, E/Q up and down, Z/X to roll, left Shift to sprint.
	* @return A GLFW key code per action, indexed by InputAction.
	*/
	[[nodiscard]] static std::array<int, c_InputActionCount> makeDefaultKeyBindings() noexcept;

	std::array<int, c_InputActionCount> m_GlfwKeyCodesByAction{ makeDefaultKeyBindings() };	///< Indexed by InputAction

	std::uint32_t m_HeldActionBits{ 0 };				///< The latest frame's held actions
	std::uint32_t m_UnconsumedPressedActionBits{ 0 };	///< Presses since the last command
	glm::vec2 m_UnconsumedLookDeltaInPixels{ 0.0f };	///< Mouse movement since the last command
	bool m_IsMouseCursorCaptured{ false };				///< The latest frame's capture state
};

}

#endif // !HEPHAESTIAN_PLAYERINPUTCOMMANDBUILDER_H