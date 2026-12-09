/**
 * @file ScriptRuntime.h
 * @brief The WebAssembly runtime (WAMR) that every script runs in, and the engine functions scripts can call.
 */
#ifndef HEPHAESTIAN_SCRIPTRUNTIME_H
#define HEPHAESTIAN_SCRIPTRUNTIME_H

namespace Hephaestian::Scripting
{

/**
 * @brief Starts WAMR and registers the host functions (the engine functions scripts import, from the "hephaestian"
 * import module). Stops it again when destroyed.
 *
 * WAMR's runtime is global to the process: create exactly one, before any ScriptModule, and destroy it after the last one.
 */
class ScriptRuntime
{
public:
	ScriptRuntime();
	~ScriptRuntime();

	ScriptRuntime(const ScriptRuntime&) = delete;
	ScriptRuntime& operator=(const ScriptRuntime&) = delete;
	ScriptRuntime(ScriptRuntime&&) = delete;
	ScriptRuntime& operator=(ScriptRuntime&&) = delete;

	/**
	 * @brief Whether WAMR started and the host functions were registered. Scripts can't be loaded otherwise.
	 * @return True when scripts can run.
	 */
	[[nodiscard]] bool isInitialised() const noexcept { return m_IsInitialised; }

private:
	bool m_IsInitialised{ false };	///< WAMR is running (and must be destroyed with us)
};

}

#endif // !HEPHAESTIAN_SCRIPTRUNTIME_H