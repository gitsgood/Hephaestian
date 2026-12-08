/**
 * @file EngineComponentDescriptions.h
 * @brief The descriptions of the engine's own components.
 */
#ifndef HEPHAESTIAN_ENGINECOMPONENTDESCRIPTIONS_H
#define HEPHAESTIAN_ENGINECOMPONENTDESCRIPTIONS_H

#include "Hephaestian/ECS/ComponentDescription.h"

namespace Hephaestian
{

/**
 * @brief Describes the engine's components (names, fields and flags). Call once at startup.
 * @param DescriptionRegistry Where the descriptions go.
 */
void registerEngineComponentDescriptions(ComponentDescriptionRegistry& DescriptionRegistry);

}

#endif // !HEPHAESTIAN_ENGINECOMPONENTDESCRIPTIONS_H