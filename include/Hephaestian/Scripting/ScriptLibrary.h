/**
 * @file ScriptLibrary.h
 * @brief Every script the game has loaded, one copy per file, and their hot reload.
 */
#ifndef HEPHAESTIAN_SCRIPTLIBRARY_H
#define HEPHAESTIAN_SCRIPTLIBRARY_H

#include <chrono>
#include <memory>
#include <string>
#include <string_view>

#include "Hephaestian/Core/HashMap.h"
#include "Hephaestian/Scripting/ScriptModule.h"

namespace Hephaestian::Scripting
{

class ScriptRuntime;

/**
 * @brief Loads each script file once, however many entities use it, and reloads the ones that change on disk.
 *
 * Scripts stay loaded until the library is destroyed (they're small), so the pointers it hands out stay valid: a hot
 * reload swaps what runs inside the same ScriptModule.
 */
class ScriptLibrary
{
public:
	/**
	 * @brief An empty library.
	 * @param Runtime The runtime scripts run in. Must outlive the library.
	 */
	explicit ScriptLibrary(const ScriptRuntime& Runtime);

	/**
	 * @brief The script for a file, loaded the first time it's asked for.
	 *
	 * A file that fails to load still gets its ScriptModule (not loaded, the error logged once): when the file is fixed
	 * or appears, pollScriptFilesForChanges loads it, and every entity using it picks it up.
	 * @param ScriptAssetPath Relative to the assets folder, like "Scripts/hello_rust.wasm".
	 * @return The script, or nullptr for an empty path. Owned by the library.
	 */
	[[nodiscard]] ScriptModule* getOrLoadScript(std::string_view ScriptAssetPath);

	/**
	 * @brief Reloads every script whose file changed. Call every frame: it only looks at the files twice a second.
	 */
	void pollScriptFilesForChanges();

private:
	const ScriptRuntime& m_Runtime;												///< What every script runs in
	HashMap<std::string, std::unique_ptr<ScriptModule>> m_ScriptsByAssetPath;	///< Asset path -> its script (unique_ptr: ScriptModule can't move, and the map moves its entries)
	std::chrono::steady_clock::time_point m_LastPollTime;						///< When pollScriptFilesForChanges last looked at the files
};

}

#endif // !HEPHAESTIAN_SCRIPTLIBRARY_H