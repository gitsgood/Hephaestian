/**
 * @file ScriptModule.h
 * @brief One script: a compiled WebAssembly file, loaded into the runtime and ready to have its functions called.
 */
#ifndef HEPHAESTIAN_SCRIPTMODULE_H
#define HEPHAESTIAN_SCRIPTMODULE_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// WAMR's handle types, so this header doesn't need wasm_export.h (same names as there: they're the same types)
using wasm_module_t = struct WASMModuleCommon*;
using wasm_module_inst_t = struct WASMModuleInstanceCommon*;
using wasm_exec_env_t = struct WASMExecEnv*;

namespace Hephaestian::Scripting
{

class ScriptRuntime;

/**
 * @brief A script loaded from a .wasm (interpreted) or .aot (compiled ahead of time) file.
 *
 * Hot reload: reloadIfFileChanged() loads the new file next to the running one, and only swaps once the new one is
 * fully ready. A broken file (half written, or failing to load) leaves the running version in place.
 * Reloading starts the script over: everything it kept in its own memory (globals, statics) is gone. Game state belongs
 * in components, which a reload doesn't touch.
 */
class ScriptModule
{
public:
	/**
	 * @brief Nothing is loaded yet: call load().
	 * @param Runtime The runtime it runs in. Must outlive this script.
	 * @param ScriptFilePath The .wasm or .aot file.
	 */
	ScriptModule(const ScriptRuntime& Runtime, std::filesystem::path ScriptFilePath);
	~ScriptModule();

	// WAMR is told where this object lives (host functions find their script through it), so it can't move
	ScriptModule(const ScriptModule&) = delete;
	ScriptModule& operator=(const ScriptModule&) = delete;
	ScriptModule(ScriptModule&&) = delete;
	ScriptModule& operator=(ScriptModule&&) = delete;

	/**
	 * @brief Loads the file and gets it ready to run. If a version is already running, it's replaced only on success.
	 * @return True if the file's version is now the one running.
	 */
	bool load();

	/**
	 * @brief Loads the file again if it changed on disk since it was last tried. Cheap enough to call twice a second,
	 * not every frame (it asks the file system).
	 * @return True if a new version was loaded (the caller usually calls its "onStart" again).
	 */
	bool reloadIfFileChanged();

	/**
	 * @brief Calls a function the script exports, taking nothing and returning nothing. A script that traps (a Rust
	 * panic, an out-of-bounds access, unreachable) only fails this call: it's logged, and the script stays usable.
	 * @param ExportName The exported name, like "onStart". Null terminated.
	 * @return False if nothing is loaded, there's no such export, or it trapped.
	 */
	bool callExport(const char* ExportName);

	/**
	 * @brief Whether a version of the script is loaded and ready.
	 * @return True when callExport can run something.
	 */
	[[nodiscard]] bool isLoaded() const noexcept { return m_RunningScript.m_Instance != nullptr; }

	/**
	 * @brief The script's name in the log: its file name without the extension.
	 * @return "hello_rust" for Scripts/hello_rust.wasm.
	 */
	[[nodiscard]] std::string_view getScriptName() const noexcept { return m_ScriptName; }

private:
	/**
	 * @brief Everything WAMR needs for one loaded version of the file, in the order it's created.
	 */
	struct LoadedScript
	{
		std::vector<std::uint8_t> m_FileBytes;						///< WAMR reads from (and may write into) these until the module is unloaded
		wasm_module_t m_Module{ nullptr };							///< The parsed (and checked) code
		wasm_module_inst_t m_Instance{ nullptr };					///< Its memory, globals and tables: the running script
		wasm_exec_env_t m_ExecutionEnvironment{ nullptr };			///< The call stack calls into it run on
	};

	/**
	 * @brief Frees a loaded version, in the reverse order it was created. Safe on a partly created or empty one.
	 * @param Script The version to free. Left empty.
	 */
	static void destroyLoadedScript(LoadedScript& Script);

	const ScriptRuntime& m_Runtime;										///< Must be running for anything to load
	std::filesystem::path m_ScriptFilePath;								///< The .wasm or .aot file
	std::string m_ScriptName;											///< The file name without extension, for the log
	LoadedScript m_RunningScript;										///< The version currently running (empty if none)
	std::optional<std::filesystem::file_time_type> m_LastTriedFileWriteTime;	///< The file's write time when load() last tried it (failed or not)
};

}

#endif // !HEPHAESTIAN_SCRIPTMODULE_H