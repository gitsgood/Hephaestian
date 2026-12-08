/**
 * @file KeyNames.cpp
 * @brief The key name table.
 */
#include "Hephaestian/Input/KeyNames.h"

#include <GLFW/glfw3.h>

namespace Hephaestian
{

std::string getKeyName(int GlfwKeyCode)
{
	// GLFW numbers letters and digits with their ASCII codes, and the function and keypad keys in order
	if (GlfwKeyCode >= GLFW_KEY_A && GlfwKeyCode <= GLFW_KEY_Z) { return std::string(1, static_cast<char>(GlfwKeyCode)); }
	if (GlfwKeyCode >= GLFW_KEY_0 && GlfwKeyCode <= GLFW_KEY_9) { return std::string(1, static_cast<char>(GlfwKeyCode)); }
	if (GlfwKeyCode >= GLFW_KEY_F1 && GlfwKeyCode <= GLFW_KEY_F25) { return "F" + std::to_string(GlfwKeyCode - GLFW_KEY_F1 + 1); }
	if (GlfwKeyCode >= GLFW_KEY_KP_0 && GlfwKeyCode <= GLFW_KEY_KP_9) { return "Keypad" + std::to_string(GlfwKeyCode - GLFW_KEY_KP_0); }

	switch (GlfwKeyCode)
	{
	case GLFW_KEY_SPACE:			return "Space";
	case GLFW_KEY_LEFT_SHIFT:		return "LeftShift";
	case GLFW_KEY_RIGHT_SHIFT:		return "RightShift";
	case GLFW_KEY_LEFT_CONTROL:		return "LeftControl";
	case GLFW_KEY_RIGHT_CONTROL:	return "RightControl";
	case GLFW_KEY_LEFT_ALT:			return "LeftAlt";
	case GLFW_KEY_RIGHT_ALT:		return "RightAlt";
	case GLFW_KEY_TAB:				return "Tab";
	case GLFW_KEY_CAPS_LOCK:		return "CapsLock";
	case GLFW_KEY_ENTER:			return "Enter";
	case GLFW_KEY_BACKSPACE:		return "Backspace";
	case GLFW_KEY_UP:				return "Up";
	case GLFW_KEY_DOWN:				return "Down";
	case GLFW_KEY_LEFT:				return "Left";
	case GLFW_KEY_RIGHT:			return "Right";
	case GLFW_KEY_INSERT:			return "Insert";
	case GLFW_KEY_DELETE:			return "Delete";
	case GLFW_KEY_HOME:				return "Home";
	case GLFW_KEY_END:				return "End";
	case GLFW_KEY_PAGE_UP:			return "PageUp";
	case GLFW_KEY_PAGE_DOWN:		return "PageDown";
	case GLFW_KEY_COMMA:			return "Comma";
	case GLFW_KEY_PERIOD:			return "Period";
	case GLFW_KEY_SLASH:			return "Slash";
	case GLFW_KEY_SEMICOLON:		return "Semicolon";
	case GLFW_KEY_APOSTROPHE:		return "Apostrophe";
	case GLFW_KEY_MINUS:			return "Minus";
	case GLFW_KEY_EQUAL:			return "Equal";
	case GLFW_KEY_LEFT_BRACKET:		return "LeftBracket";
	case GLFW_KEY_RIGHT_BRACKET:	return "RightBracket";
	case GLFW_KEY_BACKSLASH:		return "Backslash";
	case GLFW_KEY_GRAVE_ACCENT:		return "GraveAccent";
	default:						return {};
	}
}

std::optional<int> parseKeyName(std::string_view KeyName)
{
	if (KeyName.empty())
	{
		return std::nullopt;
	}
	// Only runs when the bindings change, so checking every code is fine (about 350 of them)
	for (int GlfwKeyCode = 0; GlfwKeyCode <= GLFW_KEY_LAST; ++GlfwKeyCode)
	{
		if (getKeyName(GlfwKeyCode) == KeyName)
		{
			return GlfwKeyCode;
		}
	}
	return std::nullopt;
}

}