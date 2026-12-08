/**
 * @file PlayerInputCommandBuilder.cpp
 * @brief Key bindings, and gathering frames of input into per-tick commands.
 */
#include "Hephaestian/Input/PlayerInputCommandBuilder.h"

namespace Hephaestian
{

	std::array<int, c_InputActionCount> PlayerInputCommandBuilder::makeDefaultKeyBindings() noexcept
	{
		// Set by name rather than listed in order, so reordering InputAction can't silently swap keys
		std::array<int, c_InputActionCount> DefaultKeyBindings{};
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::MoveForward)] = GLFW_KEY_W;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::MoveBackward)] = GLFW_KEY_S;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::MoveLeft)] = GLFW_KEY_A;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::MoveRight)] = GLFW_KEY_D;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::MoveUp)] = GLFW_KEY_E;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::MoveDown)] = GLFW_KEY_Q;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::RollCounterClockwise)] = GLFW_KEY_Z;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::RollClockwise)] = GLFW_KEY_X;
		DefaultKeyBindings[static_cast<std::size_t>(InputAction::Sprint)] = GLFW_KEY_LEFT_SHIFT;
		return DefaultKeyBindings;
	}

	void PlayerInputCommandBuilder::collectFrameInput(const InputManager& Input, bool IsKeyboardUsedByUserInterface)
	{
		// Held: only the latest frame matters (it's a state). Pressed: added up until a command takes them (they're events).
		m_HeldActionBits = 0;
		if (!IsKeyboardUsedByUserInterface)
		{
			for (std::size_t ActionIndex = 0; ActionIndex < c_InputActionCount; ++ActionIndex)
			{
				const std::uint32_t ActionBit = getInputActionBit(static_cast<InputAction>(ActionIndex));
				const int BoundGlfwKeyCode = m_GlfwKeyCodesByAction[ActionIndex];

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

	void PlayerInputCommandBuilder::setKeyForAction(InputAction Action, int GlfwKeyCode) noexcept
	{
		if (Action != InputAction::Count)
		{
			m_GlfwKeyCodesByAction[static_cast<std::size_t>(Action)] = GlfwKeyCode;
		}
	}

	int PlayerInputCommandBuilder::getKeyForAction(InputAction Action) const noexcept
	{
		return Action != InputAction::Count ? m_GlfwKeyCodesByAction[static_cast<std::size_t>(Action)] : GLFW_KEY_UNKNOWN;
	}

}