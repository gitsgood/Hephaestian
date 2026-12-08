/**
 * @file KeyNames.h
 * @brief Readable names for GLFW key codes ("W", "LeftShift", "F5"), for key bindings in the settings file.
 */
#ifndef HEPHAESTIAN_KEYNAMES_H
#define HEPHAESTIAN_KEYNAMES_H

#include <optional>
#include <string>
#include <string_view>

namespace Hephaestian
{

/**
* @brief A key's name. GLFW key codes are positions on a US keyboard: "W" is the key where W is on a US layout.
* @param GlfwKeyCode GLFW_KEY_...
* @return Its name, or an empty string for a key without one (those can't be bound). Escape has none on purpose: it's
* reserved for releasing the mouse and cancelling a rebind.
*/
[[nodiscard]] std::string getKeyName(int GlfwKeyCode);

/**
* @brief Reads a key's name (the reverse of getKeyName).
* @param KeyName Like "W" or "LeftShift" (exact spelling).
* @return The GLFW key code, or std::nullopt for an unknown name.
*/
[[nodiscard]] std::optional<int> parseKeyName(std::string_view KeyName);

}

#endif // !HEPHAESTIAN_KEYNAMES_H