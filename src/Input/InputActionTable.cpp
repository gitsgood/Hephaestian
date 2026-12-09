/**
 * @file InputActionTable.cpp
 * @brief Reading InputActions.json.
 */
#include "Hephaestian/Input/InputActionTable.h"

#include <optional>
#include <utility>

#include "glaze/glaze.hpp"

#include <Vulkanised/Logger.h>

#include "Hephaestian/Input/KeyNames.h"

 /**
  * @brief How InputActions.json is laid out (only used while reading it).
  */
namespace Hephaestian::InputActionFile
{

/**
 * @brief One action as written in the file.
 */
struct InputActionFileEntry
{
	std::string m_ActionName;						///< "name"
	std::optional<std::string> m_DisplayName;		///< "displayName": defaults to the name
	std::optional<std::string> m_DefaultKeyName;	///< "defaultKey": a key name (see getKeyName), unbound when missing
};

/**
 * @brief The whole file.
 */
struct InputActionFileContents
{
	std::vector<InputActionFileEntry> m_Actions;	///< "actions", in index order
};

}

/// @cond GLAZE_META
template <>
struct glz::meta<Hephaestian::InputActionFile::InputActionFileEntry>
{
	using T = Hephaestian::InputActionFile::InputActionFileEntry;
	static constexpr auto value = glz::object(
		"name", &T::m_ActionName,
		"displayName", &T::m_DisplayName,
		"defaultKey", &T::m_DefaultKeyName);
};

template <>
struct glz::meta<Hephaestian::InputActionFile::InputActionFileContents>
{
	using T = Hephaestian::InputActionFile::InputActionFileContents;
	static constexpr auto value = glz::object("actions", &T::m_Actions);
};
/// @endcond

namespace Hephaestian
{

bool InputActionTable::loadFromJsonFile(const std::filesystem::path& InputActionsFilePath)
{
	InputActionFile::InputActionFileContents LoadedFile{};
	std::string FileBuffer;
	const glz::error_ctx FileReadError = glz::read_file_json < glz::opts{ .error_on_unknown_keys = false } > (LoadedFile, InputActionsFilePath.string(), FileBuffer);
	if (FileReadError)
	{
		LOGE("Couldn't load the input actions {}:\n{}", InputActionsFilePath.string(), glz::format_error(FileReadError, FileBuffer));
		return false;
	}

	m_Actions.clear();
	m_ActionIndicesByName.clear();
	for (const InputActionFile::InputActionFileEntry& ActionEntry : LoadedFile.m_Actions)
	{
		if (ActionEntry.m_ActionName.empty())
		{
			LOGW("Input actions: an action has no name, skipped.");
			continue;
		}
		if (m_ActionIndicesByName.contains(ActionEntry.m_ActionName))
		{
			LOGW("Input actions: '{}' is listed twice, the second one is skipped.", ActionEntry.m_ActionName);
			continue;
		}
		if (m_Actions.size() >= c_MaximumInputActionCount)
		{
			LOGW("Input actions: at most {} actions fit in a command, '{}' and every action after it are skipped.", c_MaximumInputActionCount, ActionEntry.m_ActionName);
			break;
		}

		InputActionDefinition NewAction{};
		NewAction.m_ActionName = ActionEntry.m_ActionName;
		NewAction.m_DisplayName = ActionEntry.m_DisplayName.value_or(ActionEntry.m_ActionName);
		if (ActionEntry.m_DefaultKeyName.has_value())
		{
			if (const std::optional<int> DefaultGlfwKeyCode = parseKeyName(ActionEntry.m_DefaultKeyName.value()))
			{
				NewAction.m_DefaultGlfwKeyCode = DefaultGlfwKeyCode.value();
			}
			else
			{
				LOGW("Input actions: '{}' has an unknown default key '{}', it starts unbound.", ActionEntry.m_ActionName, ActionEntry.m_DefaultKeyName.value());
			}
		}

		// Its position is its index (and its bit in every command)
		m_ActionIndicesByName.emplace(NewAction.m_ActionName, static_cast<InputActionIndex>(m_Actions.size()));
		m_Actions.push_back(std::move(NewAction));
	}

	LOG("Loaded {} input actions from {}", m_Actions.size(), InputActionsFilePath.filename().string());
	return true;
}

InputActionIndex InputActionTable::findActionIndex(std::string_view ActionName) const
{
	const auto FoundAction = m_ActionIndicesByName.find(ActionName);
	return FoundAction != m_ActionIndicesByName.end() ? FoundAction->second : c_NoInputAction;
}

}