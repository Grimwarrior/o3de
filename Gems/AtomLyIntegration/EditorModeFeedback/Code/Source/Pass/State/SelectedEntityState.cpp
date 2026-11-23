/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <Pass/State/SelectedEntityState.h>
#include <Pass/Child/EditorModeOutlinePass.h>

#include <AzToolsFramework/Entity/EditorEntityHelpers.h>
#include <AzToolsFramework/Viewport/ViewportMessages.h>
#include <AzToolsFramework/Entity/EditorEntityInfoBus.h>
#include <AzCore/Console/IConsole.h>
#include <AzCore/std/containers/queue.h>
#include <AzCore/std/limits.h>

AZ_CVAR(uint32_t, ed_selectionOutlineMaxEntities, 128, nullptr, AZ::ConsoleFunctorFlags::Null,
    "Most entities the selection outline draws. When the selected entities and all their descendants are more than "
    "this, only the selected entities themselves are outlined: selecting the root of a large hierarchy (a generated "
    "city of thousands of meshes) would otherwise draw every mesh again into the outline mask each frame. "
    "0 means no limit.");

namespace AZ::Render
{
    // Name of the mask for selected entities
    static constexpr const char* const SelectedEntityMaskName = "editormodeselectedmask";

    // Indices of child passes (a better way to do this will be to specifiy a pass template name/effect name pair for the
    // PassNameList so we can lookup child passes by their effect name rather than having to maintain parity between
    // their ordering in the PassNameList and in this enum but that is a problem that will be addressed in the next
    // version where we remove the CVARs and have the editor state effects configured via menus and registry, see the note
    // in UpdatePassData below)
    enum class SelectedEntityChildPass
    {
        EntityOutlinePass
    };

    // Helper function to construct the pass descriptor list for this editor state effect.
    static PassNameList CreateSelectedEntityChildPasses()
    {
        return PassNameList
        {
            // Outline effect for the entities in the selected entity mask
            AZ::Name("EditorModeOutlineTemplate")
        };
    }

    SelectedEntityState::SelectedEntityState()
        : EditorStateBase(EditorState::EntitySelection, "EntitySelection", CreateSelectedEntityChildPasses(), SelectedEntityMaskName)
    {
    }

    void SelectedEntityState::UpdatePassData([[maybe_unused]] RPI::ParentPass* parentPass)
    {
        // Note: this is an example of how the state passes configure their child passes to tailor the effects in response to
        // settigns menus etc. Right now they can't be set here as the temporary CVARS are hogging the pass configuration
        //auto* entityOutlinePass =
        //    FindChildPass<EditorModeOutlinePass>(parentPass, static_cast<std::size_t>(SelectedEntityChildPass::EntityOutlinePass));
        //
        //if (entityOutlinePass)
        //{
        //    entityOutlinePass->SetLineColor(AZ::Color::CreateFromRgba(0, 0, 255, 255));
        //}
    }

    AzToolsFramework::EntityIdList SelectedEntityState::GetMaskedEntities() const
    {
        AzToolsFramework::EntityIdList initialSelectedEntityList, selectedEntityList;
        AzToolsFramework::ToolsApplicationRequestBus::BroadcastResult(
            initialSelectedEntityList, &AzToolsFramework::ToolsApplicationRequests::GetSelectedEntities);

        // The selected entities themselves are always outlined.
        for (const auto& selectedEntityId : initialSelectedEntityList)
        {
            if (selectedEntityId.IsValid())
            {
                selectedEntityList.push_back(selectedEntityId);
            }
        }

        // Drill down any entity hierarchies to outline the children of the currently selected entities,
        // unless that comes to more than ed_selectionOutlineMaxEntities: then only the selection itself.
        const size_t limit = static_cast<uint32_t>(ed_selectionOutlineMaxEntities) == 0
            ? AZStd::numeric_limits<size_t>::max()
            : static_cast<size_t>(static_cast<uint32_t>(ed_selectionOutlineMaxEntities));
        const size_t selectedCount = selectedEntityList.size();
        AZStd::queue<AZ::EntityId> entityIdQueue;
        for (const auto& selectedEntityId : initialSelectedEntityList)
        {
            entityIdQueue.push(selectedEntityId);
        }
        while (!entityIdQueue.empty())
        {
            const AZ::EntityId entityId = entityIdQueue.front();
            entityIdQueue.pop();

            AzToolsFramework::EntityIdList children;
            AzToolsFramework::EditorEntityInfoRequestBus::EventResult(
                children, entityId, &AzToolsFramework::EditorEntityInfoRequestBus::Events::GetChildren);

            for (AZ::EntityId childEntityId : children)
            {
                if (childEntityId.IsValid())
                {
                    selectedEntityList.push_back(childEntityId);
                    entityIdQueue.push(childEntityId);
                }
            }
            if (selectedEntityList.size() > limit)
            {
                selectedEntityList.resize(selectedCount);
                break;
            }
        }

        return selectedEntityList;
    }
} // namespace AZ::Render
