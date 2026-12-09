/**
 * @file PlayerInputCommandBuilder.h
 * @brief Turns this machine's keyboard and mouse into one PlayerInputCommand per simulation tick.
 */
#ifndef HEPHAESTIAN_PLAYERINPUTCOMMANDBUILDER_H
#define HEPHAESTIAN_PLAYERINPUTCOMMANDBUILDER_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Hephaestian/Input/InputActionTable.h"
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
	 * @brief Starts with every action on its default key.
	 * @param InputActionsToBind The game's actions. Must outlive the builder, and be loaded already.
	 */
	explicit PlayerInputCommandBuilder(const InputActionTable& InputActionsToBind);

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
	 * @param ActionIndex The action (ignored if there's no such action).
	 * @param GlfwKeyCode GLFW_KEY_...
	 */
	void setKeyForAction(InputActionIndex ActionIndex, int GlfwKeyCode) noexcept;
	/**
	 * @brief The key bound to an action.
	 * @param ActionIndex The action.
	 * @return Its GLFW_KEY_... code, or GLFW_KEY_UNKNOWN if it's unbound or there's no such action.
	 */
	[[nodiscard]] int getKeyForAction(InputActionIndex ActionIndex) const noexcept;

	/**
	 * @brief Resets every action to its default key, then applies the player's changes on top. Unknown action or key
	 * names are skipped (and logged), so a typo in the file costs one binding, not all of them.
	 * @param KeyNamesByActionName HephaestianSettings::m_KeyBindingsByActionName.
	 */
	void applyKeyBindingOverrides(const std::map<std::string, std::string>& KeyNamesByActionName);

	/**
	 * @brief The actions being bound (for the settings window's list).
	 * @return The table given to the constructor.
	 */
	[[nodiscard]] const InputActionTable& getInputActionTable() const noexcept { return m_InputActions; }

private:
	/** @brief Every action back to its default key from the table. */
	void resetKeyBindingsToDefaults();

	const InputActionTable& m_InputActions;				///< The game's actions
	std::vector<int> m_GlfwKeyCodesByActionIndex;		///< Indexed by InputActionIndex, one per action in the table

	std::uint32_t m_HeldActionBits{ 0 };				///< The latest frame's held actions
	std::uint32_t m_UnconsumedPressedActionBits{ 0 };	///< Presses since the last command
	glm::vec2 m_UnconsumedLookDeltaInPixels{ 0.0f };	///< Mouse movement since the last command
	bool m_IsMouseCursorCaptured{ false };				///< The latest frame's capture state
};

}

#endif // !HEPHAESTIAN_PLAYERINPUTCOMMANDBUILDER_H