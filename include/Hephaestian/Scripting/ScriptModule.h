/**
 * @file ScriptModule.h
 * @brief One script: a compiled WebAssembly file, loaded into the runtime and ready to have its functions called.
 */
#ifndef HEPHAESTIAN_SCRIPTMODULE_H
#define HEPHAESTIAN_SCRIPTMODULE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Hephaestian/ECS/StableEntityIdentifier.h"

// WAMR's handle types, so this header doesn't need wasm_export.h (same names as there: they're the same types)
using wasm_module_t = struct WASMModuleCommon*;
using wasm_module_inst_t = struct WASMModuleInstanceCommon*;
using wasm_exec_env_t = struct WASMExecEnv*;
using wasm_function_inst_t = void*;

namespace Hephaestian::Scripting
{

class ScriptRuntime;

/**
 * @brief The functions the engine calls on a script, for each entity using it. A script exports the ones it needs:
 * a missing one is simply never called.
 *
 * Each takes the entity's stable identifier (a 64-bit integer) and returns nothing. In Rust:
 * @code
 * #[unsafe(export_name = "onTick")]
 * pub extern "C" fn on_tick(entity: u64) { ... }
 * @endcode
 */
enum class ScriptEntryPoint : std::uint8_t
{
	OnStart,	///< "onStart": once per entity, on the first tick it has the script
	OnTick,		///< "onTick": every simulation tick, after onStart
	Count		///< How many there are (not an entry point)
};

/**
 * @brief A script's exported name for an entry point.
 * @param EntryPoint The entry point.
 * @return Like "onTick".
 */
[[nodiscard]] const char* getScriptEntryPointName(ScriptEntryPoint EntryPoint) noexcept;

/**
 * @brief A script loaded from a .wasm (interpreted) or .aot (compiled ahead of time) file.
 *
 * Hot reload: reloadIfFileChanged() loads the new file next to the running one, and only swaps once the new one is
 * fully ready. A broken file (half written, failing to load, or exporting an entry point with the wrong signature)
 * leaves the running version in place.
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
	 * @return True if a new version was loaded.
	 */
	bool reloadIfFileChanged();

	/**
	 * @brief Calls one of the script's entry points for an entity. A script that traps (a Rust panic, an out-of-bounds
	 * access, unreachable) only fails this call: it's logged, and the script stays usable.
	 * @param EntryPoint Which one.
	 * @param Entity The entity it runs for.
	 * @return False if nothing is loaded or it trapped. True if it ran, or the script doesn't export it (nothing to do).
	 */
	bool callEntryPoint(ScriptEntryPoint EntryPoint, StableEntityIdentifier Entity);

	/**
	 * @brief Whether a version of the script is loaded and ready.
	 * @return True when callEntryPoint can run something.
	 */
	[[nodiscard]] bool isLoaded() const noexcept { return m_RunningScript.m_Instance != nullptr; }

	/**
	 * @brief Which version is running: goes up by one every time a load succeeds, so callers can tell a new version arrived.
	 * @return 1 for the first version, 0 while nothing ever loaded.
	 */
	[[nodiscard]] std::uint32_t getLoadedVersion() const noexcept { return m_LoadedVersion; }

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
		/// Looked up once per load instead of by name on every call (nullptr: the script doesn't export it)
		std::array<wasm_function_inst_t, static_cast<std::size_t>(ScriptEntryPoint::Count)> m_EntryPointFunctions{};
	};

	/**
	 * @brief Finds the entry points a freshly instantiated version exports, and checks their signatures.
	 * @param Script The new version (its instance must exist). Its m_EntryPointFunctions are filled in.
	 * @return False (logged) if one is exported with the wrong signature.
	 */
	bool findEntryPoints(LoadedScript& Script) const;

	/**
	 * @brief Frees a loaded version, in the reverse order it was created. Safe on a partly created or empty one.
	 * @param Script The version to free. Left empty.
	 */
	static void destroyLoadedScript(LoadedScript& Script);

	const ScriptRuntime& m_Runtime;										///< Must be running for anything to load
	std::filesystem::path m_ScriptFilePath;								///< The .wasm or .aot file
	std::string m_ScriptName;											///< The file name without extension, for the log
	LoadedScript m_RunningScript;										///< The version currently running (empty if none)
	std::uint32_t m_LoadedVersion{ 0 };									///< See getLoadedVersion
	std::optional<std::filesystem::file_time_type> m_LastTriedFileWriteTime;	///< The file's write time when load() last tried it (failed or not)
};

}

#endif // !HEPHAESTIAN_SCRIPTMODULE_H