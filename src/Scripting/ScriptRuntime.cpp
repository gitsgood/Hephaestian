/**
 * @file ScriptRuntime.cpp
 * @brief Starting and stopping WAMR, and the host functions scripts can call.
 */
#include "Hephaestian/Scripting/ScriptRuntime.h"

#include <cstdint>
#include <string_view>

#include <wasm_export.h>

#include <Vulkanised/Logger.h>

#include "Hephaestian/Scripting/ScriptModule.h"

namespace Hephaestian::Scripting
{

namespace
{

	/**
	 * @brief hephaestian.log(text, length): writes a line to the engine's log, with the script's name in front.
	 *
	 * Signature "(*~)": WAMR checks that the whole text lies inside the script's memory before calling us, and hands us a
	 * real pointer to it. A script can't make us read outside its own memory.
	 * @param ExecutionEnvironment The calling script's execution environment (who called).
	 * @param Text The text, in the script's memory. Not null terminated.
	 * @param TextLengthInBytes Its length in bytes (UTF-8).
	 */
	void hostLog(wasm_exec_env_t ExecutionEnvironment, const char* Text, std::uint32_t TextLengthInBytes)
	{
		const wasm_module_inst_t CallingInstance = wasm_runtime_get_module_inst(ExecutionEnvironment);
		const ScriptModule* const CallingScript = static_cast<const ScriptModule*>(wasm_runtime_get_custom_data(CallingInstance));
		const std::string_view ScriptName = CallingScript != nullptr ? CallingScript->getScriptName() : std::string_view{ "unknown script" };
		LOG("[{}] {}", ScriptName, std::string_view{ Text, TextLengthInBytes });
	}

}

	ScriptRuntime::ScriptRuntime()
	{
		// Scripts' memory comes from the normal heap (malloc/free), no fixed size pool to outgrow
		RuntimeInitArgs RuntimeInitialisationArguments{};
		RuntimeInitialisationArguments.mem_alloc_type = Alloc_With_System_Allocator;
		if (!wasm_runtime_full_init(&RuntimeInitialisationArguments))
		{
			LOGE("Scripting: the WebAssembly runtime couldn't start, scripts won't run.");
			return;
		}
		m_IsInitialised = true;

		// WAMR keeps a pointer to this array (and may sort it), so it lives as long as the program: static, and not const.
		// Must be registered before any script is loaded: imports are resolved when a module loads.
		static NativeSymbol HostFunctions[] = {
			{ "log", reinterpret_cast<void*>(&hostLog), "(*~)", nullptr },
		};
		if (!wasm_runtime_register_natives("hephaestian", HostFunctions, static_cast<std::uint32_t>(std::size(HostFunctions))))
		{
			LOGE("Scripting: the host functions couldn't be registered, scripts won't run.");
			wasm_runtime_destroy();
			m_IsInitialised = false;
		}
	}

	ScriptRuntime::~ScriptRuntime()
	{
		if (m_IsInitialised)
		{
			wasm_runtime_destroy();
		}
	}

}