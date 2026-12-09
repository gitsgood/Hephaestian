/**
 * @file ScriptModule.cpp
 * @brief Loading, hot reloading and calling into one script.
 */
#include "Hephaestian/Scripting/ScriptModule.h"

#include <array>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include <wasm_export.h>

#include <Vulkanised/Logger.h>

#include "Hephaestian/Scripting/ScriptRuntime.h"

namespace Hephaestian::Scripting
{

namespace
{

	/// Room on the script's own call stack (inside WAMR, not in the script's memory). Plenty for game logic; deep recursion traps instead of crashing the engine.
	constexpr std::uint32_t c_ScriptStackSizeInBytes{ 64 * 1024 };

	/// An extra heap WAMR would manage inside the script's memory. Rust and AssemblyScript bring their own allocator: none needed.
	constexpr std::uint32_t c_HostManagedHeapSizeInBytes{ 0 };

}

ScriptModule::ScriptModule(const ScriptRuntime& Runtime, std::filesystem::path ScriptFilePath)
	: m_Runtime(Runtime)
	, m_ScriptFilePath(std::move(ScriptFilePath))
	, m_ScriptName(m_ScriptFilePath.stem().string())
{
}

ScriptModule::~ScriptModule()
{
	destroyLoadedScript(m_RunningScript);
}

bool ScriptModule::load()
{
	if (!m_Runtime.isInitialised())
	{
		LOGE("Script {}: the WebAssembly runtime isn't running, it can't be loaded.", m_ScriptName);
		return false;
	}

	// Remembered even if loading fails: a broken file isn't retried (and logged) again until it changes
	std::error_code WriteTimeError;
	const std::filesystem::file_time_type FileWriteTime = std::filesystem::last_write_time(m_ScriptFilePath, WriteTimeError);
	m_LastTriedFileWriteTime = WriteTimeError ? std::nullopt : std::optional{ FileWriteTime };

	LoadedScript NewScript;
	std::ifstream ScriptFileStream(m_ScriptFilePath, std::ios::binary);
	if (!ScriptFileStream)
	{
		LOGE("Script {}: couldn't open {}.", m_ScriptName, m_ScriptFilePath.string());
		return false;
	}
	NewScript.m_FileBytes.assign(std::istreambuf_iterator<char>(ScriptFileStream), std::istreambuf_iterator<char>());

	std::array<char, 256> ErrorText{};
	NewScript.m_Module = wasm_runtime_load(NewScript.m_FileBytes.data(), static_cast<std::uint32_t>(NewScript.m_FileBytes.size()), ErrorText.data(), static_cast<std::uint32_t>(ErrorText.size()));
	if (NewScript.m_Module == nullptr)
	{
		LOGE("Script {}: couldn't load {}: {}", m_ScriptName, m_ScriptFilePath.string(), ErrorText.data());
		destroyLoadedScript(NewScript);
		return false;
	}

	NewScript.m_Instance = wasm_runtime_instantiate(NewScript.m_Module, c_ScriptStackSizeInBytes, c_HostManagedHeapSizeInBytes, ErrorText.data(), static_cast<std::uint32_t>(ErrorText.size()));
	if (NewScript.m_Instance == nullptr)
	{
		LOGE("Script {}: couldn't start {}: {}", m_ScriptName, m_ScriptFilePath.string(), ErrorText.data());
		destroyLoadedScript(NewScript);
		return false;
	}

	NewScript.m_ExecutionEnvironment = wasm_runtime_create_exec_env(NewScript.m_Instance, c_ScriptStackSizeInBytes);
	if (NewScript.m_ExecutionEnvironment == nullptr)
	{
		LOGE("Script {}: couldn't create its call stack.", m_ScriptName);
		destroyLoadedScript(NewScript);
		return false;
	}

	// Host functions find out which script called them through this
	wasm_runtime_set_custom_data(NewScript.m_Instance, this);

	// Fully ready: only now does the old version go
	const bool WasReloaded = isLoaded();
	std::swap(m_RunningScript, NewScript);
	destroyLoadedScript(NewScript);
	LOG("Script {}: {} {}", m_ScriptName, WasReloaded ? "reloaded" : "loaded", m_ScriptFilePath.string());
	return true;
}

bool ScriptModule::reloadIfFileChanged()
{
	std::error_code WriteTimeError;
	const std::filesystem::file_time_type FileWriteTime = std::filesystem::last_write_time(m_ScriptFilePath, WriteTimeError);
	if (WriteTimeError || FileWriteTime == m_LastTriedFileWriteTime)
	{
		return false;	// Gone for a moment (being replaced), or nothing new
	}
	return load();
}

bool ScriptModule::callExport(const char* ExportName)
{
	if (!isLoaded())
	{
		return false;
	}

	const wasm_function_inst_t ExportedFunction = wasm_runtime_lookup_function(m_RunningScript.m_Instance, ExportName);
	if (ExportedFunction == nullptr)
	{
		return false;	// Not every script has every function: quietly nothing to do
	}

	if (!wasm_runtime_call_wasm(m_RunningScript.m_ExecutionEnvironment, ExportedFunction, 0, nullptr))
	{
		LOGE("Script {}: {} failed: {}", m_ScriptName, ExportName, wasm_runtime_get_exception(m_RunningScript.m_Instance));
		wasm_runtime_clear_exception(m_RunningScript.m_Instance);	// Otherwise every later call fails with the same exception
		return false;
	}
	return true;
}

void ScriptModule::destroyLoadedScript(LoadedScript& Script)
{
	if (Script.m_ExecutionEnvironment != nullptr)
	{
		wasm_runtime_destroy_exec_env(Script.m_ExecutionEnvironment);
	}
	if (Script.m_Instance != nullptr)
	{
		wasm_runtime_deinstantiate(Script.m_Instance);
	}
	if (Script.m_Module != nullptr)
	{
		wasm_runtime_unload(Script.m_Module);
	}
	Script = LoadedScript{};	// The bytes go last: WAMR used them until the module was unloaded
}

}