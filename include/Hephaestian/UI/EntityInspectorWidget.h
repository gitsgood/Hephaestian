/**
 * @file EntityInspectorWidget.h
 * @brief The ImGui entity inspector: the scene's entities, and the described components of the selected one.
 */
#ifndef HEPHAESTIAN_ENTITYINSPECTORWIDGET_H
#define HEPHAESTIAN_ENTITYINSPECTORWIDGET_H

#include <entt/entt.hpp>

#include "Hephaestian/ECS/ComponentDescription.h"
#include "Hephaestian/ECS/Scene.h"
#include "Hephaestian/ECS/StableEntityIdentifier.h"

namespace Hephaestian::UI
{

/**
 * @brief Lists the scene's entities, and shows and edits the selected one's components.
 *
 * Knows no component type: everything it shows comes from the component descriptions, so a newly described component
 * (later, one declared by a script) appears here with no change to this class.
 */
class EntityInspectorWidget
{
public:
	/**
	 * @brief Ready to draw.
	 * @param SceneToInspect The scene whose entities are listed and edited.
	 * @param ComponentDescriptionsToUse Which components are shown, and how.
	 */
	EntityInspectorWidget(Scene& SceneToInspect, const ComponentDescriptionRegistry& ComponentDescriptionsToUse);

	/** @brief Draws the window. Call between VulkanRenderer::beginImGuiFrame and SubmitFrame. */
	void drawInspectorWindow();

private:
	/** @brief The scrolling list of entities (click one to select it). */
	void drawEntityList();
	/**
	 * @brief The selected entity's identifiers and described components.
	 * @param SelectedEntity The entity (exists).
	 */
	void drawSelectedEntity(entt::entity SelectedEntity);
	/**
	 * @brief One field's control (read-only unless the field is Editable), with its name and flags as a tooltip.
	 * @param Field The field.
	 * @param ComponentData The component holding it.
	 */
	static void drawFieldControl(const ComponentFieldDescription& Field, void* ComponentData);

	Scene& m_Scene;												///< Whose entities are shown
	const ComponentDescriptionRegistry& m_ComponentDescriptions;	///< What can be shown
	/// Remembered by uid, not entt::entity: it stays selected when the scene is reloaded, and it can't silently turn into
	/// another entity that got a recycled entt::entity
	StableEntityIdentifier m_SelectedStableIdentifier;
};

}

#endif // !HEPHAESTIAN_ENTITYINSPECTORWIDGET_H