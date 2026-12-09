/**
 * @file InputActionTable.h
 * @brief The game's input actions, read from a file instead of written in engine code.
 */
#ifndef HEPHAESTIAN_INPUTACTIONTABLE_H
#define HEPHAESTIAN_INPUTACTIONTABLE_H

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Hephaestian/Core/HashMap.h"
#include "Hephaestian/Input/PlayerInputCommand.h"

namespace Hephaestian
{

/**
 * @brief One thing a player can ask the game to do, named by what it means rather than by key.
 */
struct InputActionDefinition
{
	std::string m_ActionName;			///< "moveForward": how code, scripts and the settings ("keyBindings") refer to it. Never rename one: players' bindings for it would be forgotten.
	std::string m_DisplayName;			///< "Move forward": as the settings window shows it
	int m_DefaultGlfwKeyCode{ -1 };		///< GLFW_KEY_..., or -1 (GLFW_KEY_UNKNOWN) when it starts unbound
};

/**
 * @brief Every input action of the game, in file order: an action's position is its InputActionIndex, and its bit in
 * PlayerInputCommand.
 *
 * Loaded once at startup, before anything looks actions up (the indices handed out must never change while the game runs).
 */
class InputActionTable
{
public:
	/**
	 * @brief Reads the actions file. Broken entries (no name, a repeated name, past the 32nd) are skipped with a warning.
	 * @param InputActionsFilePath The file (assets/InputActions.json).
	 * @return False if the file couldn't be read at all (the table is then left as it was).
	 */
	bool loadFromJsonFile(const std::filesystem::path& InputActionsFilePath);

	/**
	 * @brief An action's index by name. Look it up once and keep the result.
	 * @param ActionName Like "moveForward".
	 * @return Its index, or c_NoInputAction if there's no such action.
	 */
	[[nodiscard]] InputActionIndex findActionIndex(std::string_view ActionName) const;

	/**
	 * @brief Every action, indexed by InputActionIndex.
	 * @return The actions.
	 */
	[[nodiscard]] const std::vector<InputActionDefinition>& getActions() const noexcept { return m_Actions; }

private:
	std::vector<InputActionDefinition> m_Actions;					///< Indexed by InputActionIndex
	HashMap<std::string, InputActionIndex> m_ActionIndicesByName;	///< Action name -> index
};

}

#endif // !HEPHAESTIAN_INPUTACTIONTABLE_H