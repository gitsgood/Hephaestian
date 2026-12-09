/**
 * @file ScriptLibrary.cpp
 * @brief Loading each script file once, and hot reloading the ones that change.
 */
#include "Hephaestian/Scripting/ScriptLibrary.h"

#include "Hephaestian/Core/AssetPaths.h"

namespace Hephaestian::Scripting
{

namespace
{

	/// How often pollScriptFilesForChanges looks at the files (it asks the file system once per script)
	constexpr std::chrono::milliseconds c_ScriptFilePollingInterval{ 500 };

}

ScriptLibrary::ScriptLibrary(const ScriptRuntime& Runtime)
	: m_Runtime(Runtime)
{
}

ScriptModule* ScriptLibrary::getOrLoadScript(std::string_view ScriptAssetPath)
{
	if (ScriptAssetPath.empty())
	{
		return nullptr;
	}

	if (const auto FoundScript = m_ScriptsByAssetPath.find(ScriptAssetPath); FoundScript != m_ScriptsByAssetPath.end())
	{
		return FoundScript->second.get();
	}

	// Debug builds read it from the repository's assets folder (Core/AssetPaths.h), so rebuilding it there hot reloads it
	auto NewScript = std::make_unique<ScriptModule>(m_Runtime, resolveAssetPath(ScriptAssetPath));
	NewScript->load();	// Kept even if it fails (logged): see getOrLoadScript's description
	ScriptModule* const NewScriptPointer = NewScript.get();
	m_ScriptsByAssetPath.emplace(std::string(ScriptAssetPath), std::move(NewScript));
	return NewScriptPointer;
}

void ScriptLibrary::pollScriptFilesForChanges()
{
	const std::chrono::steady_clock::time_point CurrentTime = std::chrono::steady_clock::now();
	if (CurrentTime - m_LastPollTime < c_ScriptFilePollingInterval)
	{
		return;
	}
	m_LastPollTime = CurrentTime;

	for (auto& [ScriptAssetPath, Script] : m_ScriptsByAssetPath)
	{
		Script->reloadIfFileChanged();
	}
}

}