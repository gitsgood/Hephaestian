/**
 * @file ScriptSystems.cpp
 * @brief Running each entity's script.
 */
#include "Hephaestian/ECS/Systems/ScriptSystems.h"

#include <Vulkanised/Logger.h>

#include "Hephaestian/ECS/Components.h"

namespace Hephaestian::Systems
{

namespace
{

	/**
	 * @brief Stops running a script on an entity until a new version of the script loads.
	 * @param Instance The entity's script state.
	 * @param RunningScript The script that just trapped.
	 * @param Entity The entity (for the log).
	 */
	void pauseScriptOnEntity(Components::ScriptInstanceComponent& Instance, const Scripting::ScriptModule& RunningScript, StableEntityIdentifier Entity)
	{
		Instance.m_FailedInScriptVersion = RunningScript.getLoadedVersion();
		LOGW("Script {}: paused on entity {} until the script changes.", RunningScript.getScriptName(), formatStableEntityIdentifier(Entity));
	}

}

void runEntityScripts(entt::registry& Registry, Scripting::ScriptLibrary& Scripts)
{
	using Scripting::ScriptEntryPoint;

	// Adding ScriptInstanceComponent while iterating is fine: the view walks the other two storages, not that one
	const auto ScriptedEntities = Registry.view<Components::ScriptComponent, Components::StableIdentifierComponent>();
	for (const auto [Entity, Script, StableIdentifier] : ScriptedEntities.each())
	{
		Components::ScriptInstanceComponent& Instance = Registry.get_or_emplace<Components::ScriptInstanceComponent>(Entity);

		// First time (a new instance has no path), or the path changed (inspector, or a script later): look it up, start over
		if (Instance.m_ScriptAssetPath != Script.m_ScriptAssetPath)
		{
			Instance = Components::ScriptInstanceComponent{};
			Instance.m_ScriptAssetPath = Script.m_ScriptAssetPath;
			Instance.m_Script = Scripts.getOrLoadScript(Script.m_ScriptAssetPath);
		}

		Scripting::ScriptModule* const RunningScript = Instance.m_Script;
		if (RunningScript == nullptr || !RunningScript->isLoaded() || Instance.m_FailedInScriptVersion == RunningScript->getLoadedVersion())
		{
			continue;	// No script, not loaded (yet), or paused: it trapped on this entity, and no newer version has loaded since
		}

		// onStart failing means onTick doesn't run: the entity never finished starting. A fixed version retries onStart.
		if (!Instance.m_HasStarted)
		{
			if (!RunningScript->callEntryPoint(ScriptEntryPoint::OnStart, StableIdentifier.m_Identifier))
			{
				pauseScriptOnEntity(Instance, *RunningScript, StableIdentifier.m_Identifier);
				continue;
			}
			Instance.m_HasStarted = true;
		}

		if (!RunningScript->callEntryPoint(ScriptEntryPoint::OnTick, StableIdentifier.m_Identifier))
		{
			pauseScriptOnEntity(Instance, *RunningScript, StableIdentifier.m_Identifier);
		}
	}
}

}