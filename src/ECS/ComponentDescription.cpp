/**
 * @file ComponentDescription.cpp
 * @brief The component description registry's lookups.
 */
#include "Hephaestian/ECS/ComponentDescription.h"

#include <Vulkanised/Logger.h>

namespace Hephaestian
{

const ComponentDescription* ComponentDescriptionRegistry::findDescription(std::string_view ComponentName) const
{
	const auto FoundDescription = m_DescriptionsByComponentName.find(ComponentName);
	return FoundDescription != m_DescriptionsByComponentName.end() ? FoundDescription->second : nullptr;
}

ComponentDescription& ComponentDescriptionRegistry::addDescription(std::unique_ptr<ComponentDescription> NewDescription)
{
	ComponentDescription& AddedDescription = *NewDescription;
	if (!m_DescriptionsByComponentName.emplace(AddedDescription.m_ComponentName, &AddedDescription).second)
	{
		LOGE("Component '{}' is described twice: lookups by name keep finding the first one.", AddedDescription.m_ComponentName);
	}
	m_Descriptions.push_back(std::move(NewDescription));
	return AddedDescription;
}

}