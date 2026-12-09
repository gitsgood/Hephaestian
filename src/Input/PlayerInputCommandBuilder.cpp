/**
 * @file PlayerInputCommandBuilder.cpp
 * @brief Key bindings, and gathering frames of input into per-tick commands.
 */
#include "Hephaestian/Input/PlayerInputCommandBuilder.h"

#include <optional>

#include <Vulkanised/Logger.h>

#include "Hephaestian/Input/KeyNames.h"

namespace Hephaestian
{

PlayerInputCommandBuilder::PlayerInputCommandBuilder(const InputActionTable& InputActionsToBind)
	: m_InputActions(InputActionsToBind)
{
	resetKeyBindingsToDefaults();
}

void PlayerInputCommandBuilder::resetKeyBindingsToDefaults()
{
	m_GlfwKeyCodesByActionIndex.clear();
	for (const InputActionDefinition& Action : m_InputActions.getActions())
	{
		m_GlfwKeyCodesByActionIndex.push_back(Action.m_DefaultGlfwKeyCode);
	}
}

void PlayerInputCommandBuilder::collectFrameInput(const InputManager& Input, bool IsKeyboardUsedByUserInterface)
{
	// Held: only the latest frame matters (it's a state). Pressed: added up until a command takes them (they're events).
	m_HeldActionBits = 0;
	if (!IsKeyboardUsedByUserInterface)
	{
		for (std::size_t ActionIndex = 0; ActionIndex < m_GlfwKeyCodesByActionIndex.size(); ++ActionIndex)
		{
			const std::uint32_t ActionBit = getInputActionBit(static_cast<InputActionIndex>(ActionIndex));
			const int BoundGlfwKeyCode = m_GlfwKeyCodesByActionIndex[ActionIndex];	// An unbound action (-1) is never held: InputManager checks the range

			if (Input.isKeyHeld(BoundGlfwKeyCode))
			{
				m_HeldActionBits |= ActionBit;
			}
			if (Input.wasKeyPressedThisFrame(BoundGlfwKeyCode))
			{
				m_UnconsumedPressedActionBits |= ActionBit;
			}
		}
	}

	m_IsMouseCursorCaptured = Input.isMouseCursorCaptured();
	m_UnconsumedLookDeltaInPixels += Input.getMouseMovementDeltaThisFrame();
}

PlayerInputCommand PlayerInputCommandBuilder::buildCommandForTick(std::uint64_t TickNumber)
{
	PlayerInputCommand NewCommand{};
	NewCommand.m_TickNumber = TickNumber;
	NewCommand.m_HeldActionBits = m_HeldActionBits;
	NewCommand.m_PressedActionBits = m_UnconsumedPressedActionBits;
	NewCommand.m_LookDeltaInPixels = m_UnconsumedLookDeltaInPixels;
	NewCommand.m_IsMouseCursorCaptured = m_IsMouseCursorCaptured;

	// Used up: a second tick in the same frame gets no presses and no mouse movement, only the held actions
	m_UnconsumedPressedActionBits = 0;
	m_UnconsumedLookDeltaInPixels = glm::vec2(0.0f);
	return NewCommand;
}

void PlayerInputCommandBuilder::setKeyForAction(InputActionIndex ActionIndex, int GlfwKeyCode) noexcept
{
	if (ActionIndex < m_GlfwKeyCodesByActionIndex.size())
	{
		m_GlfwKeyCodesByActionIndex[ActionIndex] = GlfwKeyCode;
	}
}

int PlayerInputCommandBuilder::getKeyForAction(InputActionIndex ActionIndex) const noexcept
{
	return ActionIndex < m_GlfwKeyCodesByActionIndex.size() ? m_GlfwKeyCodesByActionIndex[ActionIndex] : GLFW_KEY_UNKNOWN;
}

void PlayerInputCommandBuilder::applyKeyBindingOverrides(const std::map<std::string, std::string>& KeyNamesByActionName)
{
	// From the defaults every time: a binding removed from the file must go back to its default
	resetKeyBindingsToDefaults();

	for (const auto& [ActionName, KeyName] : KeyNamesByActionName)
	{
		const InputActionIndex ActionIndex = m_InputActions.findActionIndex(ActionName);
		if (ActionIndex == c_NoInputAction)
		{
			LOGW("Settings: keyBindings has an unknown action '{}', skipped.", ActionName);
			continue;
		}
		const std::optional<int> GlfwKeyCode = parseKeyName(KeyName);
		if (!GlfwKeyCode.has_value())
		{
			LOGW("Settings: keyBindings gives '{}' an unknown key '{}', keeping its default.", ActionName, KeyName);
			continue;
		}
		m_GlfwKeyCodesByActionIndex[ActionIndex] = GlfwKeyCode.value();
	}
}

}