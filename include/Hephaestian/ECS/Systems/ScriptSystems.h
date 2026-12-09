/**
 * @file ScriptSystems.h
 * @brief The ECS side of scripting: ScriptComponent running its script's entry points.
 */
#ifndef HEPHAESTIAN_SCRIPTSYSTEMS_H
#define HEPHAESTIAN_SCRIPTSYSTEMS_H

#include <entt/entt.hpp>

#include "Hephaestian/Scripting/ScriptLibrary.h"

namespace Hephaestian::Systems
{

/**
 * @brief One simulation tick of every entity's script: onStart the first time (or after its script path changed),
 * then onTick.
 *
 * An entity whose script traps is paused (logged once) until a new version of the script loads: one broken entity
 * doesn't fill the log 60 times a second, and fixing the script resumes it. Only entities with a stable identifier run
 * (it's what the script is told). Every entity Scene::createEntity makes has one.
 * @param Registry The scene's entities.
 * @param Scripts Where the scripts are loaded from.
 */
void runEntityScripts(entt::registry& Registry, Scripting::ScriptLibrary& Scripts);

}

#endif // !HEPHAESTIAN_SCRIPTSYSTEMS_H